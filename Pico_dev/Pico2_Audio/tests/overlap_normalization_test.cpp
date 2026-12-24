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

int main() {
    check_effects(-1000, 32768, -1000);
    check_effects(1000, 32768, 1000);
    check_effects(-1, 0, 0);
    check_effects(-3, 65536, -1);
    check_effects(3, 65536, 1);
    check_effects(std::numeric_limits<int32_t>::max(), 1, 32767);
    check_effects(std::numeric_limits<int32_t>::min(), 1, -32768);
}
