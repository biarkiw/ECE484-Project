#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <math.h>

#define AUDIO_SPECTRAL_FLOAT 0
#include "../audio_effects.h"
#undef AUDIO_EFFECTS_H
#undef AUDIO_SPECTRAL_FLOAT
#define AUDIO_SPECTRAL_FLOAT 1
namespace floating {
#include "../audio_effects.h"
}

static uint32_t random_value(uint32_t &state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static void check_fft_against_dft() {
    constexpr unsigned size = audio_effects::VOICE_FFT_SIZE;
    constexpr double pi = 3.14159265358979323846;
    int32_t real[size], imaginary[size]{}, input[size];
    float work_real[size], work_imaginary[size];
    uint32_t random = 0xabcdef01;
    for (unsigned i = 0; i < size; ++i) {
        input[i] = real[i] = static_cast<int32_t>(random_value(random) % 30001u) - 15000;
    }
    floating::audio_effects::floating_fft_256(
        real, imaginary, work_real, work_imaginary, false
    );
    double max_error = 0;
    for (unsigned k = 0; k < size; ++k) {
        double expected_real = 0, expected_imaginary = 0;
        for (unsigned n = 0; n < size; ++n) {
            const double angle = 2 * pi * k * n / size;
            expected_real += input[n] * std::cos(angle) / size;
            expected_imaginary -= input[n] * std::sin(angle) / size;
        }
        max_error = std::fmax(max_error, std::fabs(real[k] - expected_real));
        max_error = std::fmax(max_error, std::fabs(imaginary[k] - expected_imaginary));
    }
    std::printf("floating FFT vs direct DFT: maximum component error %.3f\n", max_error);
    assert(max_error < 2.0);
    floating::audio_effects::floating_fft_256(
        real, imaginary, work_real, work_imaginary, true
    );
    int32_t round_trip_max = 0;
    for (unsigned i = 0; i < size; ++i) {
        const int32_t error = std::abs(real[i] - input[i]);
        if (error > round_trip_max) round_trip_max = error;
    }
    std::printf("FFT round-trip: maximum sample error %d\n", round_trip_max);
    assert(round_trip_max < 35);
}

static void check_packed_real_fft() {
    constexpr unsigned size = audio_effects::VOICE_FFT_SIZE;
    constexpr unsigned half = size / 2;
    int32_t reference_real[size], reference_imaginary[size], input[size];
    int32_t actual_real[size], actual_imaginary[size];
    float work_real[size], work_imaginary[size];
    uint32_t random = 0x91827364;
    int forward_max = 0, inverse_max = 0, round_trip_max = 0;
    for (unsigned frame = 0; frame < 128; ++frame) {
        for (unsigned i = 0; i < size; ++i) {
            const int32_t value = frame == 0 ? 0
                : frame == 1 ? (i == 0 ? 32767 : 0)
                : frame == 2 ? 32767
                : frame == 3 ? (i % 2 ? -32768 : 32767)
                : static_cast<int32_t>(random_value(random) & 0xffffu) - 32768;
            input[i] = reference_real[i] = actual_real[i] = value;
            reference_imaginary[i] = actual_imaginary[i] = 0;
        }
        floating::audio_effects::floating_fft_256(
            reference_real, reference_imaginary, work_real, work_imaginary, false
        );
        floating::audio_effects::floating_real_fft_256(
            actual_real, actual_imaginary, work_real, work_imaginary, false
        );
        for (unsigned i = 0; i < size; ++i) {
            forward_max = std::max(forward_max, std::abs(actual_real[i] - reference_real[i]));
            forward_max = std::max(forward_max, std::abs(actual_imaginary[i] - reference_imaginary[i]));
        }
        assert(actual_imaginary[0] == 0 && actual_imaginary[half] == 0);
        for (unsigned i = 1; i < half; ++i) {
            assert(actual_real[size - i] == actual_real[i]);
            assert(actual_imaginary[size - i] == -actual_imaginary[i]);
        }
        floating::audio_effects::floating_real_fft_256(
            actual_real, actual_imaginary, work_real, work_imaginary, true
        );
        for (unsigned i = 0; i < size; ++i) {
            round_trip_max = std::max(round_trip_max, std::abs(actual_real[i] - input[i]));
        }

        // Use the same arbitrary real spectrum for both inverse transforms.
        for (unsigned i = 0; i <= half; ++i) {
            reference_real[i] = actual_real[i] =
                static_cast<int32_t>(random_value(random) % 257u) - 128;
            reference_imaginary[i] = actual_imaginary[i] =
                i == 0 || i == half ? 0 :
                static_cast<int32_t>(random_value(random) % 257u) - 128;
            if (i > 0 && i < half) {
                reference_real[size - i] = actual_real[size - i] = actual_real[i];
                reference_imaginary[size - i] = actual_imaginary[size - i] = -actual_imaginary[i];
            }
        }
        floating::audio_effects::floating_fft_256(
            reference_real, reference_imaginary, work_real, work_imaginary, true
        );
        floating::audio_effects::floating_real_fft_256(
            actual_real, actual_imaginary, work_real, work_imaginary, true
        );
        for (unsigned i = 0; i < size; ++i) {
            inverse_max = std::max(inverse_max, std::abs(actual_real[i] - reference_real[i]));
            assert(actual_imaginary[i] == 0);
        }
    }
    std::printf("packed FFT vs full FFT: maximum error forward=%d inverse=%d, round-trip=%d\n",
                forward_max, inverse_max, round_trip_max);
    assert(forward_max <= 4);
    assert(inverse_max <= 4);
    assert(round_trip_max < 35);
}

static void check_robot_real_fft() {
    constexpr unsigned size = audio_effects::VOICE_FFT_SIZE;
    constexpr unsigned half = size / 2;
    floating::audio_effects::SpectralEffect robot{};
    floating::audio_effects::spectral_effect_reset(
        robot, floating::audio_effects::SpectralEffectType::Robotization
    );
    int32_t reference_real[size], reference_imaginary[size];
    int32_t actual_real[size], actual_imaginary[size];
    float work_real[size], work_imaginary[size];
    uint32_t random = 0x13572468;
    for (unsigned frame = 0; frame < 128; ++frame) {
        for (unsigned i = 0; i < size; ++i) {
            const int32_t sample = frame == 0 ? 0
                : frame == 1 ? (i == 0 ? 32767 : 0)
                : frame == 2 ? 32767
                : frame == 3 ? (i % 2 ? -32768 : 32767)
                : static_cast<int32_t>(random_value(random) & 0xffffu) - 32768;
            reference_real[i] = actual_real[i] = sample;
            reference_imaginary[i] = actual_imaginary[i] = 0;
        }
        floating::audio_effects::floating_real_fft_256(
            reference_real, reference_imaginary, work_real, work_imaginary, false
        );
        floating::audio_effects::spectral_fft(robot, actual_real, actual_imaginary, false);
        for (unsigned i = 0; i < size; ++i) {
            assert(actual_real[i] == reference_real[i]);
            assert(actual_imaginary[i] == reference_imaginary[i]);
        }

        for (unsigned i = 0; i <= half; ++i) {
            const int32_t magnitude = static_cast<int32_t>(
                floating::audio_effects::spectral_magnitude(
                    reference_real[i], reference_imaginary[i]
                )
            );
            reference_real[i] = actual_real[i] = magnitude;
            reference_imaginary[i] = actual_imaginary[i] = 0;
            if (i > 0 && i < half) {
                reference_real[size - i] = actual_real[size - i] = magnitude;
                reference_imaginary[size - i] = actual_imaginary[size - i] = 0;
            }
        }
        floating::audio_effects::floating_real_fft_256(
            reference_real, reference_imaginary, work_real, work_imaginary, true
        );
        floating::audio_effects::spectral_fft(robot, actual_real, actual_imaginary, true);
        for (unsigned i = 0; i < size; ++i) {
            assert(actual_real[i] == reference_real[i]);
            assert(actual_imaginary[i] == reference_imaginary[i]);
        }
    }
}

static void check_robot_high_pitch_stream() {
    for (unsigned window : {64u, 256u}) {
        floating::audio_effects::SpectralEffect wet{}, dry{}, silent{};
        for (auto *state : {&wet, &dry, &silent}) {
            floating::audio_effects::spectral_effect_reset(
                *state, floating::audio_effects::SpectralEffectType::Robotization
            );
            state->frame_hop = 42;
            state->window_size = window;
        }
        wet.mix_q15 = silent.mix_q15 = 32768;
        bool has_wet_output = false;
        for (unsigned i = 0; i < 4096; ++i) {
            const int16_t input = audio_effects::SINE_TABLE_Q15[(i * 3u) & 255u] / 3;
            const int16_t expected_dry = i < audio_effects::VOICE_FFT_SIZE
                ? 0
                : audio_effects::SINE_TABLE_Q15[((i - audio_effects::VOICE_FFT_SIZE) * 3u) & 255u] / 3;
            assert(floating::audio_effects::spectral_effect_process(dry, input) == expected_dry);
            assert(floating::audio_effects::spectral_effect_process(silent, 0) == 0);
            has_wet_output |= floating::audio_effects::spectral_effect_process(wet, input) != 0;
        }
        assert(has_wet_output);
    }
}

static void check_magnitudes() {
    using floating::audio_effects::spectral_magnitude;
    assert(spectral_magnitude(0, 0) == 0);
    assert(spectral_magnitude(3, -4) == 5);
    assert(spectral_magnitude(65535, 0) == 65535);
    assert(spectral_magnitude(INT32_MIN, INT32_MAX) == 65535);
    uint32_t random = 0x98765432;
    for (unsigned i = 0; i < 100000; ++i) {
        const int32_t real = static_cast<int32_t>(random_value(random) & 0x7fffu) - 16384;
        const int32_t imaginary = static_cast<int32_t>(random_value(random) & 0x7fffu) - 16384;
        const int32_t difference = static_cast<int32_t>(spectral_magnitude(real, imaginary)) -
            static_cast<int32_t>(audio_effects::complex_magnitude(real, imaginary));
        assert(difference >= -1 && difference <= 1);
    }
}

static void compare_effect(unsigned effect, unsigned hop, unsigned window) {
    audio_effects::SpectralEffect fixed[2]{};
    floating::audio_effects::SpectralEffect alternative[2]{};
    for (unsigned channel = 0; channel < 2; ++channel) {
        audio_effects::spectral_effect_reset(
            fixed[channel], static_cast<audio_effects::SpectralEffectType>(effect)
        );
        floating::audio_effects::spectral_effect_reset(
            alternative[channel], static_cast<floating::audio_effects::SpectralEffectType>(effect)
        );
        fixed[channel].mix_q15 = alternative[channel].mix_q15 = 32768;
        fixed[channel].frame_hop = alternative[channel].frame_hop = hop;
        fixed[channel].window_size = alternative[channel].window_size = window;
        fixed[channel].mutation_blend_q15 = alternative[channel].mutation_blend_q15 = 16000;
        fixed[channel].mutation_delay_samples = alternative[channel].mutation_delay_samples = 320;
        fixed[channel].noise_reduction_q8 = alternative[channel].noise_reduction_q8 = 512;
        fixed[channel].noise_threshold = alternative[channel].noise_threshold = 4096;
        fixed[channel].whisper_phase_q15 = alternative[channel].whisper_phase_q15 = 24000;
    }
    uint32_t random = 0x4875321;
    double signal_power = 0, difference_power = 0;
    int max_difference = 0;
    unsigned clipped_fixed = 0, clipped_alternative = 0;
    for (unsigned i = 0; i < 8192; ++i) {
        for (unsigned channel = 0; channel < 2; ++channel) {
            const int16_t input = channel == 0
                ? static_cast<int16_t>(audio_effects::SINE_TABLE_Q15[(i * 3u) & 255u] / 3)
                : static_cast<int16_t>(static_cast<int32_t>(random_value(random) % 12001u) - 6000);
            const int16_t reference = audio_effects::spectral_effect_process(fixed[channel], input);
            const int16_t actual = floating::audio_effects::spectral_effect_process(alternative[channel], input);
            const int difference = static_cast<int>(actual) - reference;
            if (std::abs(difference) > max_difference) max_difference = std::abs(difference);
            signal_power += static_cast<double>(reference) * reference;
            difference_power += static_cast<double>(difference) * difference;
            clipped_fixed += reference == 32767 || reference == -32768;
            clipped_alternative += actual == 32767 || actual == -32768;
        }
    }
    const double snr = difference_power == 0 ? 999 : 10 * std::log10(signal_power / difference_power);
    std::printf("effect=%u hop=%u window=%u: difference SNR %.1f dB, max=%d, clips=%u/%u\n",
                effect, hop, window, snr, max_difference, clipped_fixed, clipped_alternative);
    assert(signal_power > 0);
    assert(snr > 20.0);
}

int main(int argc, char **argv) {
    const bool real_fft_only =
        argc == 2 && std::strcmp(argv[1], "--real-fft-effects") == 0;
    if (argc != 1 && !real_fft_only) {
        std::fprintf(stderr, "usage: %s [--real-fft-effects]\n", argv[0]);
        return 2;
    }
    check_fft_against_dft();
    check_packed_real_fft();
    check_robot_real_fft();
    check_robot_high_pitch_stream();
    check_magnitudes();
    for (unsigned effect = 1; effect <= 4; ++effect) {
        if (real_fft_only && effect == 3) continue;
        compare_effect(effect, 64, 256);
        compare_effect(effect, effect == 3 ? 235 : 64, 127);
    }
}
