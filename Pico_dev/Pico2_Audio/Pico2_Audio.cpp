#include <stdio.h>
#include <math.h>

#define PICO_AUDIO_I2S_DATA_PIN 3
#define PICO_AUDIO_I2S_BCLK_PIN 4
#define PICO_AUDIO_I2S_LRCLK_PIN 2
#define PICO_AUDIO_I2S_PIO_SM 1
#define PICO_AUDIO_I2S_LRCLK_PIO_SM 2

#include "pico/audio_i2s.h"
#include "pico/stdlib.h"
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
#include "pcm1860_mclk.pio.h"
#include "audio_effects.h"
#include <string.h>

#define SINE_WAVE_TABLE_LEN 2048
#define SAMPLES_PER_BUFFER 256
#define AUDIO_SAMPLE_RATE 48000
#define PCM1860_CONTROL_GPIO_FIRST 6
#define PCM1860_INTERRUPT_GPIO 9
#define PCM1860_DOUT_GPIO 11
#define PCM1860_BCLK_GPIO 12
#define PCM1860_LRCLK_GPIO 13
#define PCM1860_MCLK_GPIO 14
#define PCM1860_RX_PIO pio1
#define PCM1860_RX_PIO_SM 0
#define PCM1860_CLOCK_PIO_SM 1
#define PCM1860_MCLK_PIO_SM 2
#define PCM1860_RX_DMA_CHANNEL 2
#define PCM1860_RX_RING_WORDS 512
#define PCM1860_RX_RING_SIZE_BITS 11
#define PCM1860_SYSTEM_CLOCK_KHZ 144000
#define DAC_SCK_PIN 5
// Strap the PCM5101A DEEMPH, FLT, and FMT pins low for no de-emphasis and I2S format.
#define LCD_SDA_PIN 16
#define LCD_SCL_PIN 17
#define LCD_RST_PIN 18
#define LCD_I2C_ADDRESS 0x3C
#define LCD_COLUMNS 20
#define LCD_MENU_POSITION_0_WRAP_VALUE 4
#define LCD_MENU_POSITION_1_WRAP_VALUE 8
#define BUTTON_GPIO_FIRST 19
#define BUTTON_COUNT 4

int16_t Pot1 = 0;
int16_t Pot2 = 0;
int16_t Pot3 = 0;

int16_t LCD_Menu[2] = {0, 0};

int16_t LCD_Update_Flag = 0;

enum Button {
    BUT1,
    BUT2,
    BUT3,
    BUT4
};

static volatile uint32_t button_events;
static volatile bool pcm1860_interrupt_pending;
static repeating_timer_t lcd_timer;

static int16_t sine_wave_table[SINE_WAVE_TABLE_LEN];
alignas(1u << PCM1860_RX_RING_SIZE_BITS)
uint32_t pcm1860_i2s_rx_ring[PCM1860_RX_RING_WORDS];
static uint32_t pcm1860_rx_read_index;
static bool pcm1860_rx_read_initialized;

static void __isr pcm1860_rx_dma_irq_handler() {
    if (dma_irqn_get_channel_status(1, PCM1860_RX_DMA_CHANNEL)) {
        dma_irqn_acknowledge_channel(1, PCM1860_RX_DMA_CHANNEL);
        dma_channel_set_trans_count(
            PCM1860_RX_DMA_CHANNEL,
            UINT32_MAX,
            true
        );
    }
}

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
        if (++LCD_Menu[index] >= wrap_value) {
            LCD_Menu[index] = 0;
        }
    } else if (adjustment < 0) {
        if (LCD_Menu[index] == 0) {
            LCD_Menu[index] = wrap_value - 1;
        } else {
            --LCD_Menu[index];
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



static void poll_potentiometers() {
    adc_select_input(0);
    Pot1 = adc_read();

    adc_select_input(1);
    Pot2 = adc_read();

    adc_select_input(2);
    Pot3 = adc_read();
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

static void LCD_IRQ_write() {
    LCD_Update_Flag = 1;
 
}

static bool lcd_timer_callback(repeating_timer_t *timer) {
    (void)timer;
    LCD_IRQ_write();
    return true;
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

static void init_dac_sck_low() {
    gpio_init(DAC_SCK_PIN);
    gpio_put(DAC_SCK_PIN, 0);
    gpio_set_dir(DAC_SCK_PIN, GPIO_OUT);
}

static void init_sine_wave() {
    const float angle_step =
        2.0f * 3.14159265358979323846f / SINE_WAVE_TABLE_LEN;
    for (uint i = 0; i < SINE_WAVE_TABLE_LEN; ++i) {
        sine_wave_table[i] = (int16_t)(32767.0f * sinf(i * angle_step));
    }
}

static void queue_sine_buffer(
    audio_buffer_pool_t *audio_pool,
    uint32_t *phase,
    uint32_t phase_step
) {
    audio_buffer_t *buffer = take_audio_buffer(audio_pool, true);
    int16_t *samples = (int16_t *)buffer->buffer->bytes;
    for (uint i = 0; i < buffer->max_sample_count; ++i) {
        samples[i] = sine_wave_table[*phase >> (32 - 11)];
        *phase += phase_step;
    }
    buffer->sample_count = buffer->max_sample_count;
    give_audio_buffer(audio_pool, buffer);
}

static void queue_pcm1860_buffer(audio_buffer_pool_t *audio_pool) {
    const uintptr_t ring_address = (uintptr_t)pcm1860_i2s_rx_ring;
    const uintptr_t write_address =
        (uintptr_t)dma_hw->ch[PCM1860_RX_DMA_CHANNEL].write_addr;
    uint32_t write_index =
        (uint32_t)((write_address - ring_address) / sizeof(uint32_t))
        & (PCM1860_RX_RING_WORDS - 1u);

    if (!pcm1860_rx_read_initialized) {
        pcm1860_rx_read_index =
            (write_index - 256u) & (PCM1860_RX_RING_WORDS - 1u);
        pcm1860_rx_read_initialized = true;
    }

    audio_buffer_t *buffer = take_audio_buffer(audio_pool, true);
    int16_t *samples = (int16_t *)buffer->buffer->bytes;
    for (uint i = 0; i < buffer->max_sample_count; ++i) {
        uint32_t word =
            pcm1860_i2s_rx_ring[
                pcm1860_rx_read_index & (PCM1860_RX_RING_WORDS - 1u)
            ];
        samples[i] = (int16_t)(word >> 16);
        ++pcm1860_rx_read_index;
    }
    buffer->sample_count = buffer->max_sample_count;
    give_audio_buffer(audio_pool, buffer);
}

static audio_buffer_pool_t *init_audio() {
    static audio_format_t audio_format = {
        .sample_freq = AUDIO_SAMPLE_RATE,
        .format = AUDIO_BUFFER_FORMAT_PCM_S16,
        .channel_count = 1,
    };

    static struct audio_buffer_format producer_format = {
        .format = &audio_format,
        .sample_stride = 2,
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
    gpio_pull_up(PCM1860_INTERRUPT_GPIO);
    gpio_set_irq_enabled(
        PCM1860_INTERRUPT_GPIO,
        GPIO_IRQ_EDGE_FALL,
        true
    );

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
    sm_config_set_clkdiv(
        &clock_config,
        (float)clock_get_hz(clk_sys) / (AUDIO_SAMPLE_RATE * 128.0f)
    );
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

    pio_sm_claim(PCM1860_RX_PIO, PCM1860_MCLK_PIO_SM);
    uint mclk_offset = pio_add_program(
        PCM1860_RX_PIO,
        &pcm1860_mclk_program
    );
    pio_sm_config mclk_config =
        pcm1860_mclk_program_get_default_config(mclk_offset);
    sm_config_set_set_pins(&mclk_config, PCM1860_MCLK_GPIO, 1);
    sm_config_set_clkdiv(
        &mclk_config,
        (float)clock_get_hz(clk_sys) / (AUDIO_SAMPLE_RATE * 512.0f)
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
    irq_add_shared_handler(
        DMA_IRQ_1,
        pcm1860_rx_dma_irq_handler,
        PICO_SHARED_IRQ_HANDLER_DEFAULT_ORDER_PRIORITY
    );
    dma_channel_set_irq1_enabled(PCM1860_RX_DMA_CHANNEL, true);
    irq_set_enabled(DMA_IRQ_1, true);
    dma_channel_configure(
        PCM1860_RX_DMA_CHANNEL,
        &dma_config,
        pcm1860_i2s_rx_ring,
        &PCM1860_RX_PIO->rxf[PCM1860_RX_PIO_SM],
        UINT32_MAX,
        true
    );

    pio_enable_sm_mask_in_sync(
        PCM1860_RX_PIO,
        (1u << PCM1860_RX_PIO_SM) |
        (1u << PCM1860_CLOCK_PIO_SM) |
        (1u << PCM1860_MCLK_PIO_SM)
    );
}



int main()
{
    if (!set_sys_clock_khz(PCM1860_SYSTEM_CLOCK_KHZ, true)) {
        panic("Unable to set 144-MHz clock for PCM1860 I2S.\n");
    }
    stdio_init_all();
    init_sine_wave();
    init_dac_sck_low();
    audio_buffer_pool_t *audio_pool = init_audio();

    init_buttons();
    init_pcm1860_i2s_rx();
    init_display();

    adc_init();
    adc_gpio_init(26);
    adc_gpio_init(27);
    adc_gpio_init(28);

    lcd_write_lines("Pico Audio", "by Biarki");

    sleep_ms(1000);

    if (!add_repeating_timer_us(-33333, lcd_timer_callback, nullptr, &lcd_timer)) {
        panic("Failed to start LCD update timer.\n");
    }

    uint32_t phase = 0;
    uint32_t SineFreq = 0;
    uint32_t sine_frequency_hz = 0;
    uint32_t sine_phase_step = 0;

    while (true) {
        poll_potentiometers();
        process_button_events();
        if (LCD_Update_Flag) {
            LCD_Update_Flag = 0;
        
            switch (LCD_Menu[0]) {
            case 0:
                //SineFreq = (uint32_t)Pot1 * 5u;
                lcd_write_lines("Current Frequency", "SineFreq");
                
                break;
            case 1:
                lcd_write_lines("Potentiometer 2", Pot2);
                break;
            case 2:
                lcd_write_lines("Potentiometer 3", Pot3);
                break;
            case 3:
                lcd_write_lines("Array State", LCD_Menu[1]);
                //SineFreq = ((uint32_t)LCD_Menu[1] * 500)+500;
                /*sine_frequency_hz = SineFreq;
                sine_phase_step =(uint32_t)(((uint64_t)sine_frequency_hz << 32) / AUDIO_SAMPLE_RATE);
                queue_sine_buffer(audio_pool, &phase, sine_phase_step);*/
            
                break;

            default:
                break;
            }
        }

        switch (LCD_Menu[0]) {
            case 0:
                queue_pcm1860_buffer(audio_pool);
                break;
            case 1:
                SineFreq = (uint32_t)Pot2 * 5u;
                break;
            case 2:
                SineFreq = (uint32_t)Pot3 * 5u;
                break;
            case 3:
                
                SineFreq = ((uint32_t)LCD_Menu[1] * 500)+500;
                sine_frequency_hz = SineFreq;
                sine_phase_step =(uint32_t)(((uint64_t)sine_frequency_hz << 32) / AUDIO_SAMPLE_RATE);
                queue_sine_buffer(audio_pool, &phase, sine_phase_step);
            
                break;

            default:
                break;
            }

        /*uint32_t sine_frequency_hz = SineFreq;
        uint32_t sine_phase_step =
            (uint32_t)(((uint64_t)sine_frequency_hz << 32) / AUDIO_SAMPLE_RATE);
        queue_sine_buffer(audio_pool, &phase, sine_phase_step); */
    }
}
