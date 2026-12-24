#ifndef WAV_PLAYLIST_H
#define WAV_PLAYLIST_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

struct WavClip {
    const uint8_t *data;
    size_t size;
    uint16_t channels;
};

struct WavFrame {
    int16_t left;
    int16_t right;
};

static inline uint16_t wav_u16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8u));
}

static inline uint32_t wav_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8u) |
           ((uint32_t)p[2] << 16u) | ((uint32_t)p[3] << 24u);
}

// Accept 16-bit PCM mono or stereo at the requested rate. Walk RIFF chunks
// within the declared container and account for odd-byte padding.
static inline bool wav_parse(const uint8_t *bytes, size_t size,
                             uint32_t sample_rate, WavClip *clip) {
    if (size < 12 || memcmp(bytes, "RIFF", 4) != 0 ||
        memcmp(bytes + 8, "WAVE", 4) != 0 ||
        wav_u32(bytes + 4) < 4 || wav_u32(bytes + 4) > size - 8) {
        return false;
    }
    const size_t end = (size_t)wav_u32(bytes + 4) + 8u;
    bool have_format = false;
    bool have_data = false;
    WavClip result{};
    for (size_t pos = 12; pos < end;) {
        if (end - pos < 8) return false;
        const uint8_t *chunk = bytes + pos;
        const size_t length = wav_u32(chunk + 4);
        pos += 8;
        if (length > end - pos || (length & 1u) > end - pos - length) {
            return false;
        }
        if (memcmp(chunk, "fmt ", 4) == 0) {
            if (have_format || length < 16 || wav_u16(bytes + pos) != 1 ||
                (wav_u16(bytes + pos + 2) != 1 && wav_u16(bytes + pos + 2) != 2) ||
                wav_u32(bytes + pos + 4) != sample_rate ||
                wav_u16(bytes + pos + 14) != 16) return false;
            result.channels = wav_u16(bytes + pos + 2);
            if (wav_u16(bytes + pos + 12) != result.channels * 2u ||
                wav_u32(bytes + pos + 8) != sample_rate * result.channels * 2u) {
                return false;
            }
            have_format = true;
        } else if (memcmp(chunk, "data", 4) == 0) {
            if (have_data) return false;
            result.data = bytes + pos;
            result.size = length;
            have_data = true;
        }
        pos += length + (length & 1u);
    }
    if (!have_format || !have_data || result.size == 0 ||
        result.size % (result.channels * 2u) != 0) return false;
    *clip = result;
    return true;
}

struct WavPlaylist {
    const WavClip *clips;
    size_t count;
    size_t clip_index;
    size_t byte_offset;
};

static inline int16_t wav_sample(const uint8_t *p) {
    const uint16_t value = wav_u16(p);
    return value < 0x8000u ? (int16_t)value : (int16_t)((int32_t)value - 65536);
}

// Duplicate mono samples into both channels and wrap to the next clip at
// the end of each data chunk.
static inline WavFrame wav_playlist_next(WavPlaylist *playlist) {
    const WavClip *clip = &playlist->clips[playlist->clip_index];
    const uint8_t *frame = clip->data + playlist->byte_offset;
    const int16_t left = wav_sample(frame);
    const int16_t right = clip->channels == 2 ? wav_sample(frame + 2) : left;
    playlist->byte_offset += clip->channels * 2u;
    if (playlist->byte_offset == clip->size) {
        playlist->byte_offset = 0;
        playlist->clip_index = (playlist->clip_index + 1u) % playlist->count;
    }
    return {left, right};
}

#endif
