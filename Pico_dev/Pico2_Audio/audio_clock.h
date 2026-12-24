#ifndef AUDIO_CLOCK_H
#define AUDIO_CLOCK_H

#include <stdint.h>

// Return the DAC PIO divider in units of 1/256, rounded to the nearest
// multiple of 65. The DAC and ADC use 64 and 130 PIO cycles per frame;
// this quantization lets the ADC divider be exactly result / 65 * 32,
// so both run at the same sample rate. sample_hz must be nonzero, and the
// caller must ensure the resulting dividers fit the PIO hardware range.
static inline uint32_t audio_dac_clock_divider(uint32_t system_hz, uint32_t sample_hz) {
    const uint64_t denominator = (uint64_t)sample_hz * 65u;
    return (uint32_t)((((uint64_t)system_hz * 4u + denominator / 2u) /
                       denominator) * 65u);
}

#endif
