#ifndef AUDIO_EFFECTS_H
#define AUDIO_EFFECTS_H

#include <stdint.h>

namespace audio_effects {

constexpr uint32_t MAX_DELAY_SAMPLES = 2048;
constexpr int32_t Q15_ONE = 32768;
constexpr int32_t Q14_ONE = 16384;
constexpr int32_t Q8_ONE = 256;
// Rates use milli-hertz, delay times use microseconds, and gains use Q15/Q14.
// Dynamics thresholds and ratios use Q8; thresholds are signed dBFS values.

struct Tremolo {
    uint32_t phase;
    uint32_t phase_step;
    uint16_t depth_q15;
};

struct RingModulation {
    uint32_t phase;
    uint32_t phase_step;
    uint16_t mix_q15;
};

struct ModulatedDelay {
    uint32_t phase;
    uint32_t phase_step;
    uint32_t base_delay_q8;
    uint32_t depth_q8;
    uint16_t mix_q15;
    int16_t feedback_q15;
    uint32_t write_index;
    int16_t buffer[MAX_DELAY_SAMPLES];
};

struct Phaser {
    uint32_t phase;
    uint32_t phase_step;
    int16_t minimum_coefficient_q14;
    int16_t maximum_coefficient_q14;
    uint16_t mix_q15;
    int16_t previous_input[4];
    int16_t previous_output[4];
};

static constexpr int16_t SINE_TABLE_Q15[256] = {
    0, 804, 1608, 2410, 3212, 4011, 4808, 5602,
    6393, 7179, 7962, 8739, 9512, 10278, 11039, 11793,
    12539, 13279, 14010, 14732, 15446, 16151, 16846, 17530,
    18204, 18868, 19519, 20159, 20787, 21403, 22005, 22594,
    23170, 23731, 24279, 24811, 25329, 25832, 26319, 26790,
    27245, 27683, 28105, 28510, 28898, 29268, 29621, 29956,
    30273, 30571, 30852, 31113, 31356, 31580, 31785, 31971,
    32137, 32285, 32412, 32521, 32609, 32678, 32728, 32757,
    32767, 32757, 32728, 32678, 32609, 32521, 32412, 32285,
    32137, 31971, 31785, 31580, 31356, 31113, 30852, 30571,
    30273, 29956, 29621, 29268, 28898, 28510, 28105, 27683,
    27245, 26790, 26319, 25832, 25329, 24811, 24279, 23731,
    23170, 22594, 22005, 21403, 20787, 20159, 19519, 18868,
    18204, 17530, 16846, 16151, 15446, 14732, 14010, 13279,
    12539, 11793, 11039, 10278, 9512, 8739, 7962, 7179,
    6393, 5602, 4808, 4011, 3212, 2410, 1608, 804,
    0, -804, -1608, -2410, -3212, -4011, -4808, -5602,
    -6393, -7179, -7962, -8739, -9512, -10278, -11039, -11793,
    -12539, -13279, -14010, -14732, -15446, -16151, -16846, -17530,
    -18204, -18868, -19519, -20159, -20787, -21403, -22005, -22594,
    -23170, -23731, -24279, -24811, -25329, -25832, -26319, -26790,
    -27245, -27683, -28105, -28510, -28898, -29268, -29621, -29956,
    -30273, -30571, -30852, -31113, -31356, -31580, -31785, -31971,
    -32137, -32285, -32412, -32521, -32609, -32678, -32728, -32757,
    -32767, -32757, -32728, -32678, -32609, -32521, -32412, -32285,
    -32137, -31971, -31785, -31580, -31356, -31113, -30852, -30571,
    -30273, -29956, -29621, -29268, -28898, -28510, -28105, -27683,
    -27245, -26790, -26319, -25832, -25329, -24811, -24279, -23731,
    -23170, -22594, -22005, -21403, -20787, -20159, -19519, -18868,
    -18204, -17530, -16846, -16151, -15446, -14732, -14010, -13279,
    -12539, -11793, -11039, -10278, -9512, -8739, -7962, -7179,
    -6393, -5602, -4808, -4011, -3212, -2410, -1608, -804,
};

inline uint32_t phase_step(uint32_t rate_millihz, int32_t sample_rate_hz) {
    if (sample_rate_hz <= 0) {
        return 0;
    }
    const uint64_t nyquist_millihz =
        static_cast<uint64_t>(sample_rate_hz) * 500u;
    if (rate_millihz > nyquist_millihz) {
        rate_millihz = static_cast<uint32_t>(nyquist_millihz);
    }
    return static_cast<uint32_t>(
        (static_cast<uint64_t>(rate_millihz) << 32) /
        (static_cast<uint64_t>(sample_rate_hz) * 1000u)
    );
}

inline int16_t next_lfo(uint32_t &phase, uint32_t step) {
    const int16_t value = SINE_TABLE_Q15[phase >> 24];
    phase += step;
    return value;
}

inline int32_t clamp_sample(int32_t value) {
    if (value > 32767) {
        return 32767;
    }
    return value < -32768 ? -32768 : value;
}

inline int32_t multiply_q15(int32_t value, int32_t coefficient) {
    const int32_t product = value * coefficient;
    return product >= 0
        ? (product + 16384) / Q15_ONE
        : (product - 16384) / Q15_ONE;
}

inline int32_t multiply_q14(int32_t value, int32_t coefficient) {
    const int32_t product = value * coefficient;
    return product >= 0
        ? (product + 8192) / Q14_ONE
        : (product - 8192) / Q14_ONE;
}

inline uint16_t clamp_mix_q15(int32_t value) {
    if (value < 0) {
        return 0;
    }
    return static_cast<uint16_t>(value > Q15_ONE ? Q15_ONE : value);
}

inline uint32_t duration_to_samples_q8(
    uint32_t duration_us,
    int32_t sample_rate_hz
) {
    if (sample_rate_hz <= 0) {
        return 0;
    }
    const uint64_t maximum_duration_us =
        static_cast<uint64_t>(MAX_DELAY_SAMPLES - 1u) * 1000000u /
        static_cast<uint32_t>(sample_rate_hz);
    if (duration_us > maximum_duration_us) {
        duration_us = static_cast<uint32_t>(maximum_duration_us);
    }
    return static_cast<uint32_t>(
        static_cast<uint64_t>(duration_us) *
        static_cast<uint32_t>(sample_rate_hz) * Q8_ONE / 1000000u
    );
}

inline uint32_t delay_to_samples_q8(
    uint32_t delay_us,
    int32_t sample_rate_hz
) {
    const uint32_t delay =
        duration_to_samples_q8(delay_us, sample_rate_hz);
    return delay < Q8_ONE ? Q8_ONE : delay;
}

inline uint32_t modulated_delay_q8(
    const ModulatedDelay &state,
    int16_t lfo
) {
    const int32_t lfo_q7 = lfo >= 0
        ? (lfo + 128) / 256
        : (lfo - 128) / 256;
    const int32_t offset =
        static_cast<int32_t>(state.depth_q8) * lfo_q7 / 128;
    const int32_t delay =
        static_cast<int32_t>(state.base_delay_q8) + offset;
    const int32_t maximum_delay =
        static_cast<int32_t>((MAX_DELAY_SAMPLES - 1u) * Q8_ONE);
    if (delay < Q8_ONE) {
        return Q8_ONE;
    }
    return static_cast<uint32_t>(
        delay > maximum_delay ? maximum_delay : delay
    );
}

inline int16_t read_delay(
    const ModulatedDelay &state,
    uint32_t delay_q8
) {
    const uint32_t whole_samples = delay_q8 / Q8_ONE;
    const uint32_t fraction = delay_q8 % Q8_ONE;
    const uint32_t newer_index =
        (state.write_index - whole_samples) & (MAX_DELAY_SAMPLES - 1u);
    const uint32_t older_index =
        (newer_index - 1u) & (MAX_DELAY_SAMPLES - 1u);
    const int32_t newer_weight = Q8_ONE - static_cast<int32_t>(fraction);
    const int32_t mixed =
        static_cast<int32_t>(state.buffer[newer_index]) * newer_weight +
        static_cast<int32_t>(state.buffer[older_index]) *
            static_cast<int32_t>(fraction);
    return static_cast<int16_t>(mixed / Q8_ONE);
}

inline void write_delay(ModulatedDelay &state, int32_t value) {
    state.buffer[state.write_index] =
        static_cast<int16_t>(clamp_sample(value));
    state.write_index =
        (state.write_index + 1u) & (MAX_DELAY_SAMPLES - 1u);
}

inline int16_t mix_samples(
    int16_t dry,
    int16_t wet,
    uint16_t mix_q15
) {
    const int32_t dry_weight = Q15_ONE - mix_q15;
    const int32_t mixed =
        static_cast<int32_t>(dry) * dry_weight +
        static_cast<int32_t>(wet) * mix_q15;
    return static_cast<int16_t>(mixed / Q15_ONE);
}

inline void tremolo_init(
    Tremolo &state,
    int32_t sample_rate_hz,
    uint32_t rate_millihz,
    uint16_t depth_q15
) {
    state.phase = 0;
    state.phase_step = phase_step(rate_millihz, sample_rate_hz);
    state.depth_q15 = clamp_mix_q15(depth_q15);
}

inline int16_t tremolo_process(Tremolo &state, int16_t input) {
    const int32_t lfo = next_lfo(state.phase, state.phase_step);
    const uint32_t gain_reduction =
        static_cast<uint32_t>(state.depth_q15) *
        static_cast<uint32_t>(Q15_ONE + lfo) / 65536u;
    const int32_t gain_q15 =
        Q15_ONE - static_cast<int32_t>(gain_reduction);
    return static_cast<int16_t>(
        multiply_q15(input, gain_q15)
    );
}

inline void vibrato_init(
    ModulatedDelay &state,
    int32_t sample_rate_hz,
    uint32_t rate_millihz,
    uint32_t center_delay_us,
    uint32_t depth_us
) {
    state.phase = 0;
    state.phase_step = phase_step(rate_millihz, sample_rate_hz);
    state.base_delay_q8 =
        delay_to_samples_q8(center_delay_us, sample_rate_hz);
    state.depth_q8 =
        duration_to_samples_q8(depth_us, sample_rate_hz);
    if (state.depth_q8 > state.base_delay_q8 - Q8_ONE) {
        state.depth_q8 = state.base_delay_q8 - Q8_ONE;
    }
    state.mix_q15 = Q15_ONE;
    state.feedback_q15 = 0;
    state.write_index = 0;
    for (uint32_t i = 0; i < MAX_DELAY_SAMPLES; ++i) {
        state.buffer[i] = 0;
    }
}

inline int16_t vibrato_process(ModulatedDelay &state, int16_t input) {
    const int16_t lfo = next_lfo(state.phase, state.phase_step);
    const int16_t output =
        read_delay(state, modulated_delay_q8(state, lfo));
    write_delay(state, input);
    return output;
}

inline void chorus_init(
    ModulatedDelay &state,
    int32_t sample_rate_hz,
    uint32_t rate_millihz,
    uint32_t base_delay_us,
    uint32_t depth_us,
    uint16_t mix_q15
) {
    vibrato_init(
        state, sample_rate_hz, rate_millihz, base_delay_us, depth_us
    );
    state.mix_q15 = clamp_mix_q15(mix_q15);
}

inline int16_t chorus_process(ModulatedDelay &state, int16_t input) {
    const int16_t lfo = next_lfo(state.phase, state.phase_step);
    const int16_t delayed =
        read_delay(state, modulated_delay_q8(state, lfo));
    write_delay(state, input);
    return mix_samples(input, delayed, state.mix_q15);
}

inline void flanger_init(
    ModulatedDelay &state,
    int32_t sample_rate_hz,
    uint32_t rate_millihz,
    uint32_t base_delay_us,
    uint32_t depth_us,
    uint16_t mix_q15,
    int16_t feedback_q15
) {
    chorus_init(
        state,
        sample_rate_hz,
        rate_millihz,
        base_delay_us,
        depth_us,
        mix_q15
    );
    const int32_t maximum_feedback = 31129;
    if (feedback_q15 > maximum_feedback) {
        feedback_q15 = maximum_feedback;
    } else if (feedback_q15 < -maximum_feedback) {
        feedback_q15 = -maximum_feedback;
    }
    state.feedback_q15 = feedback_q15;
}

inline int16_t flanger_process(ModulatedDelay &state, int16_t input) {
    const int16_t lfo = next_lfo(state.phase, state.phase_step);
    const int16_t delayed =
        read_delay(state, modulated_delay_q8(state, lfo));
    write_delay(
        state,
        input + multiply_q15(delayed, state.feedback_q15)
    );
    return mix_samples(input, delayed, state.mix_q15);
}

inline void phaser_init(
    Phaser &state,
    int32_t sample_rate_hz,
    uint32_t rate_millihz,
    int16_t minimum_coefficient_q14,
    int16_t maximum_coefficient_q14,
    uint16_t mix_q15
) {
    state.phase = 0;
    state.phase_step = phase_step(rate_millihz, sample_rate_hz);
    const int16_t maximum_coefficient = 15564;
    if (minimum_coefficient_q14 > maximum_coefficient) {
        minimum_coefficient_q14 = maximum_coefficient;
    } else if (minimum_coefficient_q14 < -maximum_coefficient) {
        minimum_coefficient_q14 = -maximum_coefficient;
    }
    if (maximum_coefficient_q14 > maximum_coefficient) {
        maximum_coefficient_q14 = maximum_coefficient;
    } else if (maximum_coefficient_q14 < -maximum_coefficient) {
        maximum_coefficient_q14 = -maximum_coefficient;
    }
    if (minimum_coefficient_q14 > maximum_coefficient_q14) {
        const int16_t temporary = minimum_coefficient_q14;
        minimum_coefficient_q14 = maximum_coefficient_q14;
        maximum_coefficient_q14 = temporary;
    }
    state.minimum_coefficient_q14 = minimum_coefficient_q14;
    state.maximum_coefficient_q14 = maximum_coefficient_q14;
    state.mix_q15 = clamp_mix_q15(mix_q15);
    for (uint32_t i = 0; i < 4; ++i) {
        state.previous_input[i] = 0;
        state.previous_output[i] = 0;
    }
}

inline int16_t phaser_process(Phaser &state, int16_t input) {
    const int32_t lfo = next_lfo(state.phase, state.phase_step);
    const int32_t coefficient =
        state.minimum_coefficient_q14 +
        (Q15_ONE + lfo) *
            (state.maximum_coefficient_q14 -
             state.minimum_coefficient_q14) / (2 * Q15_ONE);
    int16_t output = input;
    for (uint32_t i = 0; i < 4; ++i) {
        const int32_t allpass_output =
            multiply_q14(coefficient, output) +
            state.previous_input[i] -
            multiply_q14(coefficient, state.previous_output[i]);
        const int16_t bounded_output =
            static_cast<int16_t>(clamp_sample(allpass_output));
        state.previous_input[i] = output;
        state.previous_output[i] = bounded_output;
        output = bounded_output;
    }
    return mix_samples(input, output, state.mix_q15);
}

inline void ring_modulation_init(
    RingModulation &state,
    int32_t sample_rate_hz,
    uint32_t carrier_millihz,
    uint16_t mix_q15
) {
    state.phase = 0;
    state.phase_step = phase_step(carrier_millihz, sample_rate_hz);
    state.mix_q15 = clamp_mix_q15(mix_q15);
}

inline int16_t ring_modulation_process(
    RingModulation &state,
    int16_t input
) {
    const int32_t carrier = next_lfo(state.phase, state.phase_step);
    const int32_t gain_q15 =
        Q15_ONE - state.mix_q15 +
        multiply_q15(state.mix_q15, carrier);
    return static_cast<int16_t>(multiply_q15(input, gain_q15));
}

struct DynamicsProcessor {
    int32_t envelope_q8;
    int32_t threshold_dbfs_q8;
    int32_t gate_open_dbfs_q8;
    int32_t gate_close_dbfs_q8;
    uint16_t compression_slope_q15;
    uint16_t expansion_slope_q8;
    uint16_t gain_q15;
    uint16_t gate_floor_q15;
    uint8_t attack_shift;
    uint8_t release_shift;
    bool gate_open;
};

static constexpr uint16_t LOG2_MANTISSA_Q8[256] = {
    0, 1, 3, 4, 6, 7, 9, 10, 11, 13, 14, 16, 17, 18, 20, 21,
    22, 24, 25, 26, 28, 29, 30, 32, 33, 34, 36, 37, 38, 40, 41, 42,
    44, 45, 46, 47, 49, 50, 51, 52, 54, 55, 56, 57, 59, 60, 61, 62,
    63, 65, 66, 67, 68, 69, 71, 72, 73, 74, 75, 77, 78, 79, 80, 81,
    82, 84, 85, 86, 87, 88, 89, 90, 92, 93, 94, 95, 96, 97, 98, 99,
    100, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 116, 117,
    118, 119, 120, 121, 122, 123, 124, 125, 126, 127, 128, 129, 130, 131, 132, 133,
    134, 135, 136, 137, 138, 139, 140, 141, 142, 143, 144, 145, 146, 147, 148, 149,
    150, 151, 152, 153, 154, 155, 155, 156, 157, 158, 159, 160, 161, 162, 163, 164,
    165, 166, 167, 168, 169, 169, 170, 171, 172, 173, 174, 175, 176, 177, 178, 178,
    179, 180, 181, 182, 183, 184, 185, 185, 186, 187, 188, 189, 190, 191, 192, 192,
    193, 194, 195, 196, 197, 198, 198, 199, 200, 201, 202, 203, 203, 204, 205, 206,
    207, 208, 208, 209, 210, 211, 212, 212, 213, 214, 215, 216, 216, 217, 218, 219,
    220, 220, 221, 222, 223, 224, 224, 225, 226, 227, 228, 228, 229, 230, 231, 231,
    232, 233, 234, 234, 235, 236, 237, 238, 238, 239, 240, 241, 241, 242, 243, 244,
    244, 245, 246, 247, 247, 248, 249, 249, 250, 251, 252, 252, 253, 254, 255, 255,
};

static constexpr uint16_t GAIN_ATTENUATION_DB_Q15[97] = {
    32768, 29205, 26029, 23198, 20675, 18427, 16423, 14637,
    13045, 11627, 10362, 9235, 8231, 7336, 6538, 5827,
    5193, 4629, 4125, 3677, 3277, 2920, 2603, 2320,
    2068, 1843, 1642, 1464, 1305, 1163, 1036, 924,
    823, 734, 654, 583, 519, 463, 413, 368,
    328, 292, 260, 232, 207, 184, 164, 146,
    130, 116, 104, 92, 82, 73, 65, 58,
    52, 46, 41, 37, 33, 29, 26, 23,
    21, 18, 16, 15, 13, 12, 10, 9,
    8, 7, 7, 6, 5, 5, 4, 4,
    3, 3, 3, 2, 2, 2, 2, 1,
    1, 1, 1, 1, 1, 1, 1, 1,
    1,
};

inline int32_t clamp_dbfs_q8(int32_t value) {
    if (value < -96 * Q8_ONE) {
        return -96 * Q8_ONE;
    }
    return value > 0 ? 0 : value;
}

inline uint8_t time_to_envelope_shift(
    uint32_t time_us,
    int32_t sample_rate_hz
) {
    if (time_us == 0 || sample_rate_hz <= 0) {
        return 0;
    }
    const uint64_t samples =
        (static_cast<uint64_t>(time_us) *
         static_cast<uint32_t>(sample_rate_hz) + 999999u) / 1000000u;
    uint64_t power_of_two = 1;
    uint8_t shift = 0;
    while (power_of_two < samples && shift < 30) {
        power_of_two <<= 1;
        ++shift;
    }
    return shift;
}

inline int32_t smooth_envelope(
    int32_t current_q8,
    int32_t target_q8,
    uint8_t shift
) {
    const int32_t difference = target_q8 - current_q8;
    if (difference == 0 || shift == 0) {
        return target_q8;
    }
    const int32_t divisor = 1u << shift;
    const int32_t magnitude =
        difference < 0 ? -difference : difference;
    int32_t step = (magnitude + divisor - 1) / divisor;
    if (difference < 0) {
        step = -step;
    }
    return current_q8 + step;
}

inline int32_t dynamics_envelope_dbfs_q8(DynamicsProcessor &state) {
    int32_t highest_bit = 0;
    uint32_t normalized = static_cast<uint32_t>(state.envelope_q8);
    if (normalized == 0) {
        return -96 * Q8_ONE;
    }
    if (normalized >= (1u << 16)) {
        normalized >>= 16;
        highest_bit += 16;
    }
    if (normalized >= (1u << 8)) {
        normalized >>= 8;
        highest_bit += 8;
    }
    if (normalized >= (1u << 4)) {
        normalized >>= 4;
        highest_bit += 4;
    }
    if (normalized >= (1u << 2)) {
        normalized >>= 2;
        highest_bit += 2;
    }
    if (normalized >= (1u << 1)) {
        normalized >>= 1;
        ++highest_bit;
    }

    uint32_t mantissa_q15 = static_cast<uint32_t>(state.envelope_q8);
    if (highest_bit > 15) {
        mantissa_q15 >>= highest_bit - 15;
    } else {
        mantissa_q15 <<= 15 - highest_bit;
    }
    const uint32_t table_index = (mantissa_q15 - 32768u) >> 7;
    const int32_t log2_q8 =
        (highest_bit - 23) * Q8_ONE +
        LOG2_MANTISSA_Q8[table_index];
    return log2_q8 * 1541 / Q8_ONE;
}

inline int32_t update_dynamics_envelope(
    DynamicsProcessor &state,
    int16_t input
) {
    const int32_t sample = input;
    const int32_t magnitude = sample < 0 ? -sample : sample;
    const int32_t target_q8 = magnitude * Q8_ONE;
    const uint8_t smoothing_shift =
        target_q8 > state.envelope_q8
            ? state.attack_shift
            : state.release_shift;
    state.envelope_q8 =
        smooth_envelope(state.envelope_q8, target_q8, smoothing_shift);
    return dynamics_envelope_dbfs_q8(state);
}

inline uint16_t gain_from_attenuation_db_q8(int32_t attenuation_db_q8) {
    if (attenuation_db_q8 < 0) {
        attenuation_db_q8 = 0;
    } else if (attenuation_db_q8 > 96 * Q8_ONE) {
        attenuation_db_q8 = 96 * Q8_ONE;
    }
    const uint32_t whole_db =
        static_cast<uint32_t>(attenuation_db_q8) / Q8_ONE;
    const uint32_t fraction =
        static_cast<uint32_t>(attenuation_db_q8) % Q8_ONE;
    const int32_t lower_gain = GAIN_ATTENUATION_DB_Q15[whole_db];
    const int32_t upper_gain =
        GAIN_ATTENUATION_DB_Q15[whole_db < 96 ? whole_db + 1 : whole_db];
    const int32_t gain =
        lower_gain + (upper_gain - lower_gain) *
            static_cast<int32_t>(fraction) / Q8_ONE;
    return static_cast<uint16_t>(gain);
}

inline void dynamics_init(
    DynamicsProcessor &state,
    int32_t sample_rate_hz,
    int32_t threshold_dbfs_q8,
    uint32_t attack_us,
    uint32_t release_us
) {
    state.envelope_q8 = 0;
    state.threshold_dbfs_q8 = clamp_dbfs_q8(threshold_dbfs_q8);
    state.gate_open_dbfs_q8 = state.threshold_dbfs_q8;
    state.gate_close_dbfs_q8 = state.threshold_dbfs_q8;
    state.compression_slope_q15 = 0;
    state.expansion_slope_q8 = 0;
    state.gain_q15 = Q15_ONE;
    state.gate_floor_q15 = 0;
    state.attack_shift =
        time_to_envelope_shift(attack_us, sample_rate_hz);
    state.release_shift =
        time_to_envelope_shift(release_us, sample_rate_hz);
    state.gate_open = true;
}

inline uint16_t bounded_ratio_q8(uint16_t ratio_q8) {
    if (ratio_q8 < Q8_ONE) {
        return Q8_ONE;
    }
    return ratio_q8 > 16 * Q8_ONE ? 16 * Q8_ONE : ratio_q8;
}

inline int16_t apply_dynamics_gain(
    int16_t input,
    int32_t attenuation_db_q8
) {
    const uint16_t gain_q15 =
        gain_from_attenuation_db_q8(attenuation_db_q8);
    return static_cast<int16_t>(multiply_q15(input, gain_q15));
}

inline void compressor_init(
    DynamicsProcessor &state,
    int32_t sample_rate_hz,
    int32_t threshold_dbfs_q8,
    uint16_t ratio_q8,
    uint32_t attack_us,
    uint32_t release_us
) {
    dynamics_init(
        state,
        sample_rate_hz,
        threshold_dbfs_q8,
        attack_us,
        release_us
    );
    ratio_q8 = bounded_ratio_q8(ratio_q8);
    state.compression_slope_q15 = static_cast<uint16_t>(
        (static_cast<uint32_t>(ratio_q8 - Q8_ONE) * Q15_ONE) /
        ratio_q8
    );
}

inline int16_t compressor_process(
    DynamicsProcessor &state,
    int16_t input
) {
    const int32_t level_dbfs_q8 =
        update_dynamics_envelope(state, input);
    int32_t attenuation_db_q8 = 0;
    if (level_dbfs_q8 > state.threshold_dbfs_q8) {
        attenuation_db_q8 =
            (level_dbfs_q8 - state.threshold_dbfs_q8) *
            state.compression_slope_q15 / Q15_ONE;
    }
    return apply_dynamics_gain(input, attenuation_db_q8);
}

inline void limiter_init(
    DynamicsProcessor &state,
    int32_t sample_rate_hz,
    int32_t threshold_dbfs_q8,
    uint32_t attack_us,
    uint32_t release_us
) {
    dynamics_init(
        state,
        sample_rate_hz,
        threshold_dbfs_q8,
        attack_us,
        release_us
    );
}

inline int16_t limiter_process(
    DynamicsProcessor &state,
    int16_t input
) {
    const int32_t level_dbfs_q8 =
        update_dynamics_envelope(state, input);
    int32_t attenuation_db_q8 = 0;
    if (level_dbfs_q8 > state.threshold_dbfs_q8) {
        attenuation_db_q8 =
            level_dbfs_q8 - state.threshold_dbfs_q8;
    }
    int32_t output = apply_dynamics_gain(input, attenuation_db_q8);
    const int32_t ceiling = multiply_q15(
        32767,
        gain_from_attenuation_db_q8(-state.threshold_dbfs_q8)
    );
    if (output > ceiling) {
        output = ceiling;
    } else if (output < -ceiling) {
        output = -ceiling;
    }
    return static_cast<int16_t>(output);
}

inline void expander_init(
    DynamicsProcessor &state,
    int32_t sample_rate_hz,
    int32_t threshold_dbfs_q8,
    uint16_t ratio_q8,
    uint32_t attack_us,
    uint32_t release_us
) {
    dynamics_init(
        state,
        sample_rate_hz,
        threshold_dbfs_q8,
        attack_us,
        release_us
    );
    ratio_q8 = bounded_ratio_q8(ratio_q8);
    state.expansion_slope_q8 =
        static_cast<uint16_t>(ratio_q8 - Q8_ONE);
}

inline int16_t expander_process(
    DynamicsProcessor &state,
    int16_t input
) {
    const int32_t level_dbfs_q8 =
        update_dynamics_envelope(state, input);
    int32_t attenuation_db_q8 = 0;
    if (level_dbfs_q8 < state.threshold_dbfs_q8) {
        attenuation_db_q8 =
            (state.threshold_dbfs_q8 - level_dbfs_q8) *
            state.expansion_slope_q8 / Q8_ONE;
    }
    return apply_dynamics_gain(input, attenuation_db_q8);
}

inline void noise_gate_init(
    DynamicsProcessor &state,
    int32_t sample_rate_hz,
    int32_t threshold_dbfs_q8,
    uint16_t hysteresis_db_q8,
    uint32_t attack_us,
    uint32_t release_us,
    uint16_t floor_attenuation_db_q8
) {
    dynamics_init(
        state,
        sample_rate_hz,
        threshold_dbfs_q8,
        attack_us,
        release_us
    );
    const int32_t hysteresis =
        hysteresis_db_q8 > 24 * Q8_ONE
            ? 24 * Q8_ONE
            : hysteresis_db_q8;
    state.gate_open_dbfs_q8 = clamp_dbfs_q8(
        state.threshold_dbfs_q8 + hysteresis / 2
    );
    state.gate_close_dbfs_q8 = clamp_dbfs_q8(
        state.threshold_dbfs_q8 - hysteresis / 2
    );
    const int32_t floor_attenuation =
        floor_attenuation_db_q8 > 96 * Q8_ONE
            ? 96 * Q8_ONE
            : floor_attenuation_db_q8;
    state.gate_floor_q15 =
        gain_from_attenuation_db_q8(floor_attenuation);
    state.gain_q15 = state.gate_floor_q15;
    state.gate_open = false;
}

inline int16_t noise_gate_process(
    DynamicsProcessor &state,
    int16_t input
) {
    const int32_t level_dbfs_q8 =
        update_dynamics_envelope(state, input);
    if (state.gate_open) {
        if (level_dbfs_q8 < state.gate_close_dbfs_q8) {
            state.gate_open = false;
        }
    } else if (level_dbfs_q8 >= state.gate_open_dbfs_q8) {
        state.gate_open = true;
    }

    const uint16_t target_gain_q15 =
        state.gate_open ? Q15_ONE : state.gate_floor_q15;
    if (state.gain_q15 != target_gain_q15) {
        const uint8_t shift = target_gain_q15 > state.gain_q15
            ? state.attack_shift
            : state.release_shift;
        if (shift == 0) {
            state.gain_q15 = target_gain_q15;
        } else {
            const int32_t difference =
                static_cast<int32_t>(target_gain_q15) - state.gain_q15;
            const int32_t divisor = 1u << shift;
            const int32_t magnitude =
                difference < 0 ? -difference : difference;
            int32_t step = (magnitude + divisor - 1) / divisor;
            if (difference < 0) {
                step = -step;
            }
            state.gain_q15 = static_cast<uint16_t>(
                static_cast<int32_t>(state.gain_q15) + step
            );
        }
    }
    return static_cast<int16_t>(multiply_q15(input, state.gain_q15));
}

}  // namespace audio_effects

#endif
