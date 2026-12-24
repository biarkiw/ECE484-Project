#define AUDIO_SPECTRAL_FLOAT 1
#include "../audio_effects.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <vector>

using Clock = std::chrono::steady_clock;
using Frame = std::array<int32_t, audio_effects::VOICE_FFT_SIZE>;

static uint32_t random_value(uint32_t &state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static uint32_t reference_sqrt(uint64_t value) {
    uint32_t lower = 0;
    uint32_t upper = 65536u;
    while (lower + 1u < upper) {
        const uint32_t middle = lower + (upper - lower) / 2u;
        if (static_cast<uint64_t>(middle) * middle <= value) {
            lower = middle;
        } else {
            upper = middle;
        }
    }
    return lower;
}

static long long microseconds(Clock::time_point start) {
    return std::chrono::duration_cast<std::chrono::microseconds>(
        Clock::now() - start
    ).count();
}

int main() {
    constexpr size_t frame_count = 4096;
    constexpr size_t magnitude_count = 2000000;
    uint32_t random = 0x12345678;
    std::vector<Frame> input(frame_count);
    for (Frame &frame : input) {
        for (int32_t &sample : frame) {
            sample = static_cast<int32_t>(random_value(random) & 0xffffu) - 32768;
        }
    }
    for (unsigned direction = 0; direction < 2; ++direction) {
        const bool inverse = direction != 0;
        std::vector<Frame> old_real = input;
        std::vector<Frame> new_real = input;
        std::vector<Frame> old_imaginary(frame_count);
        std::vector<Frame> new_imaginary(frame_count);
        auto start = Clock::now();
        for (size_t i = 0; i < frame_count; ++i) {
            audio_effects::fixed_fft_256(
                old_real[i].data(), old_imaginary[i].data(), inverse
            );
        }
        const auto old_us = microseconds(start);
        start = Clock::now();
        for (size_t i = 0; i < frame_count; ++i) {
            audio_effects::fixed_fft_256_real_input(
                new_real[i].data(), new_imaginary[i].data(), inverse
            );
        }
        const auto new_us = microseconds(start);
        if (old_real != new_real || old_imaginary != new_imaginary) {
            std::fprintf(stderr, "FFT outputs differ\n");
            return 1;
        }
        std::printf("%s FFT: generic=%lld us real-input=%lld us (%zu frames)\n",
                    inverse ? "inverse" : "forward", old_us, new_us, frame_count);
    }
    for (unsigned direction = 0; direction < 2; ++direction) {
        const bool inverse = direction != 0;
        std::vector<Frame> source_real = input;
        std::vector<Frame> source_imaginary(frame_count);
        float work_real[audio_effects::VOICE_FFT_SIZE];
        float work_imaginary[audio_effects::VOICE_FFT_SIZE];
        if (inverse) {
            for (size_t i = 0; i < frame_count; ++i) {
                audio_effects::floating_real_fft_256(
                    source_real[i].data(), source_imaginary[i].data(),
                    work_real, work_imaginary, false
                );
            }
        }
        std::vector<Frame> full_real = source_real;
        std::vector<Frame> full_imaginary = source_imaginary;
        std::vector<Frame> packed_real = source_real;
        std::vector<Frame> packed_imaginary = source_imaginary;
        auto start = Clock::now();
        for (size_t i = 0; i < frame_count; ++i) {
            audio_effects::floating_fft_256(
                full_real[i].data(), full_imaginary[i].data(),
                work_real, work_imaginary, inverse
            );
        }
        const auto full_us = microseconds(start);
        start = Clock::now();
        for (size_t i = 0; i < frame_count; ++i) {
            audio_effects::floating_real_fft_256(
                packed_real[i].data(), packed_imaginary[i].data(),
                work_real, work_imaginary, inverse
            );
        }
        const auto packed_us = microseconds(start);
        int32_t max_difference = 0;
        for (size_t i = 0; i < frame_count; ++i) {
            for (size_t k = 0; k < audio_effects::VOICE_FFT_SIZE; ++k) {
                const int32_t difference = full_real[i][k] - packed_real[i][k];
                const int32_t magnitude = difference < 0 ? -difference : difference;
                if (magnitude > max_difference) max_difference = magnitude;
            }
        }
        std::printf("%s float FFT: full=%lld us packed=%lld us max real difference=%d (%zu frames)\n",
                    inverse ? "inverse" : "forward", full_us, packed_us,
                    max_difference, frame_count);
    }
    std::vector<uint64_t> powers(magnitude_count);
    for (uint64_t &power : powers) {
        const int64_t real = static_cast<int32_t>(random_value(random) & 0x7fffu) - 16384;
        const int64_t imaginary = static_cast<int32_t>(random_value(random) & 0x7fffu) - 16384;
        power = static_cast<uint64_t>(real * real + imaginary * imaginary);
    }
    uint64_t old_sum = 0;
    auto start = Clock::now();
    for (uint64_t power : powers) {
        old_sum += reference_sqrt(power);
    }
    const auto old_us = microseconds(start);
    uint64_t new_sum = 0;
    start = Clock::now();
    for (uint64_t power : powers) {
        new_sum += audio_effects::integer_sqrt(power);
    }
    const auto new_us = microseconds(start);
    if (old_sum != new_sum) {
        std::fprintf(stderr, "Magnitude results differ\n");
        return 1;
    }
    std::printf("magnitude sqrt: generic=%lld us optimized=%lld us (%zu values)\n",
                old_us, new_us, magnitude_count);
}
