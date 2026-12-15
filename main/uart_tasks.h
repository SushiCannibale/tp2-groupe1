/**
 * @file uart_tasks.h
 * @brief Private startup interface shared by uart_service.c and the CPU1 tasks.
 *
 * uart_rx_task.c moves bytes from the ISR ring into decoded RX queue items.
 * uart_tx_task.c encodes TX queue items and feeds the UART2 FIFO.
 */
#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "uart_irq.h"

/**
 * @brief Persistent TX arguments initialized by the UART service.
 * Only TX accesses its diagnostic counters.
 */
typedef struct {
    QueueHandle_t queue;        /**< Application produces frames, TX consumes them. */
    uint32_t tx_frames;         /**< Complete frames written to the FIFO. */
    uint32_t tx_bytes;          /**< Bytes written to the FIFO. */
    uint32_t tx_errors;         /**< Encoding or FIFO write failures. */
} uart_tx_task_args_t;

/**
 * @brief Persistent RX arguments initialized by the UART service.
 * Only RX accesses its diagnostic counters.
 * The channel remains shared with the ISR throughout reception.
 */
typedef struct {
    QueueHandle_t queue;              /**< RX produces frames, application consumes them. */
    uart_rx_channel_t *channel;       /**< ISR ring, binary semaphore and loss counters. */
    uint32_t rx_frames;               /**< Complete frames decoded before enqueueing. */
    uint32_t invalid_frames;          /**< Invalid type or length fields. */
    uint32_t rx_queue_errors;         /**< Frames dropped when the RX queue was full. */
} uart_rx_task_args_t;

/**
 * @brief Run the CPU1 transmitter created by the UART service.
 *
 * FreeRTOS starts this task to wait indefinitely for TX queue items.
 * It encodes each frame and delays one tick if the whole frame cannot fit yet.
 * @param arg Pointer to the service's uart_tx_task_args_t.
 */
void Sa_UART_TxTask(void *arg);

/**
 * @brief Run the CPU1 receiver created by SE_UART_Start().
 *
 * FreeRTOS starts this task to enable interrupts and finish startup.
 * It waits indefinitely on the binary semaphore, drains the ring and
 * queues decoded frames without waiting for RX queue space.
 * @param arg Pointer to the service's uart_rx_task_args_t.
 */
void Sa_UART_RxTask(void *arg);

/**
 * @brief Create TX on CPU1 and the application on CPU0.
 * The RX task calls this service routine once after enabling UART2 reception.
 * It returns without waiting for either task to finish.
 */
void SE_UART_CreateTxAndApplicationTasks(void);
