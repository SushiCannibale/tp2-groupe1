/**
 * @file uart_tx_task.c
 * @brief CPU1 UART transmit task.
 *
 * Read outgoing frames, encode them, and pace writes to the UART2 TX FIFO.
 */

#include "uart_tasks.h"

#include "esp_log.h"
#include "hal/uart_ll.h"
#include "protocol.h"

_Static_assert(FRAME_MAX_WIRE_SIZE <= UART_LL_FIFO_DEF_LEN,
               "Maximum frame must fit in the UART2 TX FIFO");

static const char *const TAG = "UART service";

/**
 * @brief Write a complete UART frame into the hardware TX FIFO.
 *
 * @param[in,out] state TX task state with the transmitted byte count.
 * @param[in] wire Encoded frame bytes.
 * @param length Number of bytes, from 1 through FRAME_MAX_WIRE_SIZE.
 * @return True after writing the entire frame, false on invalid size or timeout.
 * @note EXECUTION CONTEXT: UART TX task on CPU1, the sole FIFO writer.
 * @note Wait for enough free slots for the whole frame. The 100 ms tick
 * timeout is checked only while space is insufficient. A late wakeup can
 * still lead to a write, so this does not guarantee a wall-clock WCET.
 */
static bool Si_UART_WriteFifo(uart_tx_task_args_t *state,
                             const uint8_t *wire, size_t length)
{
    if (length == 0 || length > FRAME_MAX_WIRE_SIZE) {
        return false;
    }

    const TickType_t timeout = pdMS_TO_TICKS(100);
    const TickType_t start = xTaskGetTickCount();

    while (uart_ll_get_txfifo_len(&UART2) < length) {
        if ((TickType_t)(xTaskGetTickCount() - start) >= timeout) {
            return false;
        }

        /*
         * @SCHED_EVENT: FreeRTOS tick rate is 100 Hz (1 tick = 10 ms).
         * If insufficient FIFO space is available, TX blocks until
         * the next tick (approximately 0–10 ms of blocking).
         * The task then becomes READY. Actual execution depends
         * on scheduler interference.
         */
        vTaskDelay(1);
    }

    uart_ll_write_txfifo(&UART2, wire, length);
    state->tx_bytes += length;
    return true;
}

/**
 * @brief Serialize queued frames and feed the hardware TX FIFO.
 * @param arg Pointer to the service-owned TX task arguments.
 * @note EXECUTION CONTEXT: CPU1 at priority 5.
 * @note SCHEDULING: Blocks on the TX queue or delays one tick for FIFO space. A dequeue can wake a waiting CPU0 producer.
 * @note CONCURRENCY: This task is the sole FIFO writer.
 */
void Sa_UART_TxTask(void *arg)
{
    uart_tx_task_args_t *state = arg;
    ESP_LOGI(TAG, "UART TX task on CPU%d, priority %u", xPortGetCoreID(),
             (unsigned)uxTaskPriorityGet(NULL));
    for (;;) {
        frame_t frame;
        // @SCHED_EVENT: May block TX on an empty queue, or free room for a waiting sender.
        // @SCHED_EVENT: FreeRTOS may request a yield on CPU0 if the sender becomes READY.
        if (xQueueReceive(state->queue, &frame, portMAX_DELAY) == pdPASS) {
            uint8_t wire[FRAME_MAX_WIRE_SIZE];
            size_t length = SE_Frame_Encode(&frame, wire, sizeof(wire));
            if (length && Si_UART_WriteFifo(state, wire, length)) {
                state->tx_frames++;
            } else {
                state->tx_errors++;
                ESP_LOGE(TAG, "TX failed for sequence %u", (unsigned)frame.sequence);
            }
        }
    }
}
