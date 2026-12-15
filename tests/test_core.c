/**
 * @file test_core.c
 * @brief Host test suite for TP02 components that run independently of ESP-IDF.
 *
 * Exercise ring concurrency and loss recovery, and frame encoding and decoding.
 */

#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>

#include "protocol.h"
#include "uart_ring_buffer.h"

/**
 * @brief Check empty and full behavior, ordering and index wrap.
 * @note EXECUTION CONTEXT: Host test runner.
 * @note CONCURRENCY: Uses a test-local ring.
 */
static void Si_Test_Ring(void)
{
    uart_ring_buffer_t ring = {0};
    uint8_t byte = 0;
    assert(SE_Ring_IsEmpty(&ring));
    assert(!SE_Ring_Pop(&ring, &byte));
    atomic_store(&ring.head, UINT32_MAX - 100);
    atomic_store(&ring.tail, UINT32_MAX - 100);
    for (unsigned i = 0; i < UART_RING_CAPACITY; ++i) {
        assert(SE_Ring_PushFromISR(&ring, (uint8_t)i));
    }
    assert(!SE_Ring_PushFromISR(&ring, 0));
    for (unsigned i = 0; i < UART_RING_CAPACITY; ++i) {
        assert(SE_Ring_Pop(&ring, &byte) && byte == (uint8_t)i);
    }
    assert(SE_Ring_IsEmpty(&ring));
    assert(SE_Ring_PushFromISR(&ring, 123));
    SE_Ring_Discard(&ring);
    assert(SE_Ring_IsEmpty(&ring));
}

enum { CONCURRENT_BYTES = 1000000 };

/**
 * @brief Publish test bytes concurrently with the host consumer.
 * @param arg Ring shared with the host test runner.
 * @return NULL on normal thread exit.
 * @note EXECUTION CONTEXT: Host producer thread.
 * @note SCHEDULING: Yields when the ring is full.
 * @note CONCURRENCY: The only writer of head in the concurrent test.
 */
static void *Sa_Test_Produce(void *arg)
{
    uart_ring_buffer_t *ring = arg;
    for (unsigned i = 0; i < CONCURRENT_BYTES; ++i) {
        while (!SE_Ring_PushFromISR(ring, (uint8_t)(i % 251))) {
            sched_yield();
        }
    }
    return NULL;
}

/**
 * @brief Check byte ordering with concurrent producer and consumer.
 * @note EXECUTION CONTEXT: Host test runner.
 * @note SCHEDULING: Waits for the producer thread to finish.
 * @note CONCURRENCY: Each thread writes only its owned ring index.
 */
static void Si_Test_ConcurrentRing(void)
{
    uart_ring_buffer_t ring = {0};
    pthread_t producer;
    assert(pthread_create(&producer, NULL, Sa_Test_Produce, &ring) == 0);
    for (unsigned i = 0; i < CONCURRENT_BYTES; ++i) {
        uint8_t byte;
        while (!SE_Ring_Pop(&ring, &byte)) {
            sched_yield();
        }
        assert(byte == (uint8_t)(i % 251));
    }
    assert(pthread_join(producer, NULL) == 0);
    assert(SE_Ring_IsEmpty(&ring));
}

/**
 * @brief Check loss counter wrap, flushing and decoding after a discontinuity.
 * @note EXECUTION CONTEXT: Host test runner.
 * @note CONCURRENCY: Simulates producer and consumer steps over local state.
 */
static void Si_Test_RingLossRecovery(void)
{
    uart_ring_buffer_t ring = {0};
    _Atomic uint32_t loss = UINT32_MAX;
    uint32_t seen = UINT32_MAX;
    frame_decoder_t decoder;
    frame_t output;
    uint8_t byte;
    SE_Frame_Reset(&decoder);

    assert(SE_Ring_PushFromISR(&ring, FRAME_SOF));
    assert(SE_Ring_Pop(&ring, &byte));
    assert(SE_Frame_DecodeByte(&decoder, byte, &output) == FRAME_PENDING);

    for (unsigned i = 0; i < UART_RING_CAPACITY; ++i) {
        assert(SE_Ring_PushFromISR(&ring, FRAME_DATA));
    }
    assert(!SE_Ring_PushFromISR(&ring, FRAME_ACK));
    atomic_fetch_add_explicit(&loss, 1, memory_order_release);
    // Model RX popping before checking the generation. The loss wraps to zero.
    assert(SE_Ring_Pop(&ring, &byte));
    uint32_t current = atomic_load_explicit(&loss, memory_order_acquire);
    assert(current == 0 && current != seen);
    seen = current;

    // Another ISR reports loss after the snapshot, before discard finishes.
    atomic_fetch_add_explicit(&loss, 1, memory_order_release);
    SE_Ring_Discard(&ring);
    SE_Frame_Reset(&decoder);
    assert(SE_Ring_IsEmpty(&ring));
    assert(decoder.position == 0);

    // Empty does not override the second loss.
    assert(!SE_Ring_Pop(&ring, &byte));
    current = atomic_load_explicit(&loss, memory_order_acquire);
    assert(current != seen);
    seen = current;
    SE_Ring_Discard(&ring);
    SE_Frame_Reset(&decoder);

    // An overflow without deposited bytes must also break a partial frame.
    assert(SE_Frame_DecodeByte(&decoder, FRAME_SOF, &output) == FRAME_PENDING);
    atomic_fetch_add_explicit(&loss, 1, memory_order_release);
    assert(!SE_Ring_Pop(&ring, &byte));
    current = atomic_load_explicit(&loss, memory_order_acquire);
    assert(current != seen);
    seen = current;
    SE_Ring_Discard(&ring);
    SE_Frame_Reset(&decoder);
    assert(SE_Frame_DecodeByte(&decoder, FRAME_ACK, &output) == FRAME_PENDING);
    assert(decoder.position == 0);

    // Model the next ISR publishing a complete ACK after the consumer discarded.
    const uint8_t ack[] = {FRAME_SOF, FRAME_ACK, 0, 42, 0};
    for (size_t i = 0; i < sizeof(ack); ++i) {
        assert(SE_Ring_PushFromISR(&ring, ack[i]));
        assert(SE_Ring_Pop(&ring, &byte));
        assert(atomic_load_explicit(&loss, memory_order_acquire) == seen);
        assert(SE_Frame_DecodeByte(&decoder, byte, &output) ==
               (i + 1 == sizeof(ack) ? FRAME_COMPLETE : FRAME_PENDING));
    }
    assert(output.type == FRAME_ACK && output.sequence == 42);
    assert(!SE_Ring_Pop(&ring, &byte));
}

/**
 * @brief Check valid encodings and fragmented decoding across the supported range.
 * @note EXECUTION CONTEXT: Host test runner.
 * @note CONCURRENCY: Uses local frame and parser storage.
 */
static void Si_Test_Frames(void)
{
    uint8_t wire[FRAME_MAX_WIRE_SIZE];
    frame_t output;
    frame_decoder_t decoder;
    SE_Frame_Reset(&decoder);
    assert(FRAME_DATA == 0x02 && FRAME_ACK == 0x03);
    for (unsigned type = FRAME_DATA; type <= FRAME_ACK; ++type) {
        for (unsigned length = 0; length <= FRAME_MAX_PAYLOAD; ++length) {
            frame_t frame = { .type = type, .sequence = 0xA5FF, .length = length };
            for (unsigned i = 0; i < length; ++i) {
                frame.payload[i] = (uint8_t)(FRAME_SOF + i);
            }
            size_t size = SE_Frame_Encode(&frame, wire, sizeof(wire));
            assert(size == FRAME_HEADER_SIZE + length);
            assert(wire[0] == FRAME_SOF && wire[1] == type && wire[2] == 0xA5 &&
                   wire[3] == 0xFF && wire[4] == length);
            assert(SE_Frame_Encode(&frame, wire, size - 1) == 0);
            for (size_t i = 0; i < size; ++i) {
                // Each call can be in a separate semaphore wakeup.
                assert(SE_Frame_DecodeByte(&decoder, wire[i], &output) ==
                       (i + 1 == size ? FRAME_COMPLETE : FRAME_PENDING));
            }
            assert(output.type == frame.type && output.sequence == frame.sequence &&
                   output.length == length && memcmp(frame.payload, output.payload, length) == 0);
        }
    }
    frame_t invalid = { .type = FRAME_DATA, .length = FRAME_MAX_PAYLOAD + 1 };
    assert(SE_Frame_Encode(&invalid, wire, sizeof(wire)) == 0);
    for (unsigned type = 0; type <= UINT8_MAX; ++type) {
        if (type == FRAME_DATA || type == FRAME_ACK) {
            continue;
        }
        invalid = (frame_t){ .type = type };
        assert(SE_Frame_Encode(&invalid, wire, sizeof(wire)) == 0);
        SE_Frame_Reset(&decoder);
        assert(SE_Frame_DecodeByte(&decoder, FRAME_SOF, &output) == FRAME_PENDING);
        assert(SE_Frame_DecodeByte(&decoder, type, &output) == FRAME_INVALID);
    }
}

/** Simulate three UART arrivals, with the second spanning a frame boundary. */
static void Si_Test_Fragments(void)
{
    const uint8_t first[] = {0xA5, 0x02, 0x12};
    const uint8_t second[] = {0x34, 1, 0x42, 0xA5, 0x03};
    const uint8_t third[] = {0x12, 0x34, 0};
    frame_decoder_t decoder;
    frame_t output;
    SE_Frame_Reset(&decoder);
    for (size_t i = 0; i < sizeof(first); ++i) {
        assert(SE_Frame_DecodeByte(&decoder, first[i], &output) == FRAME_PENDING);
    }
    for (size_t i = 0; i < sizeof(second); ++i) {
        assert(SE_Frame_DecodeByte(&decoder, second[i], &output) ==
               (i == 2 ? FRAME_COMPLETE : FRAME_PENDING));
    }
    assert(output.type == FRAME_DATA && output.sequence == 0x1234 &&
           output.length == 1 && output.payload[0] == 0x42);
    for (size_t i = 0; i < sizeof(third); ++i) {
        assert(SE_Frame_DecodeByte(&decoder, third[i], &output) ==
               (i + 1 == sizeof(third) ? FRAME_COMPLETE : FRAME_PENDING));
    }
    assert(output.type == FRAME_ACK && output.sequence == 0x1234 && output.length == 0);
}

/**
 * @brief Check parser recovery after invalid type or length fields.
 * @note EXECUTION CONTEXT: Host test runner.
 * @note CONCURRENCY: Uses a local decoder.
 */
static void Si_Test_Resync(void)
{
    frame_decoder_t decoder;
    frame_t output;
    SE_Frame_Reset(&decoder);
    const uint8_t bad[] = {0xFF, FRAME_SOF, FRAME_SOF, FRAME_DATA, 0, 0, 65,
                           FRAME_SOF, FRAME_DATA, 0, 0, FRAME_SOF, FRAME_ACK, 0, 42, 0};
    for (size_t i = 0; i < sizeof(bad); ++i) {
        frame_result_t expected = FRAME_PENDING;
        if (i == 2 || i == 6 || i == 11) {
            expected = FRAME_INVALID;
        } else if (i == sizeof(bad) - 1) {
            expected = FRAME_COMPLETE;
        }
        assert(SE_Frame_DecodeByte(&decoder, bad[i], &output) == expected);
    }
    assert(output.type == FRAME_ACK && output.sequence == 42 && output.length == 0);
}

/**
 * @brief Run the TP02 host test suite.
 * @return Zero when all assertions pass.
 * @note EXECUTION CONTEXT: Host process entry point.
 * @note CONCURRENCY: The runner joins the producer before reusing its storage.
 */
int main(void)
{
    Si_Test_Ring();
    Si_Test_ConcurrentRing();
    Si_Test_RingLossRecovery();
    Si_Test_Frames();
    Si_Test_Resync();
    Si_Test_Fragments();
    puts("TP02 host tests passed");
    return 0;
}
