#ifndef AUDIO_EFFECTS_H
#define AUDIO_EFFECTS_H

#include <stdint.h>

#ifndef AUDIO_SPECTRAL_FLOAT
#define AUDIO_SPECTRAL_FLOAT 0
#endif

#if AUDIO_SPECTRAL_FLOAT
#include <math.h>
#endif

namespace audio_effects {

// Buffers indexed with a bit mask must retain their power-of-two lengths.
constexpr uint32_t MAX_DELAY_SAMPLES = 2048;
constexpr int32_t Q15_ONE = 32768;
constexpr int32_t Q14_ONE = 16384;
constexpr int32_t Q8_ONE = 256;
constexpr uint32_t ROOM_REVERB_COMB_COUNT = 4;
constexpr uint32_t ROOM_REVERB_DIFFUSION_1_LENGTH = 347;
constexpr uint32_t ROOM_REVERB_DIFFUSION_2_LENGTH = 113;
constexpr uint32_t ROOM_REVERB_MAX_DIMENSION_DM = 40960;
constexpr uint32_t TUNED_REVERB_COMB_COUNT = 4;
constexpr uint32_t VOICE_FFT_SIZE = 256;
constexpr uint32_t VOICE_FFT_BINS = VOICE_FFT_SIZE / 2u + 1u;
constexpr uint32_t VOICE_FFT_HOP = 64;
constexpr uint32_t VOICE_INPUT_HISTORY_LENGTH = 4096;
constexpr uint32_t VOICE_OUTPUT_LENGTH = 512;
constexpr uint32_t SOLA_FRAME_SIZE = 256;
constexpr uint32_t SOLA_HOP_SIZE = SOLA_FRAME_SIZE / 2u;
constexpr uint32_t SOLA_INPUT_HISTORY_LENGTH = 32768;
constexpr uint32_t SOLA_OUTPUT_LENGTH = 512;
// Samples are signed 16-bit PCM. Rates use millihertz, delay times use
// microseconds, and gains use Q15/Q14 (unity is 32768/16384). Q8 values
// have 256 units per sample, dB, or ratio unit as appropriate; dynamics
// thresholds are signed dBFS. Initialize each state before processing and
// use separate state per channel unless calling a linked stereo processor.

// Oscillator phase wraps naturally over one cycle in 32 bits.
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

// Shared circular delay state for vibrato, chorus, and flanger.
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

// Four cascaded all-pass stages, with coefficients swept by an LFO.
struct Phaser {
    uint32_t phase;
    uint32_t phase_step;
    int16_t minimum_coefficient_q14;
    int16_t maximum_coefficient_q14;
    uint16_t mix_q15;
    int16_t previous_input[4];
    int16_t previous_output[4];
};

// Four feedback combs model room dimensions in decimeters; two all-pass
// delay lines diffuse their combined output.
struct RoomReverb {
    int32_t sample_rate_hz;
    uint32_t length_dm;
    uint32_t width_dm;
    uint32_t height_dm;
    uint32_t comb_delay[ROOM_REVERB_COMB_COUNT];
    uint32_t comb_write_index;
    uint32_t diffusion_1_index;
    uint32_t diffusion_2_index;
    uint16_t mix_q15;
    int16_t comb_feedback_q15;
    int16_t diffusion_feedback_q15;
    int16_t comb_buffer[ROOM_REVERB_COMB_COUNT][MAX_DELAY_SAMPLES];
    int16_t diffusion_1_buffer[ROOM_REVERB_DIFFUSION_1_LENGTH];
    int16_t diffusion_2_buffer[ROOM_REVERB_DIFFUSION_2_LENGTH];
};

enum class TunedReverbType : uint8_t {
    Plate,
    Chamber,
    Hall,
    Spring
};

// Preset comb tunings and damping share the room reverb's diffusion stages.
struct TunedReverb {
    int32_t sample_rate_hz;
    uint32_t comb_delay[TUNED_REVERB_COMB_COUNT];
    uint32_t comb_write_index;
    uint32_t diffusion_1_index;
    uint32_t diffusion_2_index;
    uint16_t mix_q15;
    uint16_t damping_q15;
    int16_t comb_feedback_q15;
    int16_t diffusion_feedback_q15;
    int16_t damping_state[TUNED_REVERB_COMB_COUNT];
    int16_t comb_buffer[TUNED_REVERB_COMB_COUNT][MAX_DELAY_SAMPLES];
    int16_t diffusion_1_buffer[ROOM_REVERB_DIFFUSION_1_LENGTH];
    int16_t diffusion_2_buffer[ROOM_REVERB_DIFFUSION_2_LENGTH];
};

// Two moving delay taps crossfade to hide the discontinuity at each wrap.
struct PitchShifter {
    uint32_t write_index;
    uint32_t phase_q32;
    uint32_t phase_step_q32;
    uint32_t minimum_delay_samples;
    uint32_t delay_range_samples;
    uint32_t pitch_ratio_q16;
    uint16_t mix_q15;
    int16_t buffer[MAX_DELAY_SAMPLES];
};

// Streaming synchronized overlap-add (SOLA) state. History and output
// buffers are circular; sample counters track their absolute positions.
struct TimeStretch {
    uint64_t input_samples;
    uint64_t output_samples;
    uint64_t analysis_position_q16;
    uint32_t analysis_step_q16;
    uint16_t search_range_samples;
    uint16_t mix_q15;
    int32_t overlap_add[SOLA_OUTPUT_LENGTH];
    uint32_t overlap_weight[SOLA_OUTPUT_LENGTH];
    int32_t previous_samples[SOLA_HOP_SIZE];
    int16_t input_history[SOLA_INPUT_HISTORY_LENGTH];
};

enum class SpectralEffectType : uint8_t {
    None,
    Mutation,
    Denoising,
    Robotization,
    Whisperization
};

// FFT workspace and overlap-add state for one channel. The window is cached
// until window_size changes; noise_profile is learned from quiet frames.
struct SpectralEffect {
    SpectralEffectType type;
    uint32_t sample_count;
    uint16_t samples_since_frame;
    uint16_t frame_hop;
    uint16_t window_size;
    uint16_t cached_window_size;
    uint16_t mix_q15;
    uint16_t mutation_blend_q15;
    uint16_t noise_reduction_q8;
    uint16_t noise_threshold;
    uint16_t whisper_phase_q15;
    uint32_t mutation_delay_samples;
    uint32_t random_state;
    bool noise_profile_ready;
    uint32_t noise_profile[VOICE_FFT_BINS];
    uint16_t window[VOICE_FFT_SIZE];
    int16_t input_history[VOICE_INPUT_HISTORY_LENGTH];
    int32_t real[VOICE_FFT_SIZE];
    int32_t imaginary[VOICE_FFT_SIZE];
    int32_t auxiliary_real[VOICE_FFT_SIZE];
    int32_t auxiliary_imaginary[VOICE_FFT_SIZE];
#if AUDIO_SPECTRAL_FLOAT
    float fft_real[VOICE_FFT_SIZE];
    float fft_imaginary[VOICE_FFT_SIZE];
#endif
    int32_t overlap_add[VOICE_OUTPUT_LENGTH];
    uint32_t overlap_weight[VOICE_OUTPUT_LENGTH];
};

// One cycle of sine, also used to derive cosine and FFT twiddle factors.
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

// Interpolate the 256-entry table at 2048 positions per cycle.
inline int16_t sine_q15_2048(uint32_t index) {
    const uint32_t table_index = (index >> 3u) & 255u;
    const int32_t first = SINE_TABLE_Q15[table_index];
    const int32_t second = SINE_TABLE_Q15[(table_index + 1u) & 255u];
    return static_cast<int16_t>(
        first + (second - first) * static_cast<int32_t>(index & 7u) / 8
    );
}

// Convert a frequency to phase advance per sample, limited to Nyquist.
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

// Undo the accumulated Q15 window weights, returning silence if uncovered.
inline int16_t normalize_overlap_sample(int32_t sum, uint32_t weight) {
    if (weight == 0u) {
        return 0;
    }
    const int64_t normalized =
        static_cast<int64_t>(sum) * Q15_ONE / static_cast<int64_t>(weight);
    if (normalized > 32767) {
        return 32767;
    }
    if (normalized < -32768) {
        return -32768;
    }
    return static_cast<int16_t>(normalized);
}

inline int16_t spectral_normalize_overlap_sample(int32_t sum, uint32_t weight) {
#if AUDIO_SPECTRAL_FLOAT
    if (weight == 0u || sum == 0) {
        return 0;
    }
    const uint32_t magnitude = sum < 0
        ? 0u - static_cast<uint32_t>(sum)
        : static_cast<uint32_t>(sum);
    if (magnitude >= weight) {
        return sum < 0 ? -32768 : 32767;
    }

    // Correct the float estimate with integer arithmetic to preserve truncation.
    const uint64_t numerator = static_cast<uint64_t>(magnitude) * Q15_ONE;
    uint32_t normalized = static_cast<uint32_t>(
        static_cast<float>(magnitude) * static_cast<float>(Q15_ONE) /
        static_cast<float>(weight)
    );
    uint64_t product = static_cast<uint64_t>(normalized) * weight;
    while (product > numerator) {
        --normalized;
        product -= weight;
    }
    while (numerator - product >= weight) {
        ++normalized;
        product += weight;
    }
    const int32_t result = static_cast<int32_t>(normalized);
    return static_cast<int16_t>(sum < 0 ? -result : result);
#else
    return normalize_overlap_sample(sum, weight);
#endif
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

// Limit durations to the delay buffer and retain fractional sample precision.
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

// Linearly interpolate the two samples surrounding a fractional delay.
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
);

// Pitch controls clamp shifts to +/-12 semitones and the delay sweep to
// 64..1536 samples. A zero-semitone shift bypasses the delay.
inline void pitch_shifter_init(PitchShifter &state, uint16_t mix_q15) {
    state.write_index = 0;
    state.phase_q32 = 0;
    state.phase_step_q32 = 0;
    state.minimum_delay_samples = 32;
    state.delay_range_samples = 512;
    state.pitch_ratio_q16 = 65536;
    state.mix_q15 = clamp_mix_q15(mix_q15);
    for (uint32_t sample = 0; sample < MAX_DELAY_SAMPLES; ++sample) {
        state.buffer[sample] = 0;
    }
}

inline void pitch_shifter_set_controls(
    PitchShifter &state,
    int32_t semitones,
    uint32_t delay_range_samples,
    uint16_t mix_q15
) {
    static constexpr uint32_t pitch_ratio_q16[25] = {
        32768, 34716, 36781, 38968, 41285, 43740, 46341, 49097, 52016,
        55109, 58386, 61858, 65536, 69433, 73562, 77936, 82570, 87480,
        92682, 98193, 104032, 110218, 116772, 123715, 131072
    };
    if (semitones < -12) {
        semitones = -12;
    } else if (semitones > 12) {
        semitones = 12;
    }
    if (delay_range_samples < 64u) {
        delay_range_samples = 64u;
    } else if (delay_range_samples > 1536u) {
        delay_range_samples = 1536u;
    }
    state.pitch_ratio_q16 =
        pitch_ratio_q16[static_cast<uint32_t>(semitones + 12)];
    state.delay_range_samples = delay_range_samples;
    state.phase_step_q32 = state.pitch_ratio_q16 == 65536u
        ? 0u
        : static_cast<uint32_t>(
            static_cast<uint64_t>(
                state.pitch_ratio_q16 > 65536u
                    ? state.pitch_ratio_q16 - 65536u
                    : 65536u - state.pitch_ratio_q16
            ) * 65536u / delay_range_samples
        );
    if (state.pitch_ratio_q16 != 65536u &&
        state.phase_step_q32 == 0u) {
        state.phase_step_q32 = 1u;
    }
    state.mix_q15 = clamp_mix_q15(mix_q15);
}

inline int16_t pitch_shifter_read(
    const PitchShifter &state,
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

inline int16_t pitch_shifter_process(
    PitchShifter &state,
    int16_t input
) {
    if (state.pitch_ratio_q16 == 65536u) {
        state.buffer[state.write_index] = input;
        state.write_index =
            (state.write_index + 1u) & (MAX_DELAY_SAMPLES - 1u);
        return input;
    }
    // The taps are half a cycle apart; fade each tap out before it wraps.
    const uint32_t phase_a = state.phase_q32 >> 16u;
    const uint32_t phase_b = (phase_a + 32768u) & 65535u;
    const bool pitch_up = state.pitch_ratio_q16 > 65536u;
    const uint32_t fraction_a = pitch_up
        ? 65535u - phase_a
        : phase_a;
    const uint32_t fraction_b = pitch_up
        ? 65535u - phase_b
        : phase_b;
    const uint32_t delay_a_q8 =
        state.minimum_delay_samples * Q8_ONE +
        static_cast<uint32_t>(
            static_cast<uint64_t>(state.delay_range_samples) *
            fraction_a * Q8_ONE / 65535u
        );
    const uint32_t delay_b_q8 =
        state.minimum_delay_samples * Q8_ONE +
        static_cast<uint32_t>(
            static_cast<uint64_t>(state.delay_range_samples) *
            fraction_b * Q8_ONE / 65535u
        );
    const uint32_t fade_a = phase_a < 32768u
        ? phase_a
        : 65535u - phase_a;
    const uint32_t fade_b = Q15_ONE - fade_a;
    const int16_t delayed_a = pitch_shifter_read(state, delay_a_q8);
    const int16_t delayed_b = pitch_shifter_read(state, delay_b_q8);
    const int16_t shifted = static_cast<int16_t>(clamp_sample(
        static_cast<int32_t>(
            (static_cast<int64_t>(delayed_a) * fade_a +
             static_cast<int64_t>(delayed_b) * fade_b) / Q15_ONE
        )
    ));
    state.buffer[state.write_index] = input;
    state.write_index =
        (state.write_index + 1u) & (MAX_DELAY_SAMPLES - 1u);
    state.phase_q32 += state.phase_step_q32;
    return mix_samples(input, shifted, state.mix_q15);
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

// Tremolo modulates amplitude; depth controls the maximum gain reduction.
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

// Vibrato reads only the swept delay; chorus also mixes in the dry sample.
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

// Flanging adds bounded feedback to the modulated delay used by chorus.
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

// Sweep four stable all-pass stages and mix them with the original signal.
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
    const int16_t maximum_coefficient = 15728;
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

// Multiply the input by a sine carrier, with mix controlling the dry signal.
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

// Common envelope and gain state for the compressor, limiter, expander,
// and gate. Linked stereo processing detects the louder channel and applies
// the same gain to both to preserve their relative levels.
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

// Lookup tables approximate log2 for level detection and linear gain for
// attenuation in whole dB; fractional dB gain is interpolated below.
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

// Approximate the requested time in samples with a power-of-two smoothing
// divisor, avoiding per-sample division by an arbitrary time constant.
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

// Convert the smoothed absolute PCM envelope to dBFS using log2(x) * 6.02.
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

inline int32_t update_linked_dynamics_envelope(
    DynamicsProcessor &state,
    int16_t left,
    int16_t right
) {
    const int32_t left_magnitude =
        left < 0 ? -static_cast<int32_t>(left) : left;
    const int32_t right_magnitude =
        right < 0 ? -static_cast<int32_t>(right) : right;
    return update_dynamics_envelope(
        state,
        left_magnitude >= right_magnitude ? left : right
    );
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

// Above threshold, reduce the excess level according to the bounded ratio
// (1:1 through 16:1). Attack and release control envelope smoothing.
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

inline void compressor_process_linked(
    DynamicsProcessor &state,
    int16_t &left,
    int16_t &right
) {
    const int32_t level_dbfs_q8 =
        update_linked_dynamics_envelope(state, left, right);
    int32_t attenuation_db_q8 = 0;
    if (level_dbfs_q8 > state.threshold_dbfs_q8) {
        attenuation_db_q8 =
            (level_dbfs_q8 - state.threshold_dbfs_q8) *
            state.compression_slope_q15 / Q15_ONE;
    }
    left = apply_dynamics_gain(left, attenuation_db_q8);
    right = apply_dynamics_gain(right, attenuation_db_q8);
}

// Limit the detected level and enforce a hard output ceiling at threshold.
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

inline void limiter_process_linked(
    DynamicsProcessor &state,
    int16_t &left,
    int16_t &right
) {
    const int32_t level_dbfs_q8 =
        update_linked_dynamics_envelope(state, left, right);
    int32_t attenuation_db_q8 = 0;
    if (level_dbfs_q8 > state.threshold_dbfs_q8) {
        attenuation_db_q8 =
            level_dbfs_q8 - state.threshold_dbfs_q8;
    }
    const int32_t ceiling = multiply_q15(
        32767,
        gain_from_attenuation_db_q8(-state.threshold_dbfs_q8)
    );
    int32_t left_output = apply_dynamics_gain(left, attenuation_db_q8);
    int32_t right_output = apply_dynamics_gain(right, attenuation_db_q8);
    const int32_t left_magnitude =
        left_output < 0 ? -left_output : left_output;
    const int32_t right_magnitude =
        right_output < 0 ? -right_output : right_output;
    const int32_t output_peak =
        left_magnitude > right_magnitude
            ? left_magnitude
            : right_magnitude;
    if (output_peak > ceiling) {
        const int32_t peak_gain_q15 = static_cast<int32_t>(
            static_cast<int64_t>(ceiling) * Q15_ONE / output_peak
        ) - 1;
        left_output = multiply_q15(left_output, peak_gain_q15);
        right_output = multiply_q15(right_output, peak_gain_q15);
    }
    left = static_cast<int16_t>(left_output);
    right = static_cast<int16_t>(right_output);
}

// Below threshold, attenuate the deficit according to the bounded ratio.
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

inline void expander_process_linked(
    DynamicsProcessor &state,
    int16_t &left,
    int16_t &right
) {
    const int32_t level_dbfs_q8 =
        update_linked_dynamics_envelope(state, left, right);
    int32_t attenuation_db_q8 = 0;
    if (level_dbfs_q8 < state.threshold_dbfs_q8) {
        attenuation_db_q8 =
            (state.threshold_dbfs_q8 - level_dbfs_q8) *
            state.expansion_slope_q8 / Q8_ONE;
    }
    left = apply_dynamics_gain(left, attenuation_db_q8);
    right = apply_dynamics_gain(right, attenuation_db_q8);
}

// Separate open and close thresholds provide hysteresis; the closed gate
// approaches the specified attenuation floor rather than necessarily zero.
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

inline void noise_gate_process_linked(
    DynamicsProcessor &state,
    int16_t &left,
    int16_t &right
) {
    const int32_t level_dbfs_q8 =
        update_linked_dynamics_envelope(state, left, right);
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
    left = static_cast<int16_t>(multiply_q15(left, state.gain_q15));
    right = static_cast<int16_t>(multiply_q15(right, state.gain_q15));
}

// Approximate a sound wave's round trip across a dimension using 343 m/s,
// then clamp the result to the available circular delay buffer.
inline uint32_t room_reverb_delay_samples(
    uint32_t dimension_dm,
    int32_t sample_rate_hz
) {
    if (sample_rate_hz <= 0) {
        return 1;
    }
    const uint64_t round_trip_samples =
        (2u * static_cast<uint64_t>(dimension_dm) *
         static_cast<uint32_t>(sample_rate_hz) + 1715u) / 3430u;
    if (round_trip_samples >= MAX_DELAY_SAMPLES) {
        return MAX_DELAY_SAMPLES - 1u;
    }
    return round_trip_samples == 0
        ? 1u
        : static_cast<uint32_t>(round_trip_samples);
}

inline uint32_t room_reverb_max_dimension_dm(int32_t sample_rate_hz) {
    if (sample_rate_hz <= 0) {
        return 10;
    }
    const uint64_t maximum_delay_samples = MAX_DELAY_SAMPLES - 1u;
    const uint64_t dimension_numerator =
        maximum_delay_samples * 3430u - 1715u;
    const uint64_t denominator =
        2u * static_cast<uint32_t>(sample_rate_hz);
    uint64_t maximum_dimension_dm =
        (dimension_numerator + denominator - 1u) / denominator;
    if (maximum_dimension_dm < 10u) {
        maximum_dimension_dm = 10u;
    } else if (maximum_dimension_dm > ROOM_REVERB_MAX_DIMENSION_DM) {
        maximum_dimension_dm = ROOM_REVERB_MAX_DIMENSION_DM;
    }
    return static_cast<uint32_t>(maximum_dimension_dm);
}

inline uint32_t room_reverb_diagonal_dm(
    uint32_t length_dm,
    uint32_t width_dm,
    uint32_t height_dm
) {
    const uint64_t diagonal_squared =
        static_cast<uint64_t>(length_dm) * length_dm +
        static_cast<uint64_t>(width_dm) * width_dm +
        static_cast<uint64_t>(height_dm) * height_dm;
    uint32_t lower = 0;
    uint32_t upper = ROOM_REVERB_MAX_DIMENSION_DM * 2u;
    while (lower + 1u < upper) {
        const uint32_t middle = lower + (upper - lower) / 2u;
        if (static_cast<uint64_t>(middle) * middle <= diagonal_squared) {
            lower = middle;
        } else {
            upper = middle;
        }
    }
    return lower;
}

inline uint32_t bounded_room_dimension_dm(uint32_t dimension_dm) {
    if (dimension_dm == 0) {
        return 1;
    }
    return dimension_dm > ROOM_REVERB_MAX_DIMENSION_DM
        ? ROOM_REVERB_MAX_DIMENSION_DM
        : dimension_dm;
}

// Retune the comb delays for the three room axes and the room diagonal.
// Existing delay-line contents are retained when dimensions change.
inline void room_reverb_set_dimensions(
    RoomReverb &state,
    uint32_t length_dm,
    uint32_t width_dm,
    uint32_t height_dm
) {
    state.length_dm = bounded_room_dimension_dm(length_dm);
    state.width_dm = bounded_room_dimension_dm(width_dm);
    state.height_dm = bounded_room_dimension_dm(height_dm);
    state.comb_delay[0] =
        room_reverb_delay_samples(state.length_dm, state.sample_rate_hz);
    state.comb_delay[1] =
        room_reverb_delay_samples(state.width_dm, state.sample_rate_hz);
    state.comb_delay[2] =
        room_reverb_delay_samples(state.height_dm, state.sample_rate_hz);
    const uint32_t diagonal_dm = room_reverb_diagonal_dm(
        state.length_dm, state.width_dm, state.height_dm
    );
    state.comb_delay[3] =
        room_reverb_delay_samples(diagonal_dm, state.sample_rate_hz);
}

inline void room_reverb_init(
    RoomReverb &state,
    int32_t sample_rate_hz,
    uint32_t length_dm,
    uint32_t width_dm,
    uint32_t height_dm,
    uint16_t mix_q15
) {
    state.sample_rate_hz = sample_rate_hz;
    state.comb_write_index = 0;
    state.diffusion_1_index = 0;
    state.diffusion_2_index = 0;
    state.mix_q15 = clamp_mix_q15(mix_q15);
    state.comb_feedback_q15 = 23593;
    state.diffusion_feedback_q15 = 22938;
    for (uint32_t line = 0; line < ROOM_REVERB_COMB_COUNT; ++line) {
        for (uint32_t sample = 0; sample < MAX_DELAY_SAMPLES; ++sample) {
            state.comb_buffer[line][sample] = 0;
        }
    }
    for (uint32_t sample = 0;
         sample < ROOM_REVERB_DIFFUSION_1_LENGTH;
         ++sample) {
        state.diffusion_1_buffer[sample] = 0;
    }
    for (uint32_t sample = 0;
         sample < ROOM_REVERB_DIFFUSION_2_LENGTH;
         ++sample) {
        state.diffusion_2_buffer[sample] = 0;
    }
    room_reverb_set_dimensions(
        state, length_dm, width_dm, height_dm
    );
}

// One feedback all-pass stage spreads the comb echoes in time.
inline int16_t room_reverb_allpass_process(
    int16_t input,
    int16_t *buffer,
    uint32_t &write_index,
    uint32_t delay_length,
    int16_t feedback_q15
) {
    const int16_t delayed = buffer[write_index];
    const int16_t output = static_cast<int16_t>(clamp_sample(
        delayed - multiply_q15(input, feedback_q15)
    ));
    buffer[write_index] = static_cast<int16_t>(clamp_sample(
        input + multiply_q15(output, feedback_q15)
    ));
    if (++write_index == delay_length) {
        write_index = 0;
    }
    return output;
}

inline int16_t room_reverb_process(RoomReverb &state, int16_t input) {
    int32_t comb_sum = 0;
    for (uint32_t line = 0; line < ROOM_REVERB_COMB_COUNT; ++line) {
        const uint32_t read_index =
            (state.comb_write_index + MAX_DELAY_SAMPLES -
             state.comb_delay[line]) & (MAX_DELAY_SAMPLES - 1u);
        const int16_t delayed = state.comb_buffer[line][read_index];
        state.comb_buffer[line][state.comb_write_index] =
            static_cast<int16_t>(clamp_sample(
                input + multiply_q15(delayed, state.comb_feedback_q15)
            ));
        comb_sum += delayed;
    }
    state.comb_write_index =
        (state.comb_write_index + 1u) & (MAX_DELAY_SAMPLES - 1u);

    int16_t wet = static_cast<int16_t>(
        comb_sum / static_cast<int32_t>(ROOM_REVERB_COMB_COUNT)
    );
    wet = room_reverb_allpass_process(
        wet,
        state.diffusion_1_buffer,
        state.diffusion_1_index,
        ROOM_REVERB_DIFFUSION_1_LENGTH,
        state.diffusion_feedback_q15
    );
    wet = room_reverb_allpass_process(
        wet,
        state.diffusion_2_buffer,
        state.diffusion_2_index,
        ROOM_REVERB_DIFFUSION_2_LENGTH,
        state.diffusion_feedback_q15
    );
    return mix_samples(input, wet, state.mix_q15);
}

// Preset delay lengths are specified at 48 kHz and scaled to the sample rate.
inline uint32_t tuned_reverb_scale_delay(
    uint32_t delay_at_48khz,
    int32_t sample_rate_hz
) {
    if (sample_rate_hz <= 0) {
        return 1;
    }
    uint64_t delay_samples =
        (static_cast<uint64_t>(delay_at_48khz) *
         static_cast<uint32_t>(sample_rate_hz) + 24000u) / 48000u;
    if (delay_samples == 0) {
        delay_samples = 1;
    } else if (delay_samples >= MAX_DELAY_SAMPLES) {
        delay_samples = MAX_DELAY_SAMPLES - 1u;
    }
    return static_cast<uint32_t>(delay_samples);
}

inline void tuned_reverb_init(
    TunedReverb &state,
    int32_t sample_rate_hz,
    TunedReverbType type,
    uint16_t mix_q15
) {
    static constexpr uint32_t delay_tunings[4][TUNED_REVERB_COMB_COUNT] = {
        {1423, 1543, 1613, 1747},
        {877, 997, 1129, 1277},
        {1789, 1867, 1931, 1999},
        {283, 397, 557, 719}
    };
    const uint32_t *tuning = delay_tunings[0];
    switch (type) {
        case TunedReverbType::Plate:
            tuning = delay_tunings[0];
            state.comb_feedback_q15 = 30600;
            state.diffusion_feedback_q15 = 29491;
            break;
        case TunedReverbType::Chamber:
            tuning = delay_tunings[1];
            state.comb_feedback_q15 = 28500;
            state.diffusion_feedback_q15 = 24576;
            break;
        case TunedReverbType::Hall:
            tuning = delay_tunings[2];
            state.comb_feedback_q15 = 31500;
            state.diffusion_feedback_q15 = 27853;
            break;
        case TunedReverbType::Spring:
            tuning = delay_tunings[3];
            state.comb_feedback_q15 = 30400;
            state.diffusion_feedback_q15 = 31130;
            break;
        default:
            tuning = delay_tunings[0];
            state.comb_feedback_q15 = 30600;
            state.diffusion_feedback_q15 = 29491;
            break;
    }

    state.sample_rate_hz = sample_rate_hz;
    state.comb_write_index = 0;
    state.diffusion_1_index = 0;
    state.diffusion_2_index = 0;
    state.mix_q15 = clamp_mix_q15(mix_q15);
    state.damping_q15 = 16384;
    for (uint32_t line = 0; line < TUNED_REVERB_COMB_COUNT; ++line) {
        state.comb_delay[line] = tuned_reverb_scale_delay(
            tuning[line], sample_rate_hz
        );
        state.damping_state[line] = 0;
        for (uint32_t sample = 0; sample < MAX_DELAY_SAMPLES; ++sample) {
            state.comb_buffer[line][sample] = 0;
        }
    }
    for (uint32_t sample = 0;
         sample < ROOM_REVERB_DIFFUSION_1_LENGTH;
         ++sample) {
        state.diffusion_1_buffer[sample] = 0;
    }
    for (uint32_t sample = 0;
         sample < ROOM_REVERB_DIFFUSION_2_LENGTH;
         ++sample) {
        state.diffusion_2_buffer[sample] = 0;
    }
}

// Low-pass each comb's feedback path to damp higher frequencies.
inline int16_t tuned_reverb_process(TunedReverb &state, int16_t input) {
    int32_t comb_sum = 0;
    for (uint32_t line = 0; line < TUNED_REVERB_COMB_COUNT; ++line) {
        const uint32_t read_index =
            (state.comb_write_index + MAX_DELAY_SAMPLES -
             state.comb_delay[line]) & (MAX_DELAY_SAMPLES - 1u);
        const int16_t delayed = state.comb_buffer[line][read_index];
        const int32_t damping_difference =
            static_cast<int32_t>(delayed) - state.damping_state[line];
        state.damping_state[line] = static_cast<int16_t>(clamp_sample(
            state.damping_state[line] +
            multiply_q15(damping_difference, state.damping_q15)
        ));
        const int16_t damped = state.damping_state[line];
        state.comb_buffer[line][state.comb_write_index] =
            static_cast<int16_t>(clamp_sample(
                input + multiply_q15(damped, state.comb_feedback_q15)
            ));
        comb_sum += damped;
    }
    state.comb_write_index =
        (state.comb_write_index + 1u) & (MAX_DELAY_SAMPLES - 1u);

    int16_t wet = static_cast<int16_t>(
        comb_sum / static_cast<int32_t>(TUNED_REVERB_COMB_COUNT)
    );
    wet = room_reverb_allpass_process(
        wet,
        state.diffusion_1_buffer,
        state.diffusion_1_index,
        ROOM_REVERB_DIFFUSION_1_LENGTH,
        state.diffusion_feedback_q15
    );
    wet = room_reverb_allpass_process(
        wet,
        state.diffusion_2_buffer,
        state.diffusion_2_index,
        ROOM_REVERB_DIFFUSION_2_LENGTH,
        state.diffusion_feedback_q15
    );
    return mix_samples(input, wet, state.mix_q15);
}

inline int32_t multiply_q15_wide(int32_t value, int32_t coefficient) {
    const int64_t product =
        static_cast<int64_t>(value) * coefficient;
    return static_cast<int32_t>(
        product >= 0
            ? (product + 16384) / Q15_ONE
            : (product - 16384) / Q15_ONE
    );
}

// Integer square root saturated at 65535, used for spectral magnitudes.
inline uint32_t integer_sqrt(uint64_t value) {
    if (value >= (UINT64_C(1) << 32u)) {
        return 65535u;
    }
    uint32_t remainder = static_cast<uint32_t>(value);
    uint32_t result = 0;
    uint32_t bit = 1u << 30u;
    while (bit > remainder) {
        bit >>= 2u;
    }
    while (bit != 0u) {
        if (remainder >= result + bit) {
            remainder -= result + bit;
            result = (result >> 1u) + bit;
        } else {
            result >>= 1u;
        }
        bit >>= 2u;
    }
    return result;
}

inline uint32_t complex_magnitude(int32_t real, int32_t imaginary) {
    const int64_t real_wide = real;
    const int64_t imaginary_wide = imaginary;
    return integer_sqrt(
        static_cast<uint64_t>(
            real_wide * real_wide + imaginary_wide * imaginary_wide
        )
    );
}

inline uint32_t spectral_magnitude(int32_t real, int32_t imaginary) {
#if AUDIO_SPECTRAL_FLOAT
    const float r = static_cast<float>(real);
    const float i = static_cast<float>(imaginary);
    const float magnitude = sqrtf(r * r + i * i);
    return magnitude >= 65535.0f ? 65535u : static_cast<uint32_t>(magnitude);
#else
    return complex_magnitude(real, imaginary);
#endif
}

// In-place radix-2 FFT: bit-reverse inputs, then run butterfly stages.
// The forward transform divides by two at every stage (1/256 overall);
// the inverse is unscaled.
inline void fixed_fft_256_reorder(
    int32_t *real,
    int32_t *imaginary,
    bool real_input
) {
    uint32_t reversed = 0;
    for (uint32_t index = 1; index < VOICE_FFT_SIZE; ++index) {
        uint32_t bit = VOICE_FFT_SIZE >> 1u;
        while ((reversed & bit) != 0u) {
            reversed ^= bit;
            bit >>= 1u;
        }
        reversed ^= bit;
        if (index < reversed) {
            const int32_t real_value = real[index];
            real[index] = real[reversed];
            real[reversed] = real_value;
            if (!real_input) {
                const int32_t imaginary_value = imaginary[index];
                imaginary[index] = imaginary[reversed];
                imaginary[reversed] = imaginary_value;
            }
        }
    }
}

inline void fixed_fft_256_stages(
    int32_t *real,
    int32_t *imaginary,
    bool inverse,
    uint32_t first_width
) {
    for (uint32_t width = first_width; width <= VOICE_FFT_SIZE; width <<= 1u) {
        const uint32_t half_width = width >> 1u;
        const uint32_t twiddle_step = VOICE_FFT_SIZE / width;
        for (uint32_t offset = 0; offset < half_width; ++offset) {
            const uint32_t twiddle_index = offset * twiddle_step;
            const int32_t twiddle_real = SINE_TABLE_Q15[
                (twiddle_index + 64u) & 255u
            ];
            const int32_t table_imaginary =
                SINE_TABLE_Q15[twiddle_index & 255u];
            const int32_t twiddle_imaginary = inverse
                ? table_imaginary
                : -table_imaginary;
            for (uint32_t block = 0; block < VOICE_FFT_SIZE; block += width) {
                const uint32_t even = block + offset;
                const uint32_t odd = even + half_width;
                int32_t rotated_real;
                int32_t rotated_imaginary;
                if (twiddle_index == 0u) {
                    rotated_real = multiply_q15_wide(real[odd], twiddle_real);
                    rotated_imaginary =
                        multiply_q15_wide(imaginary[odd], twiddle_real);
                } else if (twiddle_index == VOICE_FFT_SIZE / 4u) {
                    rotated_real =
                        -multiply_q15_wide(imaginary[odd], twiddle_imaginary);
                    rotated_imaginary =
                        multiply_q15_wide(real[odd], twiddle_imaginary);
                } else {
                    rotated_real =
                        multiply_q15_wide(real[odd], twiddle_real) -
                        multiply_q15_wide(imaginary[odd], twiddle_imaginary);
                    rotated_imaginary =
                        multiply_q15_wide(real[odd], twiddle_imaginary) +
                        multiply_q15_wide(imaginary[odd], twiddle_real);
                }
                const int32_t even_real = real[even];
                const int32_t even_imaginary = imaginary[even];
                if (inverse) {
                    real[even] = even_real + rotated_real;
                    imaginary[even] = even_imaginary + rotated_imaginary;
                    real[odd] = even_real - rotated_real;
                    imaginary[odd] =
                        even_imaginary - rotated_imaginary;
                } else {
                    real[even] = (even_real + rotated_real) / 2;
                    imaginary[even] =
                        (even_imaginary + rotated_imaginary) / 2;
                    real[odd] = (even_real - rotated_real) / 2;
                    imaginary[odd] =
                        (even_imaginary - rotated_imaginary) / 2;
                }
            }
        }
    }
}

inline void fixed_fft_256(
    int32_t *real,
    int32_t *imaginary,
    bool inverse
) {
    fixed_fft_256_reorder(real, imaginary, false);
    fixed_fft_256_stages(real, imaginary, inverse, 2u);
}

// Specialize the first two stages for real input. The caller must provide
// an initially zero imaginary array; later stages populate its nonzero bins.
inline void fixed_fft_256_real_input(
    int32_t *real,
    int32_t *imaginary,
    bool inverse
) {
    fixed_fft_256_reorder(real, imaginary, true);
    for (uint32_t block = 0; block < VOICE_FFT_SIZE; block += 2u) {
        const int32_t even = real[block];
        const int32_t rotated = multiply_q15_wide(real[block + 1u], 32767);
        real[block] = inverse ? even + rotated : (even + rotated) / 2;
        real[block + 1u] = inverse ? even - rotated : (even - rotated) / 2;
    }
    for (uint32_t block = 0; block < VOICE_FFT_SIZE; block += 4u) {
        const int32_t even = real[block];
        const int32_t rotated = multiply_q15_wide(real[block + 2u], 32767);
        real[block] = inverse ? even + rotated : (even + rotated) / 2;
        real[block + 2u] = inverse ? even - rotated : (even - rotated) / 2;

        const int32_t other_even = real[block + 1u];
        const int32_t rotated_imaginary = multiply_q15_wide(
            real[block + 3u], inverse ? 32767 : -32767
        );
        real[block + 1u] = inverse ? other_even : other_even / 2;
        real[block + 3u] = real[block + 1u];
        imaginary[block + 1u] =
            inverse ? rotated_imaginary : rotated_imaginary / 2;
        imaginary[block + 3u] =
            inverse ? -rotated_imaginary : -rotated_imaginary / 2;
    }
    fixed_fft_256_stages(real, imaginary, inverse, 8u);
}

#if AUDIO_SPECTRAL_FLOAT
inline int32_t fft_float_to_int(float value) {
    if (value >= 2147483648.0f) {
        return INT32_MAX;
    }
    if (value <= -2147483648.0f) {
        return INT32_MIN;
    }
    return static_cast<int32_t>(value >= 0.0f ? value + 0.5f : value - 0.5f);
}

inline void floating_fft_256(
    int32_t *real,
    int32_t *imaginary,
    float *work_real,
    float *work_imaginary,
    bool inverse
) {
    for (uint32_t i = 0; i < VOICE_FFT_SIZE; ++i) {
        work_real[i] = static_cast<float>(real[i]);
        work_imaginary[i] = static_cast<float>(imaginary[i]);
    }
    uint32_t reversed = 0;
    for (uint32_t index = 1; index < VOICE_FFT_SIZE; ++index) {
        uint32_t bit = VOICE_FFT_SIZE >> 1u;
        while ((reversed & bit) != 0u) {
            reversed ^= bit;
            bit >>= 1u;
        }
        reversed ^= bit;
        if (index < reversed) {
            const float r = work_real[index];
            const float i = work_imaginary[index];
            work_real[index] = work_real[reversed];
            work_imaginary[index] = work_imaginary[reversed];
            work_real[reversed] = r;
            work_imaginary[reversed] = i;
        }
    }
    const float scale = inverse ? 1.0f : 0.5f;
    for (uint32_t width = 2; width <= VOICE_FFT_SIZE; width <<= 1u) {
        const uint32_t half_width = width >> 1u;
        const uint32_t twiddle_step = VOICE_FFT_SIZE / width;
        for (uint32_t offset = 0; offset < half_width; ++offset) {
            const uint32_t twiddle_index = offset * twiddle_step;
            const float wr = SINE_TABLE_Q15[(twiddle_index + 64u) & 255u] /
                             32768.0f;
            const float wi = SINE_TABLE_Q15[twiddle_index & 255u] *
                             (inverse ? 1.0f / 32768.0f : -1.0f / 32768.0f);
            for (uint32_t block = 0; block < VOICE_FFT_SIZE; block += width) {
                const uint32_t even = block + offset;
                const uint32_t odd = even + half_width;
                const float rotated_real = work_real[odd] * wr - work_imaginary[odd] * wi;
                const float rotated_imaginary = work_real[odd] * wi + work_imaginary[odd] * wr;
                const float even_real = work_real[even];
                const float even_imaginary = work_imaginary[even];
                work_real[even] = (even_real + rotated_real) * scale;
                work_imaginary[even] = (even_imaginary + rotated_imaginary) * scale;
                work_real[odd] = (even_real - rotated_real) * scale;
                work_imaginary[odd] = (even_imaginary - rotated_imaginary) * scale;
            }
        }
    }
    for (uint32_t i = 0; i < VOICE_FFT_SIZE; ++i) {
        real[i] = fft_float_to_int(work_real[i]);
        imaginary[i] = fft_float_to_int(work_imaginary[i]);
    }
}

// Transform 128 complex values packed from the even and odd real samples.
template <bool inverse>
inline void floating_fft_128(float *real, float *imaginary) {
    constexpr uint32_t size = VOICE_FFT_SIZE / 2u;
    uint32_t reversed = 0;
    for (uint32_t index = 1; index < size; ++index) {
        uint32_t bit = size >> 1u;
        while ((reversed & bit) != 0u) {
            reversed ^= bit;
            bit >>= 1u;
        }
        reversed ^= bit;
        if (index < reversed) {
            const float r = real[index];
            const float i = imaginary[index];
            real[index] = real[reversed];
            imaginary[index] = imaginary[reversed];
            real[reversed] = r;
            imaginary[reversed] = i;
        }
    }
    for (uint32_t width = 2; width <= size; width <<= 1u) {
        const uint32_t half = width >> 1u;
        const uint32_t step = VOICE_FFT_SIZE / width;
        for (uint32_t offset = 0; offset < half; ++offset) {
            const uint32_t twiddle = offset * step;
            const float wr = SINE_TABLE_Q15[(twiddle + 64u) & 255u] / 32768.0f;
            const float wi = SINE_TABLE_Q15[twiddle] *
                (inverse ? 1.0f / 32768.0f : -1.0f / 32768.0f);
            for (uint32_t block = 0; block < size; block += width) {
                const uint32_t even = block + offset;
                const uint32_t odd = even + half;
                float rotated_real;
                float rotated_imaginary;
                if (twiddle == 0u) {
                    rotated_real = real[odd] * wr;
                    rotated_imaginary = imaginary[odd] * wr;
                } else if (twiddle == VOICE_FFT_SIZE / 4u) {
                    rotated_real = -imaginary[odd] * wi;
                    rotated_imaginary = real[odd] * wi;
                } else {
                    rotated_real = real[odd] * wr - imaginary[odd] * wi;
                    rotated_imaginary = real[odd] * wi + imaginary[odd] * wr;
                }
                const float even_real = real[even];
                const float even_imaginary = imaginary[even];
                real[even] = even_real + rotated_real;
                imaginary[even] = even_imaginary + rotated_imaginary;
                real[odd] = even_real - rotated_real;
                imaginary[odd] = even_imaginary - rotated_imaginary;
            }
        }
    }
    if constexpr (!inverse) {
        for (uint32_t i = 0; i < size; ++i) {
            real[i] *= 1.0f / size;
            imaginary[i] *= 1.0f / size;
        }
    }
}

// Forward input must be real; inverse input must be conjugate symmetric.
// The forward transform is scaled by 1/256 and the inverse is unscaled.
inline void floating_real_fft_256(
    int32_t *real,
    int32_t *imaginary,
    float *work_real,
    float *work_imaginary,
    bool inverse
) {
    constexpr uint32_t half = VOICE_FFT_SIZE / 2u;
    if (!inverse) {
        for (uint32_t i = 0; i < half; ++i) {
            work_real[i] = static_cast<float>(real[2u * i]);
            work_imaginary[i] = static_cast<float>(real[2u * i + 1u]);
        }
        floating_fft_128<false>(work_real, work_imaginary);
        for (uint32_t k = 0; k <= half; ++k) {
            const uint32_t a = k & (half - 1u);
            const uint32_t b = (half - a) & (half - 1u);
            const float sum_real = work_real[a] + work_real[b];
            const float sum_imaginary = work_imaginary[a] - work_imaginary[b];
            const float diff_real = work_real[a] - work_real[b];
            const float diff_imaginary = work_imaginary[a] + work_imaginary[b];
            const float wr = SINE_TABLE_Q15[(k + 64u) & 255u] / 32768.0f;
            const float wi = -SINE_TABLE_Q15[k] / 32768.0f;
            real[k] = fft_float_to_int(
                (sum_real + wr * diff_imaginary + wi * diff_real) * 0.25f
            );
            imaginary[k] = fft_float_to_int(
                (sum_imaginary - wr * diff_real + wi * diff_imaginary) * 0.25f
            );
        }
        imaginary[0] = imaginary[half] = 0;
        for (uint32_t k = 1; k < half; ++k) {
            real[VOICE_FFT_SIZE - k] = real[k];
            imaginary[VOICE_FFT_SIZE - k] = -imaginary[k];
        }
    } else {
        for (uint32_t k = 0; k < half; ++k) {
            const float ar = static_cast<float>(real[k]);
            const float ai = static_cast<float>(imaginary[k]);
            const float br = static_cast<float>(real[half - k]);
            const float bi = -static_cast<float>(imaginary[half - k]);
            const float wr = SINE_TABLE_Q15[(k + 64u) & 255u] / 32768.0f;
            const float wi = SINE_TABLE_Q15[k] / 32768.0f;
            const float dr = ar - br;
            const float di = ai - bi;
            work_real[k] = ar + br - (wr * di + wi * dr);
            work_imaginary[k] = ai + bi + (wr * dr - wi * di);
        }
        floating_fft_128<true>(work_real, work_imaginary);
        for (uint32_t i = 0; i < half; ++i) {
            real[2u * i] = fft_float_to_int(work_real[i]);
            real[2u * i + 1u] = fft_float_to_int(work_imaginary[i]);
            imaginary[2u * i] = imaginary[2u * i + 1u] = 0;
        }
    }
}
#endif

// Select the floating-point real FFT or the fixed-point implementation at
// build time; robotization uses the real-input fixed-point path.
inline void spectral_fft(
    SpectralEffect &state,
    int32_t *real,
    int32_t *imaginary,
    bool inverse
) {
#if AUDIO_SPECTRAL_FLOAT
    floating_real_fft_256(real, imaginary, state.fft_real, state.fft_imaginary, inverse);
#else
    if (state.type == SpectralEffectType::Robotization) {
        fixed_fft_256_real_input(real, imaginary, inverse);
    } else {
        fixed_fft_256(real, imaginary, inverse);
    }
#endif
}

// Reset streaming counters, learned noise and output accumulation when
// changing effects. mix_q15 is reset to zero and must be set by the caller.
inline void spectral_effect_reset(
    SpectralEffect &state,
    SpectralEffectType type
) {
    state.type = type;
    state.sample_count = 0;
    state.samples_since_frame = 0;
    state.frame_hop = VOICE_FFT_HOP;
    state.window_size = VOICE_FFT_SIZE;
    state.cached_window_size = 0;
    state.mix_q15 = 0;
    state.mutation_blend_q15 = 0;
    state.noise_reduction_q8 = Q8_ONE;
    state.noise_threshold = 1024;
    state.whisper_phase_q15 = 0;
    state.mutation_delay_samples = VOICE_FFT_SIZE * 2u;
    state.random_state = 0xA341316Cu;
    state.noise_profile_ready = false;
    for (uint32_t bin = 0; bin < VOICE_FFT_BINS; ++bin) {
        state.noise_profile[bin] = 0;
    }
    for (uint32_t sample = 0; sample < VOICE_OUTPUT_LENGTH; ++sample) {
        state.overlap_add[sample] = 0;
        state.overlap_weight[sample] = 0;
    }
}

// SOLA accepts stretch ratios from 1.0 to 1.5 in Q15, with a correlation
// search of at most 32 samples. The dry path is delayed by one frame.
inline void time_stretch_init(TimeStretch &state, uint16_t mix_q15) {
    state.input_samples = 0;
    state.output_samples = 0;
    state.analysis_position_q16 = 0;
    state.analysis_step_q16 = SOLA_HOP_SIZE * 65536u;
    state.search_range_samples = 16;
    state.mix_q15 = clamp_mix_q15(mix_q15);
    for (uint32_t sample = 0; sample < SOLA_OUTPUT_LENGTH; ++sample) {
        state.overlap_add[sample] = 0;
        state.overlap_weight[sample] = 0;
    }
}

inline void time_stretch_set_controls(
    TimeStretch &state,
    uint16_t stretch_ratio_q15,
    uint16_t search_range_samples,
    uint16_t mix_q15
) {
    if (stretch_ratio_q15 < Q15_ONE) {
        stretch_ratio_q15 = Q15_ONE;
    } else if (stretch_ratio_q15 > 49152u) {
        stretch_ratio_q15 = 49152u;
    }
    if (search_range_samples > 32u) {
        search_range_samples = 32u;
    }
    state.analysis_step_q16 = static_cast<uint32_t>(
        (static_cast<uint64_t>(SOLA_HOP_SIZE) * Q15_ONE * 65536u) /
        stretch_ratio_q15
    );
    state.search_range_samples = search_range_samples;
    state.mix_q15 = clamp_mix_q15(mix_q15);
}

inline void time_stretch_generate_frame(TimeStretch &state) {
    const uint64_t latest_start =
        state.input_samples - SOLA_FRAME_SIZE;
    const uint64_t oldest_start =
        state.input_samples > SOLA_INPUT_HISTORY_LENGTH
            ? state.input_samples - SOLA_INPUT_HISTORY_LENGTH
            : 0u;
    uint64_t target_start = state.analysis_position_q16 >> 16u;
    // Clamp to the available history so the streaming output stays bounded.
    if (target_start < oldest_start) {
        target_start = oldest_start;
    } else if (target_start > latest_start) {
        target_start = latest_start;
    }
    uint64_t search_minimum =
        target_start > state.search_range_samples
            ? target_start - state.search_range_samples
            : 0u;
    if (search_minimum < oldest_start) {
        search_minimum = oldest_start;
    }
    uint64_t search_maximum =
        target_start + state.search_range_samples;
    if (search_maximum > latest_start) {
        search_maximum = latest_start;
    }

    // Choose the available input frame that best matches the existing
    // overlap, then blend it into the output with a triangular window.
    const uint64_t output_start = state.output_samples + 1u;
    uint64_t best_start = target_start;
    int64_t best_correlation = INT64_MIN;
    for (uint32_t sample = 0; sample < SOLA_HOP_SIZE; ++sample) {
        const uint32_t output_index = static_cast<uint32_t>(
            (output_start + sample) & (SOLA_OUTPUT_LENGTH - 1u)
        );
        const uint32_t weight = state.overlap_weight[output_index];
        state.previous_samples[sample] = weight == 0u
            ? 0
            : static_cast<int32_t>(
                static_cast<int64_t>(state.overlap_add[output_index]) *
                Q15_ONE / weight
            );
    }
    for (uint64_t candidate = search_minimum;
         candidate <= search_maximum;
         ++candidate) {
        int64_t correlation = 0;
        for (uint32_t sample = 0; sample < SOLA_HOP_SIZE; ++sample) {
            const int16_t input_sample = state.input_history[
                (candidate + sample) &
                (SOLA_INPUT_HISTORY_LENGTH - 1u)
            ];
            correlation +=
                static_cast<int64_t>(input_sample) * state.previous_samples[sample];
        }
        if (correlation > best_correlation) {
            best_correlation = correlation;
            best_start = candidate;
        }
    }

    for (uint32_t sample = 0; sample < SOLA_FRAME_SIZE; ++sample) {
        const uint32_t window_q15 = sample < SOLA_HOP_SIZE
            ? sample * Q15_ONE / SOLA_HOP_SIZE
            : (SOLA_FRAME_SIZE - sample) * Q15_ONE / SOLA_HOP_SIZE;
        const int16_t input_sample = state.input_history[
            (best_start + sample) &
            (SOLA_INPUT_HISTORY_LENGTH - 1u)
        ];
        const uint32_t output_index = static_cast<uint32_t>(
            (output_start + sample) & (SOLA_OUTPUT_LENGTH - 1u)
        );
        state.overlap_add[output_index] +=
            multiply_q15(input_sample, window_q15);
        state.overlap_weight[output_index] += window_q15;
    }
    state.analysis_position_q16 =
        (best_start << 16u) + state.analysis_step_q16;
}

inline int16_t time_stretch_process(TimeStretch &state, int16_t input) {
    const uint64_t input_index = state.input_samples;
    state.input_history[
        input_index & (SOLA_INPUT_HISTORY_LENGTH - 1u)
    ] = input;
    ++state.input_samples;
    if (state.input_samples >= SOLA_FRAME_SIZE &&
        state.output_samples % SOLA_HOP_SIZE == SOLA_HOP_SIZE - 1u) {
        time_stretch_generate_frame(state);
    }

    const uint32_t output_index = static_cast<uint32_t>(
        state.output_samples & (SOLA_OUTPUT_LENGTH - 1u)
    );
    const uint32_t weight = state.overlap_weight[output_index];
    const int16_t wet =
        normalize_overlap_sample(state.overlap_add[output_index], weight);
    state.overlap_add[output_index] = 0;
    state.overlap_weight[output_index] = 0;

    int16_t dry = 0;
    if (state.output_samples >= SOLA_FRAME_SIZE) {
        dry = state.input_history[
            (state.output_samples - SOLA_FRAME_SIZE) &
            (SOLA_INPUT_HISTORY_LENGTH - 1u)
        ];
    }
    ++state.output_samples;
    return mix_samples(dry, wet, state.mix_q15);
}

// Center a periodic Hann window within the fixed-size FFT frame.
inline uint32_t spectral_window_q15(
    const SpectralEffect &state,
    uint32_t sample
) {
    uint32_t window_size = state.window_size;
    if (window_size == 0u || window_size > VOICE_FFT_SIZE) {
        window_size = VOICE_FFT_SIZE;
    }
    const uint32_t window_start = (VOICE_FFT_SIZE - window_size) / 2u;
    if (sample < window_start ||
        sample >= window_start + window_size) {
        return 0;
    }
    const uint32_t phase =
        (sample - window_start) * VOICE_FFT_SIZE / window_size;
    const int32_t cosine = SINE_TABLE_Q15[(phase + 64u) & 255u];
    return static_cast<uint32_t>((Q15_ONE - cosine) / 2);
}

inline void spectral_effect_set_type(
    SpectralEffect &state,
    SpectralEffectType type
) {
    if (state.type != type) {
        spectral_effect_reset(state, type);
    }
}

// Learn the first quiet frame directly, then smooth subsequent estimates.
inline void spectral_effect_update_noise_bin(
    SpectralEffect &state,
    uint32_t bin,
    uint32_t magnitude
) {
    if (!state.noise_profile_ready) {
        state.noise_profile[bin] = magnitude;
    } else {
        const int32_t difference =
            static_cast<int32_t>(magnitude) -
            static_cast<int32_t>(state.noise_profile[bin]);
        state.noise_profile[bin] = static_cast<uint32_t>(
            static_cast<int32_t>(state.noise_profile[bin]) +
            difference / 8
        );
    }
}

inline uint32_t next_random_u32(SpectralEffect &state) {
    uint32_t value = state.random_state;
    value ^= value << 13u;
    value ^= value >> 17u;
    value ^= value << 5u;
    state.random_state = value;
    return value;
}

// Analyze a windowed frame, modify its spectrum, then window and overlap-add
// the inverse transform. Weights accumulate the product of both windows.
inline void spectral_effect_process_frame(
    SpectralEffect &state,
    uint32_t current_sample
) {
    const uint16_t window_size =
        state.window_size == 0u || state.window_size > VOICE_FFT_SIZE
            ? VOICE_FFT_SIZE
            : state.window_size;
    if (state.cached_window_size != window_size) {
        for (uint32_t sample = 0; sample < VOICE_FFT_SIZE; ++sample) {
            state.window[sample] =
                static_cast<uint16_t>(spectral_window_q15(state, sample));
        }
        state.cached_window_size = window_size;
    }
    const uint32_t frame_start =
        current_sample + 1u - VOICE_FFT_SIZE;
    uint32_t absolute_input = 0;
    for (uint32_t sample = 0; sample < VOICE_FFT_SIZE; ++sample) {
        const int16_t input_sample = state.input_history[
            (frame_start + sample) &
            (VOICE_INPUT_HISTORY_LENGTH - 1u)
        ];
        absolute_input += input_sample < 0
            ? static_cast<uint32_t>(-static_cast<int32_t>(input_sample))
            : static_cast<uint32_t>(input_sample);
        const uint32_t window = state.window[sample];
        state.real[sample] = multiply_q15(input_sample, window);
        state.imaginary[sample] = 0;

        if (state.type == SpectralEffectType::Mutation) {
            int16_t delayed_sample = 0;
            if (frame_start + sample >= state.mutation_delay_samples) {
                delayed_sample = state.input_history[
                    (frame_start + sample -
                     state.mutation_delay_samples) &
                    (VOICE_INPUT_HISTORY_LENGTH - 1u)
                ];
            }
            state.auxiliary_real[sample] =
                multiply_q15(delayed_sample, window);
            state.auxiliary_imaginary[sample] = 0;
        }
    }
    spectral_fft(state, state.real, state.imaginary, false);
    if (state.type == SpectralEffectType::Mutation) {
        spectral_fft(
            state,
            state.auxiliary_real,
            state.auxiliary_imaginary,
            false
        );
    }

    // Learn noise only when the frame's mean absolute level is low enough.
    const bool update_noise_profile =
        state.type == SpectralEffectType::Denoising &&
        absolute_input / VOICE_FFT_SIZE <= state.noise_threshold;

    // Robotization removes phase; mutation blends delayed magnitudes;
    // denoising attenuates learned noise; whisperization rotates phases.
    if (state.type == SpectralEffectType::Robotization) {
        for (uint32_t bin = 0; bin < VOICE_FFT_BINS; ++bin) {
            const uint32_t magnitude = spectral_magnitude(
                state.real[bin],
                state.imaginary[bin]
            );
            state.real[bin] = static_cast<int32_t>(magnitude);
            state.imaginary[bin] = 0;
            if (bin != 0u && bin != VOICE_FFT_SIZE / 2u) {
                state.real[VOICE_FFT_SIZE - bin] =
                    static_cast<int32_t>(magnitude);
                state.imaginary[VOICE_FFT_SIZE - bin] = 0;
            }
        }
    } else {
        for (uint32_t bin = 0; bin < VOICE_FFT_BINS; ++bin) {
            if (state.type == SpectralEffectType::Mutation) {
                const int32_t current_magnitude =
                    static_cast<int32_t>(spectral_magnitude(
                        state.real[bin], state.imaginary[bin]
                    ));
                const int32_t delayed_magnitude =
                    static_cast<int32_t>(spectral_magnitude(
                        state.auxiliary_real[bin],
                        state.auxiliary_imaginary[bin]
                    ));
                int32_t target_magnitude = current_magnitude +
                    multiply_q15_wide(
                        delayed_magnitude - current_magnitude,
                        state.mutation_blend_q15
                    );
                if (target_magnitude < 0) {
                    target_magnitude = 0;
                }
                if (current_magnitude == 0) {
                    state.real[bin] = target_magnitude;
                    state.imaginary[bin] = 0;
                } else {
                    state.real[bin] = static_cast<int32_t>(
                        static_cast<int64_t>(state.real[bin]) *
                        target_magnitude / current_magnitude
                    );
                    state.imaginary[bin] = static_cast<int32_t>(
                        static_cast<int64_t>(state.imaginary[bin]) *
                        target_magnitude / current_magnitude
                    );
                }
            } else if (state.type == SpectralEffectType::Denoising &&
                       (state.noise_profile_ready || update_noise_profile)) {
                const uint32_t magnitude = spectral_magnitude(
                    state.real[bin], state.imaginary[bin]
                );
                if (update_noise_profile) {
                    spectral_effect_update_noise_bin(state, bin, magnitude);
                }
                const uint32_t noise_level =
                    state.noise_profile[bin] *
                    state.noise_reduction_q8 / Q8_ONE;
                const uint32_t denominator = magnitude + noise_level;
                const uint32_t gain_q15 = denominator == 0u
                    ? Q15_ONE
                    : static_cast<uint32_t>(
                        static_cast<uint64_t>(magnitude) * Q15_ONE /
                        denominator
                    );
                state.real[bin] =
                    multiply_q15_wide(state.real[bin], gain_q15);
                state.imaginary[bin] =
                    multiply_q15_wide(state.imaginary[bin], gain_q15);
            } else if (state.type == SpectralEffectType::Whisperization) {
                const uint32_t random_index =
                    (next_random_u32(state) >> 24u) *
                    state.whisper_phase_q15 / Q15_ONE;
                const int32_t rotation_real =
                    SINE_TABLE_Q15[(random_index + 64u) & 255u];
                const int32_t rotation_imaginary =
                    SINE_TABLE_Q15[random_index & 255u];
                const int32_t original_real = state.real[bin];
                const int32_t original_imaginary =
                    state.imaginary[bin];
                state.real[bin] =
                    multiply_q15_wide(
                        original_real, rotation_real
                    ) -
                    multiply_q15_wide(
                        original_imaginary, rotation_imaginary
                    );
                state.imaginary[bin] =
                    multiply_q15_wide(
                        original_real, rotation_imaginary
                    ) +
                    multiply_q15_wide(
                        original_imaginary, rotation_real
                    );
            }

            // Restore conjugate symmetry so the inverse remains real-valued.
            if (bin == 0u || bin == VOICE_FFT_SIZE / 2u) {
                state.imaginary[bin] = 0;
            } else {
                state.real[VOICE_FFT_SIZE - bin] = state.real[bin];
                state.imaginary[VOICE_FFT_SIZE - bin] =
                    -state.imaginary[bin];
            }
        }
    }
    if (update_noise_profile) {
        state.noise_profile_ready = true;
    }

    spectral_fft(state, state.real, state.imaginary, true);
    const uint32_t output_start = current_sample + 1u;
    for (uint32_t sample = 0; sample < VOICE_FFT_SIZE; ++sample) {
        const int16_t frame_sample = static_cast<int16_t>(
            clamp_sample(state.real[sample])
        );
        const uint32_t window = state.window[sample];
        const uint32_t output_index =
            (output_start + sample) & (VOICE_OUTPUT_LENGTH - 1u);
        state.overlap_add[output_index] +=
            multiply_q15(frame_sample, window);
        state.overlap_weight[output_index] +=
            multiply_q15(window, window);
    }
}

// Process one sample per call. Active effects delay the dry path by one FFT
// frame to align it with the wet output; None bypasses without that delay.
// The callback overload allows callers to supply their own frame processor.
template <typename FrameProcessor>
inline int16_t spectral_effect_process(
    SpectralEffect &state,
    int16_t input,
    FrameProcessor process_frame
) {
    if (state.type == SpectralEffectType::None) {
        return input;
    }
    const uint32_t current_sample = state.sample_count;
    state.input_history[
        current_sample & (VOICE_INPUT_HISTORY_LENGTH - 1u)
    ] = input;
    ++state.sample_count;
    if (state.frame_hop == 0u) {
        state.frame_hop = VOICE_FFT_HOP;
    }
    ++state.samples_since_frame;
    if (state.sample_count >= VOICE_FFT_SIZE &&
        state.samples_since_frame >= state.frame_hop) {
        process_frame(state, current_sample);
        state.samples_since_frame = 0;
    }

    const uint32_t output_index =
        current_sample & (VOICE_OUTPUT_LENGTH - 1u);
    const uint32_t weight = state.overlap_weight[output_index];
    const int16_t wet =
        spectral_normalize_overlap_sample(state.overlap_add[output_index], weight);
    state.overlap_add[output_index] = 0;
    state.overlap_weight[output_index] = 0;
    const int16_t dry = current_sample >= VOICE_FFT_SIZE
        ? state.input_history[
            (current_sample - VOICE_FFT_SIZE) &
            (VOICE_INPUT_HISTORY_LENGTH - 1u)
        ]
        : 0;
    return mix_samples(dry, wet, state.mix_q15);
}

inline int16_t spectral_effect_process(SpectralEffect &state, int16_t input) {
    return spectral_effect_process(
        state, input,
        [](SpectralEffect &frame_state, uint32_t current_sample) {
            spectral_effect_process_frame(frame_state, current_sample);
        }
    );
}

}  // namespace audio_effects

#endif
