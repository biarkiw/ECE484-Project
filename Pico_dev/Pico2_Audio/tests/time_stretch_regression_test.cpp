#include "../audio_effects.h"

#include <cassert>
#include <cstdint>

static uint64_t stretch_hash(bool varying_controls) {
    audio_effects::TimeStretch state{};
    audio_effects::time_stretch_init(state, 32768);
    uint32_t random = 0x3725a1b9;
    uint64_t hash = UINT64_C(14695981039346656037);
    for (uint32_t i = 0; i < 120000; ++i) {
        if (i % 1024u == 0) {
            const uint16_t range = varying_controls
                ? static_cast<uint16_t>((i / 1024u) % 3u == 0 ? 0 : 32)
                : 32;
            const uint16_t ratio = varying_controls && (i / 1024u) % 2u
                ? 32768 : 49152;
            audio_effects::time_stretch_set_controls(state, ratio, range, 32768);
        }
        random ^= random << 13;
        random ^= random >> 17;
        random ^= random << 5;
        const int16_t input = i % 4096u < 512u
            ? 0 : static_cast<int16_t>(static_cast<int32_t>(random % 20001u) - 10000);
        const uint16_t output = static_cast<uint16_t>(
            audio_effects::time_stretch_process(state, input)
        );
        hash = (hash ^ output) * UINT64_C(1099511628211);
    }
    hash = (hash ^ state.analysis_position_q16) * UINT64_C(1099511628211);
    return hash;
}

int main() {
    const uint64_t fixed = stretch_hash(false);
    const uint64_t varying = stretch_hash(true);
    // Original implementation with signed, widened overlap normalization.
    assert(fixed == UINT64_C(0x18a508eb2e048344));
    assert(varying == UINT64_C(0xa6643cab5884b051));
}
