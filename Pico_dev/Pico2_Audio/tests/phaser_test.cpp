#include "../audio_effects.h"

#include <cassert>
#include <cmath>
#include <cstdint>

static double gain_at(int16_t coefficient, double frequency) {
    constexpr int sample_rate = 32000;
    constexpr double pi = 3.14159265358979323846;
    audio_effects::Phaser state{};
    audio_effects::phaser_init(state, sample_rate, 0, coefficient, coefficient,
                               audio_effects::Q15_ONE / 2);
    double input_energy = 0;
    double output_energy = 0;
    for (int i = 0; i < sample_rate; ++i) {
        const int16_t input = static_cast<int16_t>(
            4000 * std::sin(2 * pi * frequency * i / sample_rate)
        );
        const int16_t output = audio_effects::phaser_process(state, input);
        if (i >= sample_rate / 4) {
            input_energy += static_cast<double>(input) * input;
            output_energy += static_cast<double>(output) * output;
        }
    }
    return std::sqrt(output_energy / input_energy);
}

int main() {
    assert(gain_at(-15625, 100) < 0.05);
    assert(gain_at(-15625, 200) > 0.5);
    assert(gain_at(-2531, 3000) < 0.05);
    assert(gain_at(-2531, 1500) > 0.5);
}
