#include "../audio_clock.h"
#include "../wav_playlist.h"

#include <cassert>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <vector>

static void check_frame(WavFrame frame, int16_t left, int16_t right) {
    assert(frame.left == left);
    assert(frame.right == right);
}

int main(int argc, char **argv) {
    assert(argc == 4);
    const uint32_t dac_divider = audio_dac_clock_divider(144000000, 44100);
    const uint32_t adc_divider = dac_divider / 65u * 32u;
    assert(dac_divider * 64u == adc_divider * 130u);
    const uint32_t actual_rate = 144000000u * 4u / dac_divider;
    assert(actual_rate >= 44080 && actual_rate <= 44120);

    // Mono with an odd-length, padded metadata chunk before the format.
    const uint8_t mono[] = {
        'R','I','F','F', 50,0,0,0, 'W','A','V','E',
        'J','U','N','K', 1,0,0,0, 0,0,
        'f','m','t',' ', 16,0,0,0, 1,0,1,0,
        0x44,0xac,0,0, 0x88,0x58,1,0, 2,0,16,0,
        'd','a','t','a', 4,0,0,0, 0x00,0x80, 0xff,0x7f
    };
    const uint8_t stereo[] = {
        'R','I','F','F', 40,0,0,0, 'W','A','V','E',
        'f','m','t',' ', 16,0,0,0, 1,0,2,0,
        0x44,0xac,0,0, 0x10,0xb1,2,0, 4,0,16,0,
        'd','a','t','a', 4,0,0,0, 0xff,0xff, 1,0
    };
    WavClip clips[2]{};
    assert(wav_parse(mono, sizeof(mono), 44100, &clips[0]));
    assert(wav_parse(stereo, sizeof(stereo), 44100, &clips[1]));
    assert(!wav_parse(mono, sizeof(mono) - 1, 44100, &clips[0]));
    assert(!wav_parse(stereo, sizeof(stereo), 48000, &clips[1]));
    WavPlaylist playlist{clips, 2, 0, 0};
    check_frame(wav_playlist_next(&playlist), -32768, -32768);
    check_frame(wav_playlist_next(&playlist), 32767, 32767);
    check_frame(wav_playlist_next(&playlist), -1, 1);
    check_frame(wav_playlist_next(&playlist), -32768, -32768);

    std::vector<uint8_t> invalid(stereo, stereo + sizeof(stereo));
    invalid[40] = 3;
    assert(!wav_parse(invalid.data(), invalid.size(), 44100, &clips[1]));
    invalid[40] = 255;
    assert(!wav_parse(invalid.data(), invalid.size(), 44100, &clips[1]));

    const size_t frame_counts[] = {235200, 330674, 217364};
    const uint16_t channels[] = {2, 1, 1};
    std::vector<uint8_t> files[3];
    WavClip real_clips[3]{};
    for (size_t i = 0; i < 3; ++i) {
        std::ifstream input(argv[i + 1], std::ios::binary);
        assert(input);
        files[i] = std::vector<uint8_t>(
            std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
        assert(wav_parse(files[i].data(), files[i].size(), 44100, &real_clips[i]));
        assert(real_clips[i].channels == channels[i]);
        assert(real_clips[i].size == frame_counts[i] * channels[i] * 2u);
    }
    WavPlaylist real_playlist{real_clips, 3, 0, 0};
    for (size_t i = 0; i < 3; ++i) {
        for (size_t frame = 0; frame < frame_counts[i]; ++frame) {
            assert(real_playlist.clip_index == i);
            wav_playlist_next(&real_playlist);
        }
    }
    assert(real_playlist.clip_index == 0 && real_playlist.byte_offset == 0);
}
