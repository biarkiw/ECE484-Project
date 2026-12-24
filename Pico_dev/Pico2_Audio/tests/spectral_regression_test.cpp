#include "../audio_effects.h"

#include <cassert>
#include <cstdint>
#include <limits>

static uint32_t random_value(uint32_t &state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static uint64_t hash_value(uint64_t hash, uint32_t value) {
    return (hash ^ value) * UINT64_C(1099511628211);
}

static void check_integer_sqrt() {
    for (uint32_t root = 0; root <= 65535u; ++root) {
        const uint64_t square = static_cast<uint64_t>(root) * root;
        assert(audio_effects::integer_sqrt(square) == root);
        if (root > 0) {
            assert(audio_effects::integer_sqrt(square - 1u) == root - 1u);
        }
        assert(audio_effects::integer_sqrt(square + 1u) ==
               (root == 0 ? 1u : root));
    }
    assert(audio_effects::integer_sqrt(UINT64_C(1) << 32u) == 65535u);
    assert(audio_effects::integer_sqrt(std::numeric_limits<uint64_t>::max()) == 65535u);
    uint32_t random = 0xc3201e4bu;
    for (unsigned i = 0; i < 100000; ++i) {
        const uint64_t value = random_value(random);
        const uint64_t root = audio_effects::integer_sqrt(value);
        assert(root <= 65535u && root * root <= value);
        assert(root == 65535u || (root + 1u) * (root + 1u) > value);
    }
}

static void check_real_fft() {
    uint32_t random = 0x4abc7123;
    for (unsigned direction = 0; direction < 2; ++direction) {
        const bool inverse = direction != 0;
        for (unsigned frame = 0; frame < 128; ++frame) {
            int32_t reference_real[audio_effects::VOICE_FFT_SIZE];
            int32_t actual_real[audio_effects::VOICE_FFT_SIZE];
            int32_t reference_imaginary[audio_effects::VOICE_FFT_SIZE]{};
            int32_t actual_imaginary[audio_effects::VOICE_FFT_SIZE]{};
            for (unsigned i = 0; i < audio_effects::VOICE_FFT_SIZE; ++i) {
                const int32_t value = frame == 0 ? 0
                    : frame == 1 ? (i == 0 ? 32767 : 0)
                    : frame == 2 ? (i % 2 ? -32768 : 32767)
                    : static_cast<int32_t>(random_value(random) & 0xffffu) -
                        (inverse ? 0 : 32768);
                reference_real[i] = actual_real[i] = value;
            }
            audio_effects::fixed_fft_256(reference_real, reference_imaginary, inverse);
            audio_effects::fixed_fft_256_real_input(actual_real, actual_imaginary, inverse);
            for (unsigned i = 0; i < audio_effects::VOICE_FFT_SIZE; ++i) {
                assert(actual_real[i] == reference_real[i]);
                assert(actual_imaginary[i] == reference_imaginary[i]);
            }
        }
    }
}

static void check_robot_stereo_independence() {
    audio_effects::SpectralEffect left{}, right{}, left_reference{};
    audio_effects::spectral_effect_reset(left, audio_effects::SpectralEffectType::Robotization);
    audio_effects::spectral_effect_reset(right, audio_effects::SpectralEffectType::Robotization);
    audio_effects::spectral_effect_reset(left_reference, audio_effects::SpectralEffectType::Robotization);
    left.mix_q15 = right.mix_q15 = left_reference.mix_q15 = 32768;
    uint32_t random = 0x243f6a88;
    bool different = false;
    for (unsigned i = 0; i < 2048; ++i) {
        const int16_t left_input = audio_effects::SINE_TABLE_Q15[i & 255u] / 2;
        const int16_t right_input =
            static_cast<int16_t>(static_cast<int32_t>(random_value(random) & 0x7fffu) - 16384);
        const int16_t left_output = audio_effects::spectral_effect_process(left, left_input);
        const int16_t right_output = audio_effects::spectral_effect_process(right, right_input);
        assert(left_output == audio_effects::spectral_effect_process(left_reference, left_input));
        different |= left_output != right_output;
    }
    assert(different);
}

static uint64_t fft_hash(bool inverse) {
    uint64_t hash = UINT64_C(14695981039346656037);
    uint32_t random = 0x12345678;
    for (unsigned frame = 0; frame < 16; ++frame) {
        int32_t real[audio_effects::VOICE_FFT_SIZE];
        int32_t imaginary[audio_effects::VOICE_FFT_SIZE];
        for (unsigned i = 0; i < audio_effects::VOICE_FFT_SIZE; ++i) {
            real[i] = static_cast<int32_t>(random_value(random) & 0xffffu) - 32768;
            imaginary[i] = static_cast<int32_t>(random_value(random) & 0xffffu) - 32768;
        }
        audio_effects::fixed_fft_256(real, imaginary, inverse);
        for (unsigned i = 0; i < audio_effects::VOICE_FFT_SIZE; ++i) {
            hash = hash_value(hash, static_cast<uint32_t>(real[i]));
            hash = hash_value(hash, static_cast<uint32_t>(imaginary[i]));
        }
    }
    return hash;
}

static uint64_t effect_hash(audio_effects::SpectralEffectType type) {
    audio_effects::SpectralEffect state{};
    audio_effects::spectral_effect_reset(state, type);
    state.mix_q15 = 24576;
    state.mutation_blend_q15 = 16000;
    state.mutation_delay_samples = 320;
    state.noise_reduction_q8 = 512;
    state.noise_threshold = 4096;
    state.whisper_phase_q15 = 24000;
    const uint16_t windows[] = {256, 64, 127, 192, 0, 257, 256};
    uint64_t hash = UINT64_C(14695981039346656037);
    uint32_t random = 0x87654321;
    for (unsigned i = 0; i < 7u * 512u; ++i) {
        state.window_size = windows[i / 512u];
        if (type == audio_effects::SpectralEffectType::Robotization) {
            state.frame_hop = i < 1024u ? 59 : 235;
        }
        const int16_t input = static_cast<int16_t>(
            static_cast<int32_t>(random_value(random) % 12001u) - 6000
        );
        hash = hash_value(
            hash,
            static_cast<uint16_t>(audio_effects::spectral_effect_process(state, input))
        );
    }
    return hash;
}

static uint64_t denoise_profile_hash() {
    audio_effects::SpectralEffect state{};
    audio_effects::spectral_effect_reset(
        state, audio_effects::SpectralEffectType::Denoising
    );
    state.mix_q15 = 32768;
    state.noise_reduction_q8 = 768;
    uint64_t hash = UINT64_C(14695981039346656037);
    uint32_t random = 0x45bc7652;
    for (unsigned i = 0; i < 4096; ++i) {
        state.noise_threshold = i >= 512u && i < 2048u ? 4096 : 0;
        const int16_t input = static_cast<int16_t>(
            static_cast<int32_t>(random_value(random) % 10001u) - 5000
        );
        hash = hash_value(hash, static_cast<uint16_t>(
            audio_effects::spectral_effect_process(state, input)
        ));
    }
    for (uint32_t magnitude : state.noise_profile) {
        hash = hash_value(hash, magnitude);
    }
    return hash_value(hash, state.noise_profile_ready);
}

static void check_frame_callback() {
    audio_effects::SpectralEffect plain{};
    audio_effects::SpectralEffect observed{};
    audio_effects::spectral_effect_reset(
        plain, audio_effects::SpectralEffectType::Robotization
    );
    audio_effects::spectral_effect_reset(
        observed, audio_effects::SpectralEffectType::Robotization
    );
    plain.mix_q15 = observed.mix_q15 = 32768;
    unsigned frames = 0;
    for (unsigned i = 0; i < 320; ++i) {
        const int16_t input = static_cast<int16_t>(i * 13);
        const int16_t expected = audio_effects::spectral_effect_process(plain, input);
        const int16_t actual = audio_effects::spectral_effect_process(
            observed, input,
            [&](audio_effects::SpectralEffect &state, uint32_t current_sample) {
                ++frames;
                audio_effects::spectral_effect_process_frame(state, current_sample);
            }
        );
        assert(actual == expected);
    }
    assert(frames == 2);
}

int main() {
    check_integer_sqrt();
    check_real_fft();
    check_robot_stereo_independence();
    check_frame_callback();
    const uint64_t results[] = {
        fft_hash(false),
        fft_hash(true),
        effect_hash(audio_effects::SpectralEffectType::Mutation),
        effect_hash(audio_effects::SpectralEffectType::Denoising),
        effect_hash(audio_effects::SpectralEffectType::Robotization),
        effect_hash(audio_effects::SpectralEffectType::Whisperization),
        denoise_profile_hash(),
    };
    // Original implementation with signed, widened overlap normalization.
    const uint64_t expected[] = {
        UINT64_C(0xf0beb70133f54400), UINT64_C(0x9c6887ba423eb5b3),
        UINT64_C(0xf9a631ec87bab673), UINT64_C(0x1654a4f55f439a1b),
        UINT64_C(0x59594c266f97c87a), UINT64_C(0x16dd1b25e7e60ba5),
        UINT64_C(0x2185126e6dedd978)
    };
    for (unsigned i = 0; i < sizeof(results) / sizeof(results[0]); ++i) {
        assert(results[i] == expected[i]);
    }
}
