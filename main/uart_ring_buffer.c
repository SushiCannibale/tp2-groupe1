/**
 * @file uart_ring_buffer.c
 * @brief Single-producer, single-consumer byte transport between the UART2 ISR and the RX task.
 *
 * Manage atomic index publication and discard buffered bytes on a receive discontinuity.
 */

#include "uart_ring_buffer.h"

_Static_assert(__atomic_always_lock_free(sizeof(uint32_t), 0),
               "The ISR requires lock-free 32-bit atomics");
_Static_assert((UART_RING_CAPACITY & (UART_RING_CAPACITY - 1)) == 0,
               "Ring size must be a power of two");

// Only the ISR writes head, and only the RX task writes tail. Release publishes
// a byte or releases a slot. Acquire observes that publication before access.
// Unsigned subtraction remains valid across wrap because occupancy is bounded.
/**
 * @brief Publish one byte unless the SPSC ring is full.
 * @param rb Shared ring.
 * @param byte Value to publish.
 * @return True if stored, false if the ring is full.
 * @note EXECUTION CONTEXT: UART2 level 1 ISR on CPU1.
 * @note SCHEDULING: Runs without a FreeRTOS scheduling operation.
 * @note CONCURRENCY: Only the producer changes head. Acquire observes released slots. Release publishes the byte.
 */
bool SE_Ring_PushFromISR(uart_ring_buffer_t *rb, uint8_t byte)
{
    uint32_t head = atomic_load_explicit(&rb->head, memory_order_relaxed);
    uint32_t tail = atomic_load_explicit(&rb->tail, memory_order_acquire);
    if (head - tail == UART_RING_CAPACITY) {
        return false;
    }
    rb->bytes[head & (UART_RING_CAPACITY - 1)] = byte;
    atomic_store_explicit(&rb->head, head + 1, memory_order_release);
    return true;
}

/**
 * @brief Read one available byte and release its slot.
 * @param rb Shared ring.
 * @param byte Destination for a retrieved byte.
 * @return True when a byte was retrieved.
 * @note EXECUTION CONTEXT: RX consumer on CPU1, or its host-test equivalent.
 * @note SCHEDULING: Runs without a FreeRTOS scheduling operation.
 * @note CONCURRENCY: Only the consumer changes tail. Acquire observes published bytes. Release allows slot reuse.
 */
bool SE_Ring_Pop(uart_ring_buffer_t *rb, uint8_t *byte)
{
    uint32_t tail = atomic_load_explicit(&rb->tail, memory_order_relaxed);
    uint32_t head = atomic_load_explicit(&rb->head, memory_order_acquire);
    if (head == tail) {
        return false;
    }
    *byte = rb->bytes[tail & (UART_RING_CAPACITY - 1)];
    atomic_store_explicit(&rb->tail, tail + 1, memory_order_release);
    return true;
}

/**
 * @brief Test whether the consumer sees any published bytes.
 * @param rb Shared ring.
 * @return True when the observed head equals the consumer tail.
 * @note EXECUTION CONTEXT: Ring consumer.
 * @note SCHEDULING: Runs without a FreeRTOS scheduling operation.
 * @note CONCURRENCY: An interrupt can publish a byte immediately after the snapshot.
 */
bool SE_Ring_IsEmpty(const uart_ring_buffer_t *rb)
{
    return atomic_load_explicit(&rb->tail, memory_order_relaxed) ==
           atomic_load_explicit(&rb->head, memory_order_acquire);
}

/**
 * @brief Release all slots up to the observed producer head.
 * @param rb Shared ring.
 * @note EXECUTION CONTEXT: RX consumer on CPU1.
 * @note SCHEDULING: Runs without a FreeRTOS scheduling operation.
 * @note CONCURRENCY: Writes only tail. An ISR publication after the head snapshot remains queued.
 */
void SE_Ring_Discard(uart_ring_buffer_t *rb)
{
    uint32_t head = atomic_load_explicit(&rb->head, memory_order_acquire);
    atomic_store_explicit(&rb->tail, head, memory_order_release);
}
