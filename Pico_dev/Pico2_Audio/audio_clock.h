#ifndef AUDIO_CLOCK_H
#define AUDIO_CLOCK_H

#include <stdint.h>

// 64 DAC PIO cycles and 130 ADC PIO cycles per frame share one rate when
// their 8-bit fractional dividers are in the ratio 65:32.
static inline uint32_t audio_dac_clock_divider(uint32_t system_hz, uint32_t sample_hz) {
    const uint64_t denominator = (uint64_t)sample_hz * 65u;
    return (uint32_t)((((uint64_t)system_hz * 4u + denominator / 2u) /
                       denominator) * 65u);
}

#endif
