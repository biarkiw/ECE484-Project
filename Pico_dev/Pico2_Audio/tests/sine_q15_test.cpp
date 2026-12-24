#include "../audio_effects.h"

#include <cassert>
#include <cstdint>
#include <cstdlib>

int main() {
    struct Reference {
        uint32_t index;
        int16_t sample;
    };
    // Rounded reference values for a full-scale 2048-sample sine wave.
    const Reference references[] = {
        {0, 0}, {1, 101}, {127, 12446}, {255, 23099}, {256, 23170},
        {511, 32767}, {512, 32767}, {513, 32767}, {768, 23170},
        {1023, 101}, {1024, 0}, {1535, -32767}, {1536, -32767},
        {2047, -101}
    };
    for (const Reference &reference : references) {
        assert(std::abs(audio_effects::sine_q15_2048(reference.index) -
                        reference.sample) <= 5);
    }
    for (uint32_t i = 0; i < 2048; ++i) {
        const int16_t sample = audio_effects::sine_q15_2048(i);
        assert(sample == audio_effects::sine_q15_2048(i + 2048));
        assert(sample == -audio_effects::sine_q15_2048(i + 1024));
    }
}
