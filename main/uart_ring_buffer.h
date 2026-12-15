/**
 * @file uart_ring_buffer.h
 * @brief Nonblocking single-producer, single-consumer ring in uart_ring_buffer.c.
 *
 * The UART2 ISR pushes bytes and the RX task consumes them on CPU1.
 * The ISR can interrupt the consumer. Atomic indices protect publication
 * and slot reuse while a separate binary semaphore wakes the RX task.
 */
#pragma once

#include <stdbool.h>
#include <stdatomic.h>
#include <stdint.h>

enum { UART_RING_CAPACITY = 512 }; /**< Usable byte slots, a power of two. */

/**
 * @brief Zero-initialized ring owned by the service's receive channel.
 *
 * Each side writes only its own counter and reads the other with acquire
 * ordering. Release stores publish a written byte or free a consumed slot.
 * Unsigned head minus tail gives occupancy across counter wraparound.
 */
typedef struct {
    _Atomic uint32_t head;             /**< ISR advances after writing a byte. */
    _Atomic uint32_t tail;             /**< RX advances after reading or discarding. */
    uint8_t bytes[UART_RING_CAPACITY]; /**< Slots indexed by the low counter bits. */
} uart_ring_buffer_t;

/**
 * @brief Publish one byte from the UART2 ISR without overwriting unread data.
 * @param[in,out] rb Shared receive ring.
 * @param byte Byte read from the hardware FIFO.
 * @return true on success, false if full. The ISR records the loss on failure.
 */
bool SE_Ring_PushFromISR(uart_ring_buffer_t *rb, uint8_t byte);

/**
 * @brief Take the oldest byte for the RX consumer's loss check.
 * @param[in,out] rb Shared receive ring.
 * @param[out] byte Destination written on success.
 * @return true if a byte was removed, false if the ring was empty.
 */
bool SE_Ring_Pop(uart_ring_buffer_t *rb, uint8_t *byte);

/**
 * @brief Let the consumer inspect the ring without removing bytes.
 * @param[in] rb Shared receive ring.
 * @return true if empty at the time of the check. The ISR can add bytes immediately.
 */
bool SE_Ring_IsEmpty(const uart_ring_buffer_t *rb);

/**
 * @brief Release buffered bytes during RX task loss recovery.
 * @param[in,out] rb Ring whose tail advances to the observed head.
 * Bytes published after that snapshot remain queued.
 */
void SE_Ring_Discard(uart_ring_buffer_t *rb);
