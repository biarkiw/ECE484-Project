#ifndef AUDIO_INPUT_BUFFER_H
#define AUDIO_INPUT_BUFFER_H

#include <atomic>
#include <cstdint>

struct StereoFrame {
    int16_t left;
    int16_t right;
};

static_assert(sizeof(StereoFrame) == 2u * sizeof(int16_t));
static_assert(std::atomic<uint32_t>::is_always_lock_free);

// Single-producer/single-consumer queue: commit publishes a filled block;
// release makes a consumed block reusable. Acquire/release operations
// synchronize block contents.
template <uint32_t BlockSize, uint32_t BlockCount>
class AudioInputBuffer {
    static_assert(BlockSize > 0 && BlockCount > 0 &&
                  (BlockCount & (BlockCount - 1u)) == 0);

public:
    StereoFrame *producer_block() {
        const uint32_t written = written_.load(std::memory_order_relaxed);
        if (written - read_.load(std::memory_order_acquire) >= BlockCount) {
            return nullptr;
        }
        return blocks_[written % BlockCount];
    }

    void producer_commit() {
        const uint32_t written = written_.load(std::memory_order_relaxed);
        written_.store(written + 1u, std::memory_order_release);
    }

    const StereoFrame *consumer_block() {
        const uint32_t read = read_.load(std::memory_order_relaxed);
        if (read == written_.load(std::memory_order_acquire)) {
            return nullptr;
        }
        return blocks_[read % BlockCount];
    }

    void consumer_release() {
        const uint32_t read = read_.load(std::memory_order_relaxed);
        read_.store(read + 1u, std::memory_order_release);
    }

private:
    StereoFrame blocks_[BlockCount][BlockSize]{};
    std::atomic<uint32_t> written_{0};
    std::atomic<uint32_t> read_{0};
};

// Track stereo words in the circular DMA ring, including transfer-count
// reloads. Discard whole frames to preserve channel alignment.
class AudioCaptureCursor {
public:
    AudioCaptureCursor(uint32_t ring_words, uint32_t reload)
        : ring_words_(ring_words), reload_(reload) {}

    void reset(uint32_t progress) {
        previous_progress_ = progress;
        read_index_ = (progress % ring_words_) & ~1u;
        available_ = progress & 1u;
    }

    uint32_t observe(uint32_t progress) {
        const uint32_t delta = progress >= previous_progress_
            ? progress - previous_progress_
            : reload_ - previous_progress_ + progress;
        previous_progress_ = progress;
        available_ += delta;
        if (available_ <= ring_words_ * 3u / 4u) {
            return 0;
        }
        // Leave headroom for DMA to keep writing while a block is copied.
        const uint32_t discarded = (available_ - ring_words_ / 2u) & ~1u;
        read_index_ = (read_index_ + discarded) % ring_words_;
        available_ -= discarded;
        return discarded / 2u;
    }

    uint32_t available_words() const { return available_; }
    uint32_t read_index() const { return read_index_; }

    void consume(uint32_t words) {
        read_index_ = (read_index_ + words) % ring_words_;
        available_ -= words;
    }

private:
    uint32_t ring_words_;
    uint32_t reload_;
    uint32_t previous_progress_ = 0;
    uint32_t read_index_ = 0;
    uint32_t available_ = 0;
};

#endif
