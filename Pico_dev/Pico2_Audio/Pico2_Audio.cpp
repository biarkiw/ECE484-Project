#include <stdio.h>
#include <math.h>

#define PICO_AUDIO_I2S_DATA_PIN 3
#define PICO_AUDIO_I2S_BCLK_PIN 4
#define PICO_AUDIO_I2S_LRCLK_PIN 2
#define PICO_AUDIO_I2S_PIO_SM 1
#define PICO_AUDIO_I2S_LRCLK_PIO_SM 2

#include "pico/audio_i2s.h"
#include "pico/stdlib.h"
#include "hardware/dma.h"
#include "hardware/pio.h"
#include "hardware/adc.h"
#include "hardware/clocks.h"
#include "hardware/i2c.h"
#include "audio_i2s.pio.h"
#include <string.h>

#define SINE_WAVE_TABLE_LEN 2048
#define SAMPLES_PER_BUFFER 256
#define AUDIO_SAMPLE_RATE 24000
#define ADC_CLOCK 14
#define ADC_FRQ_HZ 16934400
#define DELAY_TIME_MS 300
#define DELAY_SAMPLES (AUDIO_SAMPLE_RATE * DELAY_TIME_MS / 1000)
#define Q15_ONE 32768
#define DELAY_FEEDBACK_Q15 14746
#define DELAY_WET_Q15 16384
#define LCD_SDA_PIN 16
#define LCD_SCL_PIN 17
#define LCD_RST_PIN 18
#define LCD_I2C_ADDRESS 0x3C
#define LCD_COLUMNS 20

int16_t Pot1 = 0;
int16_t Pot2 = 0;
int16_t Pot3 = 0;


static int16_t sine_wave_table[SINE_WAVE_TABLE_LEN];
static int16_t delay_line[DELAY_SAMPLES];
static uint32_t delay_index;

// Feed the delayed sample back into the delay line, then mix dry and wet audio.
static int16_t process_delay_sample(int16_t input) {
    int32_t delayed = delay_line[delay_index];
    int32_t feedback = (delayed * DELAY_FEEDBACK_Q15) >> 15;
    int32_t delay_input = (int32_t)input + feedback;
    if (delay_input > INT16_MAX) delay_input = INT16_MAX;
    if (delay_input < INT16_MIN) delay_input = INT16_MIN;
    delay_line[delay_index] = (int16_t)delay_input;

    int32_t output =
        ((int32_t)input * (Q15_ONE - DELAY_WET_Q15) +
         delayed * DELAY_WET_Q15) >> 15;
    if (output > INT16_MAX) output = INT16_MAX;
    if (output < INT16_MIN) output = INT16_MIN;

    if (++delay_index == DELAY_SAMPLES) {
        delay_index = 0;
    }

    return (int16_t)output;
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

static void init_gpio_clock_output() {
    // GPIO14 has no GPOUT function on RP2350, so generate this clock with PIO.
    PIO pio = PICO_AUDIO_I2S_PIO == 0 ? pio0 : pio1;
    uint sm = pio_claim_unused_sm(pio, true);
    uint offset = pio_add_program(pio, &gpio_clock_program);

    pio_gpio_init(pio, ADC_CLOCK);

    pio_sm_config config = gpio_clock_program_get_default_config(offset);
    sm_config_set_set_pins(&config, ADC_CLOCK, 1);
    sm_config_set_clkdiv(
        &config,
        (float)clock_get_hz(clk_sys) / (2.0f * ADC_FRQ_HZ)
    );

    pio_sm_set_consecutive_pindirs(pio, sm, ADC_CLOCK, 1, true);
    pio_sm_init(pio, sm, offset, &config);
    pio_sm_set_enabled(pio, sm, true);
}

struct audio_buffer_pool *init_audio() {
    static audio_format_t audio_format = {
        .sample_freq = AUDIO_SAMPLE_RATE,
        .format = AUDIO_BUFFER_FORMAT_PCM_S16,
        .channel_count = 1,
    };

    static struct audio_buffer_format producer_format = {
        .format = &audio_format,
        .sample_stride = 2,
    };

    struct audio_buffer_pool *producer_pool = audio_new_producer_pool(
        &producer_format,
        3,
        SAMPLES_PER_BUFFER
    );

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

int main()
{
    stdio_init_all();
    init_display();

    adc_init();
    adc_gpio_init(26);
    adc_gpio_init(27);
    adc_gpio_init(28);

    for (int i = 0; i < SINE_WAVE_TABLE_LEN; i++) {
        sine_wave_table[i] =
            32767 * cosf(i * 2 * (float)(M_PI / SINE_WAVE_TABLE_LEN));
    }

    struct audio_buffer_pool *ap = init_audio();
    init_gpio_clock_output();
    uint32_t step = 0x200000;
    uint32_t pos = 0;
    uint32_t pos_max = 0x10000 * SINE_WAVE_TABLE_LEN;
    uint vol = 128;

    while (true) {
        poll_potentiometers();
        lcd_write_lines("Hello World!", "by Biarki");

        struct audio_buffer *buffer = take_audio_buffer(ap, true);
        int16_t *samples = (int16_t *)buffer->buffer->bytes;

        for (uint i = 0; i < buffer->max_sample_count; i++) {
            int16_t input_sample =
                (vol * sine_wave_table[pos >> 16u]) >> 8u;
            samples[i] = process_delay_sample(input_sample);
            pos += step;
            if (pos >= pos_max) pos -= pos_max;
        }

        buffer->sample_count = buffer->max_sample_count;
        give_audio_buffer(ap, buffer);
    }
}
