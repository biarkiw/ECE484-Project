#include <stdio.h>

#define PICO_AUDIO_I2S_DATA_PIN 3
#define PICO_AUDIO_I2S_BCLK_PIN 4
#define PICO_AUDIO_I2S_LRCLK_PIN 2
#define PICO_AUDIO_I2S_PIO_SM 1
#define PICO_AUDIO_I2S_LRCLK_PIO_SM 2

#include "pico/audio_i2s.h"
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/platform.h"
#include "pico/time.h"
#include "hardware/dma.h"
#include "hardware/adc.h"
#include "hardware/clocks.h"
#include "hardware/i2c.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
#include "pcm1860_i2s_rx.pio.h"
#include "pcm1860_i2s_clock.pio.h"
// #include "pcm1860_mclk.pio.h"
#include "audio_effects.h"
#include "audio_input_buffer.h"
#include "audio_clock.h"
#include "wav_playlist.h"
#include <string.h>

#define SINE_WAVE_TABLE_LEN 2048
#define SAMPLES_PER_BUFFER 256
#define AUDIO_SAMPLE_RATE 32000
constexpr int32_t PHASER_SWEEP_CENTER_Q14 = -9078;
constexpr int32_t PHASER_SWEEP_WIDTH_Q14 = 13094;
#define PCM1860_CONTROL_GPIO_FIRST 6
#define PCM1860_INTERRUPT_GPIO 9
#define PCM1860_DOUT_GPIO 11
#define PCM1860_BCLK_GPIO 12
#define PCM1860_LRCLK_GPIO 13
// #define PCM1860_MCLK_GPIO 14
#define PCM1860_RX_PIO pio1
#define PCM1860_RX_PIO_SM 0
#define PCM1860_CLOCK_PIO_SM 1
// #define PCM1860_MCLK_PIO_SM 2
#define PCM1860_RX_DMA_CHANNEL 2
#define PCM1860_RX_RING_WORDS 512
#define PCM1860_RX_RING_SIZE_BITS 11
#define PCM1860_RX_DMA_RELOAD 0x0ffffe00u
#define INPUT_BLOCK_FRAMES 64
#define INPUT_BLOCK_COUNT 8
#define PCM1860_SYSTEM_CLOCK_KHZ 144000
#define DAC_SCK_PIN 5
// Strap the PCM5101A DEEMPH, FLT, and FMT pins low for no de-emphasis and I2S format.
#define LCD_SDA_PIN 16
#define LCD_SCL_PIN 17
#define LCD_RST_PIN 18
#define LCD_I2C_ADDRESS 0x3C
#define LCD_COLUMNS 20
#define LCD_MENU_POSITION_0_WRAP_VALUE 22
#define LCD_MENU_POSITION_1_WRAP_VALUE 8
#define BUTTON_GPIO_FIRST 19
#define BUTTON_COUNT 4

static_assert((PCM1860_RX_RING_WORDS & (PCM1860_RX_RING_WORDS - 1u)) == 0);
static_assert(PCM1860_RX_DMA_RELOAD % PCM1860_RX_RING_WORDS == 0);
static_assert(INPUT_BLOCK_FRAMES * 2u <= PCM1860_RX_RING_WORDS / 2u);

//volatile uint32_t audio_input_source = AUDIO_INPUT_SOURCE; // 0 = PCM1860, 1 = sine wave, 2 = WAV playlist
volatile uint32_t audio_input_source = 2;

extern "C" {
extern const uint8_t drum_wav_start[], drum_wav_end[];
extern const uint8_t guitar_wav_start[], guitar_wav_end[];
extern const uint8_t toms_wav_start[], toms_wav_end[];
}

static int16_t ui_menu[2] = {0, 0};

enum Button {
    BUT1,
    BUT2,
    BUT3,
    BUT4
};

static volatile uint32_t button_events;
static volatile bool pcm1860_interrupt_pending;

static int16_t sine_wave_table[SINE_WAVE_TABLE_LEN];
alignas(1u << PCM1860_RX_RING_SIZE_BITS)
uint32_t pcm1860_i2s_rx_ring[PCM1860_RX_RING_WORDS];
static AudioInputBuffer<INPUT_BLOCK_FRAMES, INPUT_BLOCK_COUNT> input_buffer;
static AudioCaptureCursor capture_cursor(PCM1860_RX_RING_WORDS, PCM1860_RX_DMA_RELOAD);
static std::atomic<uint32_t> input_waits{0};
static std::atomic<uint32_t> capture_dropped_frames{0};
static std::atomic<uint32_t> input_service_max_us{0};
static std::atomic<uint32_t> input_sine_phase_step{0};
static WavPlaylist input_wav_playlist{};
static repeating_timer_t input_timer;

static void button_irq_handler(uint gpio, uint32_t events) {
    if ((events & GPIO_IRQ_EDGE_RISE) &&
        gpio >= BUTTON_GPIO_FIRST &&
        gpio < BUTTON_GPIO_FIRST + BUTTON_COUNT) {
        button_events |= 1u << (gpio - BUTTON_GPIO_FIRST);
    } else if (gpio == PCM1860_INTERRUPT_GPIO &&
               (events & GPIO_IRQ_EDGE_FALL)) {
        pcm1860_interrupt_pending = true;
    }
}

static void init_buttons() {
    for (uint gpio = BUTTON_GPIO_FIRST;
         gpio < BUTTON_GPIO_FIRST + BUTTON_COUNT;
         ++gpio) {
        gpio_init(gpio);
        gpio_set_dir(gpio, GPIO_IN);
        gpio_pull_down(gpio);
    }

    gpio_set_irq_enabled_with_callback(
        BUTTON_GPIO_FIRST,
        GPIO_IRQ_EDGE_RISE,
        true,
        button_irq_handler
    );
    for (uint gpio = BUTTON_GPIO_FIRST + 1;
         gpio < BUTTON_GPIO_FIRST + BUTTON_COUNT;
         ++gpio) {
        gpio_set_irq_enabled(gpio, GPIO_IRQ_EDGE_RISE, true);
    }
}

static void adjust_menu_value(uint index, int adjustment) {
    int16_t wrap_value = index == 0
        ? LCD_MENU_POSITION_0_WRAP_VALUE
        : LCD_MENU_POSITION_1_WRAP_VALUE;

    if (adjustment > 0) {
        if (++ui_menu[index] >= wrap_value) {
            ui_menu[index] = 0;
        }
    } else if (adjustment < 0) {
        if (ui_menu[index] == 0) {
            ui_menu[index] = wrap_value - 1;
        } else {
            --ui_menu[index];
        }
    }
}

static void process_button_events() {
    uint32_t interrupt_state = save_and_disable_interrupts();
    uint32_t events = button_events;
    button_events = 0;
    restore_interrupts(interrupt_state);

    if (events & (1u << BUT3)) {
        adjust_menu_value(1, 1);
    }
    if (events & (1u << BUT2)) {
        adjust_menu_value(0, 1);
    }
    if (events & (1u << BUT1)) {
        adjust_menu_value(1, -1);
    }
    if (events & (1u << BUT4)) {
        adjust_menu_value(0, -1);
    }
}



struct PotentiometerReadings {
    int16_t pot1;
    int16_t pot2;
    int16_t pot3;
};

struct UserControls {
    int16_t menu[2];
    PotentiometerReadings pots;
};

struct AudioTiming {
    uint32_t effect;
    uint32_t buffer_count;
    uint64_t buffer_total_us;
    uint32_t buffer_max_us;
    uint32_t spectral_count[2];
    uint64_t spectral_total_us[2];
    uint32_t spectral_max_us[2];
    uint32_t hop;
    uint32_t window;
};

static critical_section_t controls_lock;
static UserControls shared_controls{};
static AudioTiming audio_timing{};
static AudioTiming shared_audio_timing{};

static void publish_audio_timing() {
    critical_section_enter_blocking(&controls_lock);
    shared_audio_timing = audio_timing;
    critical_section_exit(&controls_lock);
}

static void record_buffer_timing(uint32_t elapsed_us) {
    ++audio_timing.buffer_count;
    audio_timing.buffer_total_us += elapsed_us;
    if (elapsed_us > audio_timing.buffer_max_us) {
        audio_timing.buffer_max_us = elapsed_us;
    }
    publish_audio_timing();
}

static void report_audio_timing() {
    critical_section_enter_blocking(&controls_lock);
    const AudioTiming timing = shared_audio_timing;
    critical_section_exit(&controls_lock);
    printf(
        "AUDIO_DIAG platform=%s spectral=%s effect=%lu underruns=%lu startup_silences=%lu "
        "input_waits=%lu capture_dropped_frames=%lu input_service_max_us=%lu "
        "buffers=%lu buffer_total_us=%llu buffer_max_us=%lu "
        "frames_l=%lu frame_l_total_us=%llu frame_l_max_us=%lu "
        "frames_r=%lu frame_r_total_us=%llu frame_r_max_us=%lu "
        "hop=%lu window=%lu\n",
        PICO_PLATFORM_STRING,
        AUDIO_SPECTRAL_FLOAT ? "float" : "fixed",
        (unsigned long)timing.effect,
        (unsigned long)audio_i2s_underrun_count(),
        (unsigned long)audio_i2s_startup_silence_count(),
        (unsigned long)input_waits.load(std::memory_order_relaxed),
        (unsigned long)capture_dropped_frames.load(std::memory_order_relaxed),
        (unsigned long)input_service_max_us.load(std::memory_order_relaxed),
        (unsigned long)timing.buffer_count,
        (unsigned long long)timing.buffer_total_us,
        (unsigned long)timing.buffer_max_us,
        (unsigned long)timing.spectral_count[0],
        (unsigned long long)timing.spectral_total_us[0],
        (unsigned long)timing.spectral_max_us[0],
        (unsigned long)timing.spectral_count[1],
        (unsigned long long)timing.spectral_total_us[1],
        (unsigned long)timing.spectral_max_us[1],
        (unsigned long)timing.hop,
        (unsigned long)timing.window
    );
}

static PotentiometerReadings poll_potentiometers() {
    adc_select_input(0);
    const int16_t pot1 = adc_read();

    adc_select_input(1);
    const int16_t pot2 = adc_read();

    adc_select_input(2);
    const int16_t pot3 = adc_read();
    return {pot1, pot2, pot3};
}

static int32_t map_potentiometer(
    int16_t value,
    int32_t minimum,
    int32_t maximum
) {
    int32_t reading = value;
    reading = 4095 - reading;
    if (reading < 0) {
        reading = 0;
    } else if (reading > 4095) {
        reading = 4095;
    }
    return minimum + static_cast<int32_t>(
        static_cast<int64_t>(maximum - minimum) * reading / 4095
    );
}

static void set_modulated_delay_controls(
    audio_effects::ModulatedDelay &state,
    uint32_t rate_millihz,
    uint32_t base_delay_us,
    uint32_t depth_us
) {
    state.phase_step =
        audio_effects::phase_step(rate_millihz, AUDIO_SAMPLE_RATE);
    state.base_delay_q8 =
        audio_effects::delay_to_samples_q8(base_delay_us, AUDIO_SAMPLE_RATE);
    state.depth_q8 =
        audio_effects::duration_to_samples_q8(depth_us, AUDIO_SAMPLE_RATE);
    if (state.depth_q8 > state.base_delay_q8 - audio_effects::Q8_ONE) {
        state.depth_q8 = state.base_delay_q8 - audio_effects::Q8_ONE;
    }
}

static void lcd_i2c_write(const uint8_t *data, size_t length) {
    int written = i2c_write_blocking(i2c0, LCD_I2C_ADDRESS, data, length, false);
    if (written != (int)length) {
        panic("LCD I2C write failed: %d\n", written);
    }
}

static void lcd_write_command(uint8_t command) {
    const uint8_t payload[] = {0x00, command};
    lcd_i2c_write(payload, sizeof(payload));
}

static void lcd_format_line(char *output, const char *text) {
    size_t i = 0;
    for (; i < LCD_COLUMNS && text[i] != '\0'; ++i) {
        output[i] = text[i];
    }
    for (; i < LCD_COLUMNS; ++i) {
        output[i] = ' ';
    }
}

static void lcd_write_line(const char *text, uint8_t address) {
    uint8_t payload[LCD_COLUMNS + 1] = {0x40};
    lcd_write_command(address);
    for (size_t i = 0; i < LCD_COLUMNS; ++i) {
        payload[i + 1] = (uint8_t)text[i];
    }
    lcd_i2c_write(payload, sizeof(payload));
}

static void lcd_write_lines(const char *line1, const char *line2) {
    static char previous_line1[LCD_COLUMNS] = {};
    static char previous_line2[LCD_COLUMNS] = {};
    char formatted_line1[LCD_COLUMNS];
    char formatted_line2[LCD_COLUMNS];

    lcd_format_line(formatted_line1, line1);
    lcd_format_line(formatted_line2, line2);
    if (memcmp(formatted_line1, previous_line1, LCD_COLUMNS) == 0 &&
        memcmp(formatted_line2, previous_line2, LCD_COLUMNS) == 0) {
        return;
    }

    lcd_write_line(formatted_line1, 0x80);
    lcd_write_line(formatted_line2, 0xC0);

    memcpy(previous_line1, formatted_line1, LCD_COLUMNS);
    memcpy(previous_line2, formatted_line2, LCD_COLUMNS);
}

static void lcd_format_int16(char *output, int16_t value) {
    snprintf(output, 7, "%d", (int)value);
}

static void lcd_write_lines(const char *line1, int16_t line2) {
    char formatted_line2[7];
    lcd_format_int16(formatted_line2, line2);
    lcd_write_lines(line1, formatted_line2);
}

static void lcd_write_lines(int16_t line1, const char *line2) {
    char formatted_line1[7];
    lcd_format_int16(formatted_line1, line1);
    lcd_write_lines(formatted_line1, line2);
}

static void lcd_write_lines(int16_t line1, int16_t line2) {
    char formatted_line1[7];
    char formatted_line2[7];
    lcd_format_int16(formatted_line1, line1);
    lcd_format_int16(formatted_line2, line2);
    lcd_write_lines(formatted_line1, formatted_line2);
}

static void init_display() {
    gpio_init(LCD_RST_PIN);
    gpio_put(LCD_RST_PIN, 0);
    gpio_set_dir(LCD_RST_PIN, GPIO_OUT);

    i2c_init(i2c0, 100000);
    gpio_set_function(LCD_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(LCD_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(LCD_SDA_PIN);
    gpio_pull_up(LCD_SCL_PIN);

    sleep_ms(1);
    gpio_put(LCD_RST_PIN, 1);
    sleep_ms(40);

    lcd_write_command(0x38);
    sleep_ms(10);
    lcd_write_command(0x39);
    sleep_ms(10);
    lcd_write_command(0x14);
    lcd_write_command(0x78);
    lcd_write_command(0x5E);
    lcd_write_command(0x6D);
    lcd_write_command(0x0C);
    lcd_write_command(0x01);
    sleep_ms(2);
    lcd_write_command(0x06);
}

static void update_display() {
    switch (ui_menu[0]) {
        case 0: lcd_write_lines("Tremolo", "P1 Depth P2 Rate"); break;
        case 1: lcd_write_lines("Vibrato", "D1 Rate2 Delay3"); break;
        case 2: lcd_write_lines("Chorus", "Mix1 Rate2 Depth3"); break;
        case 3: lcd_write_lines("Flanger", "Mix1 Rate2 Depth3"); break;
        case 4: lcd_write_lines("Phaser", "Mix1 Rate2 Sweep3"); break;
        case 5: lcd_write_lines("Ring Modulation", "Mix1 Carrier2 P3 Off"); break;
        case 6: lcd_write_lines("Compressor", "Thres1 Ratio2 Rel3"); break;
        case 7: lcd_write_lines("Limiter", "Thres1 Attack2 Rel3"); break;
        case 8: lcd_write_lines("Expander", "Thres1 Ratio2 Rel3"); break;
        case 9: lcd_write_lines("Noise Gate", "Thres1 Hyst2 Rel3"); break;
        case 10: lcd_write_lines("Room Reverb", "Mix1 Len2m Wid3m"); break;
        case 11: lcd_write_lines("Plate Reverb", "Mix1 Decay2 Tone3"); break;
        case 12: lcd_write_lines("Chamber Reverb", "Mix1 Decay2 Tone3"); break;
        case 13: lcd_write_lines("Hall Reverb", "Mix1 Decay2 Tone3"); break;
        case 14: lcd_write_lines("Spring Reverb", "Mix1 Decay2 Tone3"); break;
        case 15: lcd_write_lines("Pitch Shift", "Mix1 Semi2 Span3"); break;
        case 16: lcd_write_lines("Time Stretch", "Mix1 Scale2 Search3"); break;
        case 17: lcd_write_lines("Mutation", "Mix1 Blend2 Dly3"); break;
        case 18: lcd_write_lines("Denoising", "Mix1 Reduce2 Floor3"); break;
        case 19: lcd_write_lines("Robotization", "Mix1 Pitch2 Win3"); break;
        case 20: lcd_write_lines("Whisperization", "Mix1 Phase2 Win3"); break;
        case 21:
            lcd_write_lines("Sine Wave Freq", ui_menu[1] * 500 + 500);
            break;
        default: break;
    }
}

static void publish_controls() {
    const PotentiometerReadings pots = poll_potentiometers();
    static int16_t previous_sine_menu = -1;
    if (ui_menu[1] != previous_sine_menu) {
        const uint32_t frequency = static_cast<uint32_t>(ui_menu[1]) * 500u + 500u;
        input_sine_phase_step.store(
            static_cast<uint32_t>((static_cast<uint64_t>(frequency) << 32u) /
                                  AUDIO_SAMPLE_RATE),
            std::memory_order_relaxed
        );
        previous_sine_menu = ui_menu[1];
    }
    critical_section_enter_blocking(&controls_lock);
    shared_controls = {{ui_menu[0], ui_menu[1]}, pots};
    critical_section_exit(&controls_lock);
}

// The core-1 timer supplies up to two blocks per invocation from capture,
// the sine generator, or the WAV playlist.
static bool service_audio_input(repeating_timer_t *) {
    const uint32_t start_us = time_us_32();
    static uint32_t previous_source = UINT32_MAX;
    static uint32_t sine_phase = 0;
    static uint32_t dropped_frames = 0;
    static uint32_t max_us = 0;
    const uint32_t source = audio_input_source;
    if (source > 2u) {
        panic("Invalid audio input source: %lu\n", (unsigned long)source);
    }
    if (source == 0u) {
        const uint32_t remaining =
            dma_hw->ch[PCM1860_RX_DMA_CHANNEL].transfer_count &
            DMA_CH0_TRANS_COUNT_COUNT_BITS;
        const uint32_t progress = PCM1860_RX_DMA_RELOAD - remaining;
        if (previous_source != source) {
            capture_cursor.reset(progress);
        } else {
            dropped_frames += capture_cursor.observe(progress);
            capture_dropped_frames.store(dropped_frames, std::memory_order_relaxed);
        }
    }
    previous_source = source;

    for (unsigned block = 0; block < 2; ++block) {
        StereoFrame *output = input_buffer.producer_block();
        if (!output ||
            (source == 0u && capture_cursor.available_words() < INPUT_BLOCK_FRAMES * 2u)) {
            break;
        }
        if (source == 0u) {
            const volatile uint32_t *ring = pcm1860_i2s_rx_ring;
            uint32_t index = capture_cursor.read_index();
            for (unsigned i = 0; i < INPUT_BLOCK_FRAMES; ++i) {
                output[i].left = static_cast<int16_t>(ring[index] >> 16u);
                output[i].right = static_cast<int16_t>(
                    ring[(index + 1u) & (PCM1860_RX_RING_WORDS - 1u)] >> 16u
                );
                index = (index + 2u) & (PCM1860_RX_RING_WORDS - 1u);
            }
            capture_cursor.consume(INPUT_BLOCK_FRAMES * 2u);
        } else if (source == 1u) {
            const uint32_t step = input_sine_phase_step.load(std::memory_order_relaxed);
            for (unsigned i = 0; i < INPUT_BLOCK_FRAMES; ++i) {
                const int16_t sample = sine_wave_table[sine_phase >> (32 - 11)];
                sine_phase += step;
                output[i] = {sample, sample};
            }
        } else {
            for (unsigned i = 0; i < INPUT_BLOCK_FRAMES; ++i) {
                const WavFrame frame = wav_playlist_next(&input_wav_playlist);
                output[i] = {frame.left, frame.right};
            }
        }
        input_buffer.producer_commit();
    }
    const uint32_t elapsed_us = time_us_32() - start_us;
    if (elapsed_us > max_us) {
        max_us = elapsed_us;
        input_service_max_us.store(max_us, std::memory_order_relaxed);
    }
    return true;
}

static void ui_core1() {
    init_buttons();
    gpio_set_irq_enabled(PCM1860_INTERRUPT_GPIO, GPIO_IRQ_EDGE_FALL, true);
    init_display();
    adc_init();
    adc_gpio_init(26);
    adc_gpio_init(27);
    adc_gpio_init(28);
    lcd_write_lines("Pico Audio", "by Biarki");
    publish_controls();
    alarm_pool_t *input_alarm_pool = alarm_pool_create_with_unused_hardware_alarm(1);
    if (!input_alarm_pool ||
        !alarm_pool_add_repeating_timer_us(
            input_alarm_pool, -500, service_audio_input, nullptr, &input_timer
        )) {
        panic("Unable to start audio input timer\n");
    }
    multicore_fifo_push_blocking(1);

    uint64_t next_display_update = time_us_64() + 1000000u;
    uint64_t next_diagnostic_report = time_us_64() + 1000000u;
    while (true) {
        process_button_events();
        publish_controls();
        if (time_us_64() >= next_display_update) {
            update_display();
            next_display_update = time_us_64() + 33333u;
        }
        if (time_us_64() >= next_diagnostic_report) {
            report_audio_timing();
            next_diagnostic_report = time_us_64() + 1000000u;
        }
        busy_wait_us_32(1000);
    }
}

static void init_dac_sck_low() {
    gpio_init(DAC_SCK_PIN);
    gpio_put(DAC_SCK_PIN, 0);
    gpio_set_dir(DAC_SCK_PIN, GPIO_OUT);
}

static void init_sine_wave() {
    for (uint i = 0; i < SINE_WAVE_TABLE_LEN; ++i) {
        sine_wave_table[i] = audio_effects::sine_q15_2048(i);
    }
}

static void set_pcm1860_clock_rate(pio_sm_config *config) {
    const uint32_t divider =
        audio_dac_clock_divider(clock_get_hz(clk_sys), AUDIO_SAMPLE_RATE) / 65u * 32u;
    if (divider < 256u || divider > (65536u * 256u)) {
        panic("PIO clock divider out of range\n");
    }
    sm_config_set_clkdiv_int_frac8(
        config,
        static_cast<uint32_t>((divider >> 8u) & 0xffffu),
        static_cast<uint8_t>(divider & 0xffu)
    );
}

template <typename InputReader, typename EffectProcessor>
static void queue_stereo_effect_buffer(
    audio_buffer_pool_t *audio_pool,
    InputReader input,
    EffectProcessor process
) {
    audio_buffer_t *buffer = take_audio_buffer(audio_pool, true);
    assert(buffer->format->format->channel_count == 2);
    assert(buffer->format->sample_stride == sizeof(StereoFrame));
    int16_t *samples = (int16_t *)buffer->buffer->bytes;
    const uint32_t start_us = time_us_32();
    for (uint32_t i = 0; i < buffer->max_sample_count; ++i) {
        const StereoFrame frame = input();
        samples[i * 2u] = process(0u, frame.left);
        samples[i * 2u + 1u] = process(1u, frame.right);
    }
    buffer->sample_count = buffer->max_sample_count;
    give_audio_buffer(audio_pool, buffer);
    record_buffer_timing(time_us_32() - start_us);
}

template <typename InputReader, typename EffectProcessor>
static void queue_linked_stereo_effect_buffer(
    audio_buffer_pool_t *audio_pool,
    InputReader input,
    EffectProcessor process
) {
    audio_buffer_t *buffer = take_audio_buffer(audio_pool, true);
    assert(buffer->format->format->channel_count == 2);
    assert(buffer->format->sample_stride == sizeof(StereoFrame));
    int16_t *samples = (int16_t *)buffer->buffer->bytes;
    const uint32_t start_us = time_us_32();
    for (uint32_t i = 0; i < buffer->max_sample_count; ++i) {
        const StereoFrame frame = process(input());
        samples[i * 2u] = frame.left;
        samples[i * 2u + 1u] = frame.right;
    }
    buffer->sample_count = buffer->max_sample_count;
    give_audio_buffer(audio_pool, buffer);
    record_buffer_timing(time_us_32() - start_us);
}

static audio_buffer_pool_t *init_audio() {
    static audio_format_t audio_format = {
        .sample_freq = AUDIO_SAMPLE_RATE,
        .format = AUDIO_BUFFER_FORMAT_PCM_S16,
        .channel_count = 2,
    };

    static struct audio_buffer_format producer_format = {
        .format = &audio_format,
        .sample_stride = 4,
    };
    audio_buffer_pool_t *producer_pool = audio_new_producer_pool(
        &producer_format,
        3,
        SAMPLES_PER_BUFFER
    );
    if (!producer_pool) {
        panic("Unable to create I2S audio buffer pool.\n");
    }

    struct audio_i2s_config config = {
        .data_pin = PICO_AUDIO_I2S_DATA_PIN,
        .bclk_pin = PICO_AUDIO_I2S_BCLK_PIN,
        .lrclk_pin = PICO_AUDIO_I2S_LRCLK_PIN,
        .dma_channel = 1,
        .pio_sm = PICO_AUDIO_I2S_PIO_SM,
        .lrclk_pio_sm = PICO_AUDIO_I2S_LRCLK_PIO_SM,
    };

    const struct audio_format *output_format =
        audio_i2s_setup(&audio_format, &config);
    if (!output_format) {
        panic("PicoAudio: Unable to open I2S device.\n");
    }

    bool ok = audio_i2s_connect(producer_pool);
    assert(ok);
    audio_i2s_set_enabled(true);

    return producer_pool;
}

static void set_pcm1860_control_pins(uint8_t value) {
    gpio_put_masked(
        0x7u << PCM1860_CONTROL_GPIO_FIRST,
        ((uint32_t)value & 0x7u) << PCM1860_CONTROL_GPIO_FIRST
    );
}

static void init_pcm1860_i2s_rx() {
    // MD6:MD5:MD2 = 001 selects single-ended VINL2/VINR2.
    for (uint gpio = PCM1860_CONTROL_GPIO_FIRST;
         gpio < PCM1860_CONTROL_GPIO_FIRST + 3;
         ++gpio) {
        gpio_init(gpio);
        gpio_put(gpio, 0);
        gpio_set_dir(gpio, GPIO_OUT);
    }

    set_pcm1860_control_pins(0x1);

    gpio_init(PCM1860_INTERRUPT_GPIO);
    gpio_set_dir(PCM1860_INTERRUPT_GPIO, GPIO_IN);
    gpio_pull_down(PCM1860_INTERRUPT_GPIO);

    pio_sm_claim(PCM1860_RX_PIO, PCM1860_RX_PIO_SM);
    uint offset = pio_add_program(
        PCM1860_RX_PIO,
        &pcm1860_i2s_rx_program
    );

    pio_gpio_init(PCM1860_RX_PIO, PCM1860_DOUT_GPIO);
    pio_gpio_init(PCM1860_RX_PIO, PCM1860_BCLK_GPIO);
    pio_gpio_init(PCM1860_RX_PIO, PCM1860_LRCLK_GPIO);

    pio_sm_config config =
        pcm1860_i2s_rx_program_get_default_config(offset);
    sm_config_set_in_pins(&config, PCM1860_DOUT_GPIO);
    sm_config_set_in_shift(&config, false, true, 32);
    sm_config_set_fifo_join(&config, PIO_FIFO_JOIN_RX);
    pio_sm_init(PCM1860_RX_PIO, PCM1860_RX_PIO_SM, offset, &config);
    pio_sm_set_consecutive_pindirs(
        PCM1860_RX_PIO,
        PCM1860_RX_PIO_SM,
        PCM1860_DOUT_GPIO,
        1,
        false
    );

    pio_sm_claim(PCM1860_RX_PIO, PCM1860_CLOCK_PIO_SM);
    uint clock_offset = pio_add_program(
        PCM1860_RX_PIO,
        &pcm1860_i2s_clock_program
    );
    pio_sm_config clock_config =
        pcm1860_i2s_clock_program_get_default_config(clock_offset);
    sm_config_set_sideset(&clock_config, 2, false, false);
    sm_config_set_sideset_pins(&clock_config, PCM1860_BCLK_GPIO);
    // The clock PIO uses 130 instructions per stereo frame, including setup.
    set_pcm1860_clock_rate(&clock_config);
    pio_sm_init(
        PCM1860_RX_PIO,
        PCM1860_CLOCK_PIO_SM,
        clock_offset,
        &clock_config
    );
    pio_sm_set_pins_with_mask(
        PCM1860_RX_PIO,
        PCM1860_CLOCK_PIO_SM,
        0,
        (1u << PCM1860_BCLK_GPIO) | (1u << PCM1860_LRCLK_GPIO)
    );
    pio_sm_set_consecutive_pindirs(
        PCM1860_RX_PIO,
        PCM1860_CLOCK_PIO_SM,
        PCM1860_BCLK_GPIO,
        2,
        true
    );

    /*
    pio_sm_claim(PCM1860_RX_PIO, PCM1860_MCLK_PIO_SM);
    uint mclk_offset = pio_add_program(
        PCM1860_RX_PIO,
        &pcm1860_mclk_program
    );
    pio_sm_config mclk_config =
        pcm1860_mclk_program_get_default_config(mclk_offset);
    sm_config_set_set_pins(&mclk_config, PCM1860_MCLK_GPIO, 1);
    set_pio_clock_rate(
        &mclk_config,
        AUDIO_SAMPLE_RATE * 512u
    );
    pio_gpio_init(PCM1860_RX_PIO, PCM1860_MCLK_GPIO);
    pio_sm_init(
        PCM1860_RX_PIO,
        PCM1860_MCLK_PIO_SM,
        mclk_offset,
        &mclk_config
    );
    pio_sm_set_consecutive_pindirs(
        PCM1860_RX_PIO,
        PCM1860_MCLK_PIO_SM,
        PCM1860_MCLK_GPIO,
        1,
        true
    );
    */

    dma_channel_claim(PCM1860_RX_DMA_CHANNEL);
    dma_channel_config dma_config =
        dma_channel_get_default_config(PCM1860_RX_DMA_CHANNEL);
    channel_config_set_dreq(&dma_config, DREQ_PIO1_RX0);
    channel_config_set_transfer_data_size(&dma_config, DMA_SIZE_32);
    channel_config_set_read_increment(&dma_config, false);
    channel_config_set_write_increment(&dma_config, true);
    channel_config_set_ring(
        &dma_config,
        true,
        PCM1860_RX_RING_SIZE_BITS
    );
    dma_channel_configure(
        PCM1860_RX_DMA_CHANNEL,
        &dma_config,
        pcm1860_i2s_rx_ring,
        &PCM1860_RX_PIO->rxf[PCM1860_RX_PIO_SM],
        // A ring-aligned reload keeps the live transfer count usable as a cursor.
        dma_encode_transfer_count_with_self_trigger(PCM1860_RX_DMA_RELOAD),
        true
    );

    pio_enable_sm_mask_in_sync(
        PCM1860_RX_PIO,
        (1u << PCM1860_RX_PIO_SM) |
        (1u << PCM1860_CLOCK_PIO_SM)
        // | (1u << PCM1860_MCLK_PIO_SM)
    );
}



int main()
{
    if (!set_sys_clock_khz(PCM1860_SYSTEM_CLOCK_KHZ, true)) {
        panic("Unable to set 144-MHz clock for PCM1860 I2S.\n");
    }
    stdio_init_all();
    const uint8_t *wav_starts[] = {
        drum_wav_start, guitar_wav_start, toms_wav_start
    };
    const uint8_t *wav_ends[] = {
        drum_wav_end, guitar_wav_end, toms_wav_end
    };
    WavClip wav_clips[3]{};
    for (size_t i = 0; i < 3; ++i) {
        const size_t size = (uintptr_t)wav_ends[i] - (uintptr_t)wav_starts[i];
        if (!wav_parse(wav_starts[i], size, AUDIO_SAMPLE_RATE, &wav_clips[i])) {
            panic("Invalid embedded WAV file %u\n", (unsigned)i);
        }
    }
    input_wav_playlist = {wav_clips, 3, 0, 0};
    init_sine_wave();
    init_dac_sck_low();
    audio_buffer_pool_t *audio_pool = init_audio();

    init_pcm1860_i2s_rx();
    critical_section_init(&controls_lock);
    multicore_launch_core1(ui_core1);
    if (multicore_fifo_pop_blocking() != 1u) {
        panic("Invalid UI core response\n");
    }

    static audio_effects::Tremolo tremolo_state[2]{};
    static audio_effects::ModulatedDelay vibrato_state[2]{};
    static audio_effects::ModulatedDelay chorus_state[2]{};
    static audio_effects::ModulatedDelay flanger_state[2]{};
    static audio_effects::Phaser phaser_state[2]{};
    static audio_effects::RingModulation ring_modulation_state[2]{};
    static audio_effects::DynamicsProcessor compressor_state{};
    static audio_effects::DynamicsProcessor limiter_state{};
    static audio_effects::DynamicsProcessor expander_state{};
    static audio_effects::DynamicsProcessor noise_gate_state{};
    static audio_effects::RoomReverb room_reverb_state[2]{};
    static audio_effects::TunedReverb plate_reverb_state[2]{};
    static audio_effects::TunedReverb chamber_reverb_state[2]{};
    static audio_effects::TunedReverb hall_reverb_state[2]{};
    static audio_effects::TunedReverb spring_reverb_state[2]{};
    static audio_effects::PitchShifter pitch_shifter_state[2]{};
    static audio_effects::TimeStretch time_stretch_state[2]{};
    static audio_effects::SpectralEffect spectral_effect_state[2]{};

    for (uint channel = 0; channel < 2; ++channel) {
        audio_effects::tremolo_init(
            tremolo_state[channel], AUDIO_SAMPLE_RATE, 1000, 0
        );
        audio_effects::vibrato_init(
            vibrato_state[channel], AUDIO_SAMPLE_RATE, 1000, 15000, 2000
        );
        audio_effects::chorus_init(
            chorus_state[channel], AUDIO_SAMPLE_RATE, 1000, 20000, 2000, 0
        );
        audio_effects::flanger_init(
            flanger_state[channel],
            AUDIO_SAMPLE_RATE,
            1000,
            2000,
            500,
            0,
            19661
        );
        audio_effects::phaser_init(
            phaser_state[channel], AUDIO_SAMPLE_RATE, 1000,
            PHASER_SWEEP_CENTER_Q14, PHASER_SWEEP_CENTER_Q14, 0
        );
        audio_effects::ring_modulation_init(
            ring_modulation_state[channel], AUDIO_SAMPLE_RATE, 440000, 0
        );
        audio_effects::room_reverb_init(
            room_reverb_state[channel], AUDIO_SAMPLE_RATE, 10, 10, 28, 0
        );
        audio_effects::tuned_reverb_init(
            plate_reverb_state[channel],
            AUDIO_SAMPLE_RATE,
            audio_effects::TunedReverbType::Plate,
            0
        );
        audio_effects::tuned_reverb_init(
            chamber_reverb_state[channel],
            AUDIO_SAMPLE_RATE,
            audio_effects::TunedReverbType::Chamber,
            0
        );
        audio_effects::tuned_reverb_init(
            hall_reverb_state[channel],
            AUDIO_SAMPLE_RATE,
            audio_effects::TunedReverbType::Hall,
            0
        );
        audio_effects::tuned_reverb_init(
            spring_reverb_state[channel],
            AUDIO_SAMPLE_RATE,
            audio_effects::TunedReverbType::Spring,
            0
        );
        audio_effects::pitch_shifter_init(pitch_shifter_state[channel], 0);
        audio_effects::time_stretch_init(time_stretch_state[channel], 0);
        audio_effects::spectral_effect_reset(
            spectral_effect_state[channel],
            audio_effects::SpectralEffectType::None
        );
    }

    audio_effects::compressor_init(
        compressor_state,
        AUDIO_SAMPLE_RATE,
        -18 * audio_effects::Q8_ONE,
        4 * audio_effects::Q8_ONE,
        5000,
        200000
    );
    audio_effects::limiter_init(
        limiter_state,
        AUDIO_SAMPLE_RATE,
        -1 * audio_effects::Q8_ONE,
        1000,
        100000
    );
    audio_effects::expander_init(
        expander_state,
        AUDIO_SAMPLE_RATE,
        -48 * audio_effects::Q8_ONE,
        4 * audio_effects::Q8_ONE,
        5000,
        200000
    );
    audio_effects::noise_gate_init(
        noise_gate_state,
        AUDIO_SAMPLE_RATE,
        -48 * audio_effects::Q8_ONE,
        3 * audio_effects::Q8_ONE,
        2000,
        100000,
        96 * audio_effects::Q8_ONE
    );

    // Core 0 waits for a complete input block and releases it only after
    // consuming every frame.
    auto audio_input = []() {
        static const StereoFrame *block = nullptr;
        static uint32_t index = 0;
        static uint32_t waits = 0;
        if (!block) {
            block = input_buffer.consumer_block();
            if (!block) {
                input_waits.store(++waits, std::memory_order_relaxed);
                do {
                    tight_loop_contents();
                    block = input_buffer.consumer_block();
                } while (!block);
            }
        }
        const StereoFrame frame = block[index++];
        if (index == INPUT_BLOCK_FRAMES) {
            input_buffer.consumer_release();
            block = nullptr;
            index = 0;
        }
        return frame;
    };

    auto process_spectral = [&](uint channel, int16_t sample) {
        return audio_effects::spectral_effect_process(
            spectral_effect_state[channel], sample,
            [channel](audio_effects::SpectralEffect &state, uint32_t current_sample) {
                const uint32_t start_us = time_us_32();
                audio_effects::spectral_effect_process_frame(state, current_sample);
                const uint32_t elapsed_us = time_us_32() - start_us;
                ++audio_timing.spectral_count[channel];
                audio_timing.spectral_total_us[channel] += elapsed_us;
                if (elapsed_us > audio_timing.spectral_max_us[channel]) {
                    audio_timing.spectral_max_us[channel] = elapsed_us;
                }
                audio_timing.hop = state.frame_hop;
                audio_timing.window = state.window_size;
            }
        );
    };

    int16_t previous_menu_position = -1;
    while (true) {
        critical_section_enter_blocking(&controls_lock);
        const UserControls controls = shared_controls;
        critical_section_exit(&controls_lock);
        const int16_t *LCD_Menu = controls.menu;
        const int16_t Pot1 = controls.pots.pot1;
        const int16_t Pot2 = controls.pots.pot2;
        const int16_t Pot3 = controls.pots.pot3;
        // Reset timing on every effect change; pitch, stretch, and spectral
        // effects also restart their streaming state.
        if (LCD_Menu[0] != previous_menu_position) {
            audio_timing = {};
            audio_timing.effect = static_cast<uint32_t>(LCD_Menu[0]);
            publish_audio_timing();
            if (LCD_Menu[0] == 15) {
                for (uint channel = 0; channel < 2; ++channel) {
                    audio_effects::pitch_shifter_init(
                        pitch_shifter_state[channel], 0
                    );
                }
            } else if (LCD_Menu[0] == 16) {
                for (uint channel = 0; channel < 2; ++channel) {
                    audio_effects::time_stretch_init(
                        time_stretch_state[channel], 0
                    );
                }
            } else if (LCD_Menu[0] == 17) {
                for (uint channel = 0; channel < 2; ++channel) {
                    audio_effects::spectral_effect_reset(
                        spectral_effect_state[channel],
                        audio_effects::SpectralEffectType::Mutation
                    );
                }
            } else if (LCD_Menu[0] == 18) {
                for (uint channel = 0; channel < 2; ++channel) {
                    audio_effects::spectral_effect_reset(
                        spectral_effect_state[channel],
                        audio_effects::SpectralEffectType::Denoising
                    );
                }
            } else if (LCD_Menu[0] == 19) {
                for (uint channel = 0; channel < 2; ++channel) {
                    audio_effects::spectral_effect_reset(
                        spectral_effect_state[channel],
                        audio_effects::SpectralEffectType::Robotization
                    );
                }
            } else if (LCD_Menu[0] == 20) {
                for (uint channel = 0; channel < 2; ++channel) {
                    audio_effects::spectral_effect_reset(
                        spectral_effect_state[channel],
                        audio_effects::SpectralEffectType::Whisperization
                    );
                }
            }
            previous_menu_position = LCD_Menu[0];
        }
        switch (LCD_Menu[0]) {
            case 0:
                // POT3 is intentionally unused for tremolo.
                for (uint channel = 0; channel < 2; ++channel) {
                    tremolo_state[channel].depth_q15 =
                        static_cast<uint16_t>(
                            map_potentiometer(
                                Pot1, 0, audio_effects::Q15_ONE
                            )
                        );
                    tremolo_state[channel].phase_step =
                        audio_effects::phase_step(
                            map_potentiometer(Pot2, 100, 12000),
                            AUDIO_SAMPLE_RATE
                        );
                }
                queue_stereo_effect_buffer(
                    audio_pool,
                    audio_input,
                    [&](uint channel, int16_t sample) {
                        return audio_effects::tremolo_process(
                            tremolo_state[channel], sample
                        );
                    }
                );
                break;
            case 1:
                // Vibrato has no wet/dry control; POT1 changes delay depth.
                for (uint channel = 0; channel < 2; ++channel) {
                    set_modulated_delay_controls(
                        vibrato_state[channel],
                        map_potentiometer(Pot2, 100, 10000),
                        map_potentiometer(Pot3, 10000, 30000),
                        map_potentiometer(Pot1, 0, 5000)
                    );
                }
                queue_stereo_effect_buffer(
                    audio_pool,
                    audio_input,
                    [&](uint channel, int16_t sample) {
                        return audio_effects::vibrato_process(
                            vibrato_state[channel], sample
                        );
                    }
                );
                break;
            case 2:
                // Chorus base delay is fixed at 20 ms.
                for (uint channel = 0; channel < 2; ++channel) {
                    set_modulated_delay_controls(
                        chorus_state[channel],
                        map_potentiometer(Pot2, 100, 5000),
                        20000,
                        map_potentiometer(Pot3, 0, 5000)
                    );
                    chorus_state[channel].mix_q15 =
                        static_cast<uint16_t>(
                            map_potentiometer(
                                Pot1, 0, audio_effects::Q15_ONE
                            )
                        );
                }
                queue_stereo_effect_buffer(
                    audio_pool,
                    audio_input,
                    [&](uint channel, int16_t sample) {
                        return audio_effects::chorus_process(
                            chorus_state[channel], sample
                        );
                    }
                );
                break;
            case 3:
                // Base delay and feedback remain fixed at 2 ms and 0.6.
                for (uint channel = 0; channel < 2; ++channel) {
                    set_modulated_delay_controls(
                        flanger_state[channel],
                        map_potentiometer(Pot2, 100, 10000),
                        2000,
                        map_potentiometer(Pot3, 0, 1500)
                    );
                    flanger_state[channel].mix_q15 =
                        static_cast<uint16_t>(
                            map_potentiometer(
                                Pot1, 0, audio_effects::Q15_ONE
                            )
                        );
                }
                queue_stereo_effect_buffer(
                    audio_pool,
                    audio_input,
                    [&](uint channel, int16_t sample) {
                        return audio_effects::flanger_process(
                            flanger_state[channel], sample
                        );
                    }
                );
                break;
            case 4: {
                // At 32 kHz the full sweep moves the first notch from
                // approximately 100 Hz to 3 kHz.
                const int32_t sweep_width_q14 =
                    map_potentiometer(Pot3, 0, PHASER_SWEEP_WIDTH_Q14);
                for (uint channel = 0; channel < 2; ++channel) {
                    phaser_state[channel].minimum_coefficient_q14 =
                        static_cast<int16_t>(
                            PHASER_SWEEP_CENTER_Q14 - sweep_width_q14 / 2
                        );
                    phaser_state[channel].maximum_coefficient_q14 =
                        static_cast<int16_t>(
                            PHASER_SWEEP_CENTER_Q14 + sweep_width_q14 / 2
                        );
                    phaser_state[channel].phase_step =
                        audio_effects::phase_step(
                            map_potentiometer(Pot2, 100, 5000),
                            AUDIO_SAMPLE_RATE
                        );
                    phaser_state[channel].mix_q15 =
                        static_cast<uint16_t>(
                            map_potentiometer(
                                Pot1, 0, audio_effects::Q15_ONE
                            )
                        );
                }
                queue_stereo_effect_buffer(
                    audio_pool,
                    audio_input,
                    [&](uint channel, int16_t sample) {
                        return audio_effects::phaser_process(
                            phaser_state[channel], sample
                        );
                    }
                );
                break;
            }
            case 5:
                // POT3 is intentionally unused for ring modulation.
                for (uint channel = 0; channel < 2; ++channel) {
                    ring_modulation_state[channel].mix_q15 =
                        static_cast<uint16_t>(
                            map_potentiometer(
                                Pot1, 0, audio_effects::Q15_ONE
                            )
                        );
                    ring_modulation_state[channel].phase_step =
                        audio_effects::phase_step(
                            map_potentiometer(Pot2, 20000, 2000000),
                            AUDIO_SAMPLE_RATE
                        );
                }
                queue_stereo_effect_buffer(
                    audio_pool,
                    audio_input,
                    [&](uint channel, int16_t sample) {
                        return audio_effects::ring_modulation_process(
                            ring_modulation_state[channel], sample
                        );
                    }
                );
                break;
            case 6: {
                // No wet/dry control; compressor attack remains fixed at 5 ms.
                const uint16_t ratio_q8 = static_cast<uint16_t>(
                    map_potentiometer(
                        Pot2,
                        audio_effects::Q8_ONE,
                        12 * audio_effects::Q8_ONE
                    )
                );
                compressor_state.threshold_dbfs_q8 =
                    map_potentiometer(
                        Pot1, -60 * audio_effects::Q8_ONE, 0
                    );
                compressor_state.compression_slope_q15 =
                    static_cast<uint16_t>(
                        (static_cast<uint32_t>(
                            ratio_q8 - audio_effects::Q8_ONE
                        ) * audio_effects::Q15_ONE) / ratio_q8
                    );
                compressor_state.release_shift =
                    audio_effects::time_to_envelope_shift(
                        map_potentiometer(Pot3, 10000, 1000000),
                        AUDIO_SAMPLE_RATE
                    );
                queue_linked_stereo_effect_buffer(
                    audio_pool,
                    audio_input,
                    [&](StereoFrame frame) {
                        audio_effects::compressor_process_linked(
                            compressor_state, frame.left, frame.right
                        );
                        return frame;
                    }
                );
                break;
            }
            case 7:
                // No mix control; limiter uses a hard ceiling, not a ratio.
                limiter_state.threshold_dbfs_q8 =
                    map_potentiometer(
                        Pot1, -24 * audio_effects::Q8_ONE, 0
                    );
                limiter_state.attack_shift =
                    audio_effects::time_to_envelope_shift(
                        map_potentiometer(Pot2, 100, 20000),
                        AUDIO_SAMPLE_RATE
                    );
                limiter_state.release_shift =
                    audio_effects::time_to_envelope_shift(
                        map_potentiometer(Pot3, 10000, 500000),
                        AUDIO_SAMPLE_RATE
                    );
                queue_linked_stereo_effect_buffer(
                    audio_pool,
                    audio_input,
                    [&](StereoFrame frame) {
                        audio_effects::limiter_process_linked(
                            limiter_state, frame.left, frame.right
                        );
                        return frame;
                    }
                );
                break;
            case 8: {
                // No wet/dry control; expander attack remains fixed at 5 ms.
                const uint16_t ratio_q8 = static_cast<uint16_t>(
                    map_potentiometer(
                        Pot2,
                        audio_effects::Q8_ONE,
                        8 * audio_effects::Q8_ONE
                    )
                );
                expander_state.threshold_dbfs_q8 =
                    map_potentiometer(
                        Pot1, -72 * audio_effects::Q8_ONE, 0
                    );
                expander_state.expansion_slope_q8 =
                    static_cast<uint16_t>(
                        ratio_q8 - audio_effects::Q8_ONE
                    );
                expander_state.release_shift =
                    audio_effects::time_to_envelope_shift(
                        map_potentiometer(Pot3, 10000, 1000000),
                        AUDIO_SAMPLE_RATE
                    );
                queue_linked_stereo_effect_buffer(
                    audio_pool,
                    audio_input,
                    [&](StereoFrame frame) {
                        audio_effects::expander_process_linked(
                            expander_state, frame.left, frame.right
                        );
                        return frame;
                    }
                );
                break;
            }
            case 9: {
                // No wet/dry control; gate attack is 2 ms and floor is -96 dB.
                const int32_t hysteresis_db_q8 =
                    map_potentiometer(
                        Pot2, 0, 12 * audio_effects::Q8_ONE
                    );
                noise_gate_state.threshold_dbfs_q8 =
                    map_potentiometer(
                        Pot1, -72 * audio_effects::Q8_ONE, 0
                    );
                noise_gate_state.gate_open_dbfs_q8 =
                    audio_effects::clamp_dbfs_q8(
                        noise_gate_state.threshold_dbfs_q8 +
                        hysteresis_db_q8 / 2
                    );
                noise_gate_state.gate_close_dbfs_q8 =
                    audio_effects::clamp_dbfs_q8(
                        noise_gate_state.threshold_dbfs_q8 -
                        hysteresis_db_q8 / 2
                    );
                noise_gate_state.release_shift =
                    audio_effects::time_to_envelope_shift(
                        map_potentiometer(Pot3, 10000, 1000000),
                        AUDIO_SAMPLE_RATE
                    );
                queue_linked_stereo_effect_buffer(
                    audio_pool,
                    audio_input,
                    [&](StereoFrame frame) {
                        audio_effects::noise_gate_process_linked(
                            noise_gate_state, frame.left, frame.right
                        );
                        return frame;
                    }
                );
                break;
            }
            case 10: {
                // POT2/POT3 span 1 m to the delay buffer's maximum dimension.
                // Height is fixed at 2.8 m.
                const int32_t maximum_dimension_dm =
                    static_cast<int32_t>(
                        audio_effects::room_reverb_max_dimension_dm(
                            AUDIO_SAMPLE_RATE
                        )
                    );
                const uint32_t room_length_dm =
                    static_cast<uint32_t>(
                        map_potentiometer(
                            Pot2, 10, maximum_dimension_dm
                        )
                    );
                const uint32_t room_width_dm =
                    static_cast<uint32_t>(
                        map_potentiometer(
                            Pot3, 10, maximum_dimension_dm
                        )
                    );
                for (uint channel = 0; channel < 2; ++channel) {
                    audio_effects::room_reverb_set_dimensions(
                        room_reverb_state[channel],
                        room_length_dm,
                        room_width_dm,
                        28
                    );
                    room_reverb_state[channel].mix_q15 =
                        static_cast<uint16_t>(
                            map_potentiometer(
                                Pot1, 0, audio_effects::Q15_ONE
                            )
                        );
                }
                queue_stereo_effect_buffer(
                    audio_pool,
                    audio_input,
                    [&](uint channel, int16_t sample) {
                        return audio_effects::room_reverb_process(
                            room_reverb_state[channel], sample
                        );
                    }
                );
                break;
            }
            case 11:
            case 12:
            case 13:
            case 14: {
                audio_effects::TunedReverb *reverb_states[2] = {
                    &plate_reverb_state[0],
                    &plate_reverb_state[1]
                };
                switch (LCD_Menu[0]) {
                    case 12:
                        reverb_states[0] = &chamber_reverb_state[0];
                        reverb_states[1] = &chamber_reverb_state[1];
                        break;
                    case 13:
                        reverb_states[0] = &hall_reverb_state[0];
                        reverb_states[1] = &hall_reverb_state[1];
                        break;
                    case 14:
                        reverb_states[0] = &spring_reverb_state[0];
                        reverb_states[1] = &spring_reverb_state[1];
                        break;
                    default:
                        break;
                }
                for (uint channel = 0; channel < 2; ++channel) {
                    reverb_states[channel]->mix_q15 =
                        static_cast<uint16_t>(
                            map_potentiometer(
                                Pot1, 0, audio_effects::Q15_ONE
                            )
                        );
                    // POT2 controls decay through feedback; POT3 controls damping.
                    reverb_states[channel]->comb_feedback_q15 =
                        static_cast<int16_t>(
                            map_potentiometer(Pot2, 18000, 32100)
                        );
                    reverb_states[channel]->damping_q15 =
                        static_cast<uint16_t>(
                            map_potentiometer(
                                Pot3, 4096, audio_effects::Q15_ONE
                            )
                        );
                }
                queue_stereo_effect_buffer(
                    audio_pool,
                    audio_input,
                    [&](uint channel, int16_t sample) {
                        return audio_effects::tuned_reverb_process(
                            *reverb_states[channel], sample
                        );
                    }
                );
                break;
            }
            case 15:
                for (uint channel = 0; channel < 2; ++channel) {
                    audio_effects::pitch_shifter_set_controls(
                        pitch_shifter_state[channel],
                        map_potentiometer(Pot2, -12, 12),
                        static_cast<uint32_t>(
                            map_potentiometer(Pot3, 64, 1536)
                        ),
                        static_cast<uint16_t>(
                            map_potentiometer(
                                Pot1, 0, audio_effects::Q15_ONE
                            )
                        )
                    );
                }
                queue_stereo_effect_buffer(
                    audio_pool,
                    audio_input,
                    [&](uint channel, int16_t sample) {
                        return audio_effects::pitch_shifter_process(
                            pitch_shifter_state[channel], sample
                        );
                    }
                );
                break;
            case 16:
                // Bounded SOLA reanchors when its finite history is exhausted.
                for (uint channel = 0; channel < 2; ++channel) {
                    audio_effects::time_stretch_set_controls(
                        time_stretch_state[channel],
                        static_cast<uint16_t>(
                            map_potentiometer(Pot2, 32768, 49152)
                        ),
                        static_cast<uint16_t>(
                            map_potentiometer(Pot3, 0, 32)
                        ),
                        static_cast<uint16_t>(
                            map_potentiometer(
                                Pot1, 0, audio_effects::Q15_ONE
                            )
                        )
                    );
                }
                queue_stereo_effect_buffer(
                    audio_pool,
                    audio_input,
                    [&](uint channel, int16_t sample) {
                        return audio_effects::time_stretch_process(
                            time_stretch_state[channel], sample
                        );
                    }
                );
                break;
            case 17:
                for (uint channel = 0; channel < 2; ++channel) {
                    audio_effects::spectral_effect_set_type(
                        spectral_effect_state[channel],
                        audio_effects::SpectralEffectType::Mutation
                    );
                    spectral_effect_state[channel].mix_q15 =
                        static_cast<uint16_t>(
                            map_potentiometer(
                                Pot1, 0, audio_effects::Q15_ONE
                            )
                        );
                    spectral_effect_state[channel].mutation_blend_q15 =
                        static_cast<uint16_t>(
                            map_potentiometer(
                                Pot2, 0, audio_effects::Q15_ONE
                            )
                        );
                    spectral_effect_state[channel].mutation_delay_samples =
                        static_cast<uint32_t>(
                            map_potentiometer(Pot3, 256, 3072)
                        );
                }
                queue_stereo_effect_buffer(
                    audio_pool,
                    audio_input,
                    process_spectral
                );
                break;
            case 18:
                for (uint channel = 0; channel < 2; ++channel) {
                    audio_effects::spectral_effect_set_type(
                        spectral_effect_state[channel],
                        audio_effects::SpectralEffectType::Denoising
                    );
                    spectral_effect_state[channel].mix_q15 =
                        static_cast<uint16_t>(
                            map_potentiometer(
                                Pot1, 0, audio_effects::Q15_ONE
                            )
                        );
                    spectral_effect_state[channel].noise_reduction_q8 =
                        static_cast<uint16_t>(
                            map_potentiometer(Pot2, 256, 2048)
                        );
                    spectral_effect_state[channel].noise_threshold =
                        static_cast<uint16_t>(
                            map_potentiometer(Pot3, 64, 4096)
                        );
                }
                queue_stereo_effect_buffer(
                    audio_pool,
                    audio_input,
                    process_spectral
                );
                break;
            case 19: {
                for (uint channel = 0; channel < 2; ++channel) {
                    audio_effects::spectral_effect_set_type(
                        spectral_effect_state[channel],
                        audio_effects::SpectralEffectType::Robotization
                    );
                }
                const int32_t robot_pitch_hz =
                    map_potentiometer(Pot2, 187, 750);
                for (uint channel = 0; channel < 2; ++channel) {
                    spectral_effect_state[channel].frame_hop =
                        static_cast<uint16_t>(
                            AUDIO_SAMPLE_RATE / robot_pitch_hz
                        );
                    spectral_effect_state[channel].window_size =
                        static_cast<uint16_t>(
                            map_potentiometer(Pot3, 64, 256)
                        );
                    spectral_effect_state[channel].mix_q15 =
                        static_cast<uint16_t>(
                            map_potentiometer(
                                Pot1, 0, audio_effects::Q15_ONE
                            )
                        );
                }
                queue_stereo_effect_buffer(
                    audio_pool,
                    audio_input,
                    process_spectral
                );
                break;
            }
            case 20:
                for (uint channel = 0; channel < 2; ++channel) {
                    audio_effects::spectral_effect_set_type(
                        spectral_effect_state[channel],
                        audio_effects::SpectralEffectType::Whisperization
                    );
                    spectral_effect_state[channel].whisper_phase_q15 =
                        static_cast<uint16_t>(
                            map_potentiometer(
                                Pot2, 0, audio_effects::Q15_ONE
                            )
                        );
                    spectral_effect_state[channel].window_size =
                        static_cast<uint16_t>(
                            map_potentiometer(Pot3, 64, 256)
                        );
                    spectral_effect_state[channel].mix_q15 =
                        static_cast<uint16_t>(
                            map_potentiometer(
                                Pot1, 0, audio_effects::Q15_ONE
                            )
                        );
                }
                queue_stereo_effect_buffer(
                    audio_pool,
                    audio_input,
                    process_spectral
                );
                break;
            default:
                break;
            }
    }
}
