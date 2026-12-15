/**
 * @file uart_service.h
 * @brief Public task-context API implemented by uart_service.c.
 *
 * app_main starts the service. The CPU0 application sends complete frames
 * to the CPU1 TX task through the TX queue and receives decoded frames
 * from the CPU1 RX task through the RX queue.
 */
#pragma once

#include "freertos/FreeRTOS.h"
#include "protocol.h"

/**
 * @brief Configure UART2, create both queues and the binary semaphore, then start RX.
 *
 * Called once by app_main in task context. RX completes startup on CPU1.
 * This call does not wait for a frame or for the peer to start.
 */
void SE_UART_Start(void);

/**
 * @brief Copy a frame from the CPU0 application into the TX queue.
 *
 * The CPU1 TX task encodes and writes the frame later. A successful return
 * confirms queue acceptance only. A full queue can block the caller.
 *
 * @param[in] frame Complete frame to copy.
 * @param wait Maximum wait for space in RTOS ticks. Zero returns immediately.
 * @return true if queued, false if no space became available in time.
 */
bool SE_UART_Send(const frame_t *frame, TickType_t wait);

/**
 * @brief Take the next frame decoded by the CPU1 RX task.
 *
 * The CPU0 application can block on an empty RX queue. UNIT A uses a
 * finite timeout and UNIT B waits indefinitely with portMAX_DELAY.
 *
 * @param[out] frame Destination for the dequeued copy on success.
 * @param wait Maximum wait in RTOS ticks. Zero polls the queue.
 * @return true if a frame was copied, false if the wait expired.
 */
bool SE_UART_Receive(frame_t *frame, TickType_t wait);
