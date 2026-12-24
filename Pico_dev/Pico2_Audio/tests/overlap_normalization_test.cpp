#include "../audio_effects.h"

#include <cassert>
#include <cstdint>
#include <limits>

static void check_effects(int32_t sum, uint32_t weight, int16_t expected) {
    audio_effects::SpectralEffect spectral{};
    audio_effects::spectral_effect_reset(
        spectral, audio_effects::SpectralEffectType::Robotization
    );
    spectral.mix_q15 = 32768;
    spectral.sample_count = audio_effects::VOICE_FFT_SIZE;
    spectral.overlap_add[audio_effects::VOICE_FFT_SIZE] = sum;
    spectral.overlap_weight[audio_effects::VOICE_FFT_SIZE] = weight;
    assert(audio_effects::spectral_effect_process(spectral, 0) == expected);

    audio_effects::TimeStretch stretch{};
    audio_effects::time_stretch_init(stretch, 32768);
    stretch.input_samples = audio_effects::SOLA_FRAME_SIZE;
    stretch.output_samples = audio_effects::SOLA_FRAME_SIZE;
    stretch.overlap_add[audio_effects::SOLA_FRAME_SIZE] = sum;
    stretch.overlap_weight[audio_effects::SOLA_FRAME_SIZE] = weight;
    assert(audio_effects::time_stretch_process(stretch, 0) == expected);
}

#if AUDIO_SPECTRAL_FLOAT
static uint32_t random_value(uint32_t &state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static void check_spectral_normalization() {
    const int32_t sums[] = {
        INT32_MIN, INT32_MIN + 1, -32769, -32768, -1,
        0, 1, 32767, 32768, INT32_MAX
    };
    const uint32_t weights[] = {
        0, 1, 2, 32767, 32768, 65536, INT32_MAX,
        UINT32_C(2147483648), UINT32_MAX
    };
    for (int32_t sum : sums) {
        for (uint32_t weight : weights) {
            assert(audio_effects::spectral_normalize_overlap_sample(sum, weight) ==
                   audio_effects::normalize_overlap_sample(sum, weight));
        }
    }

    uint32_t random = 0x579bca42u;
    for (unsigned i = 0; i < 1000000; ++i) {
        const uint32_t weight = random_value(random);
        const int32_t sum = static_cast<int32_t>(random_value(random));
        assert(audio_effects::spectral_normalize_overlap_sample(sum, weight) ==
               audio_effects::normalize_overlap_sample(sum, weight));
    }
}
#endif

int main() {
    check_effects(-1000, 32768, -1000);
    check_effects(1000, 32768, 1000);
    check_effects(-1, 0, 0);
    check_effects(-3, 65536, -1);
    check_effects(3, 65536, 1);
    check_effects(std::numeric_limits<int32_t>::max(), 1, 32767);
    check_effects(std::numeric_limits<int32_t>::min(), 1, -32768);
#if AUDIO_SPECTRAL_FLOAT
    check_spectral_normalization();
#endif
}
