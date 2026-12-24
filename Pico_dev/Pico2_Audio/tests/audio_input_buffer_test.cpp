#include "../audio_input_buffer.h"

#include <cassert>
#include <cstdint>
#include <thread>

static void check_queue_boundaries() {
    AudioInputBuffer<2, 2> queue;
    assert(queue.consumer_block() == nullptr);
    StereoFrame *first = queue.producer_block();
    first[0] = {1, -1};
    first[1] = {2, -2};
    queue.producer_commit();
    StereoFrame *second = queue.producer_block();
    second[0] = {3, -3};
    second[1] = {4, -4};
    queue.producer_commit();
    assert(queue.producer_block() == nullptr);
    const StereoFrame *read = queue.consumer_block();
    assert(read[0].left == 1 && read[1].right == -2);
    queue.consumer_release();
    assert(queue.producer_block() == first);
    read = queue.consumer_block();
    assert(read[0].left == 3 && read[1].right == -4);
    queue.consumer_release();
    assert(queue.consumer_block() == nullptr);
}

static void check_concurrent_queue() {
    constexpr uint32_t count = 100000;
    AudioInputBuffer<4, 8> queue;
    std::thread producer([&] {
        for (uint32_t i = 0; i < count; ++i) {
            StereoFrame *block;
            while (!(block = queue.producer_block())) {
                std::this_thread::yield();
            }
            for (unsigned j = 0; j < 4; ++j) {
                const int16_t value = static_cast<int16_t>((i + j) % 30000u);
                block[j] = {value, static_cast<int16_t>(-value)};
            }
            queue.producer_commit();
        }
    });
    for (uint32_t i = 0; i < count; ++i) {
        const StereoFrame *block;
        while (!(block = queue.consumer_block())) {
            std::this_thread::yield();
        }
        for (unsigned j = 0; j < 4; ++j) {
            const int16_t value = static_cast<int16_t>((i + j) % 30000u);
            assert(block[j].left == value && block[j].right == -value);
        }
        queue.consumer_release();
    }
    producer.join();
    assert(queue.consumer_block() == nullptr);
}

static void check_capture_cursor() {
    constexpr uint32_t reload = 4096;
    AudioCaptureCursor cursor(512, reload);
    cursor.reset(511);
    assert(cursor.read_index() == 510 && cursor.available_words() == 1);
    assert(cursor.observe(513) == 0);
    assert(cursor.available_words() == 3);
    cursor.consume(2);
    assert(cursor.read_index() == 0 && cursor.available_words() == 1);
    assert(cursor.observe(913) == 72);
    assert(cursor.read_index() == 144 && cursor.available_words() == 257);
    cursor.consume(256);
    assert(cursor.read_index() == 400 && cursor.available_words() == 1);

    cursor.reset(reload - 2);
    assert(cursor.observe(3) == 0);
    assert(cursor.read_index() == 510 && cursor.available_words() == 5);
    cursor.consume(4);
    assert(cursor.read_index() == 2 && cursor.available_words() == 1);

    cursor.reset(0);
    assert(cursor.observe(1100) == 422);
    assert(cursor.read_index() == 332 && cursor.available_words() == 256);
}

int main() {
    check_queue_boundaries();
    check_concurrent_queue();
    check_capture_cursor();
}
