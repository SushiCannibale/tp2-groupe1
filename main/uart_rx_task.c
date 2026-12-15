/**
 * @file uart_rx_task.c
 * @brief CPU1 UART receive task.
 *
 * Start the UART2 receive interrupt, consume ring bytes, and deliver decoded frames to the RX queue.
 */

#include "uart_tasks.h"

#include <stdatomic.h>

#include "esp_log.h"
#include "protocol.h"

static const char *const TAG = "UART service";

/**
 * @brief Start the UART interrupt and turn incoming bytes into queued frames.
 * @param arg Pointer to the service-owned RX task arguments.
 * @note EXECUTION CONTEXT: CPU1 at priority 6.
 * @note SCHEDULING: Blocks on the binary semaphore when drained. Publishing a frame can make Application READY on CPU0.
 * @note CONCURRENCY: The ISR owns the ring head. RX owns the tail and decoder. A full RX queue causes a counted drop.
 */
void Sa_UART_RxTask(void *arg)
{
    uart_rx_task_args_t *state = arg;
    uart_rx_channel_t *channel = state->channel;
    ESP_LOGI(TAG, "UART RX task on CPU%d, priority %u", xPortGetCoreID(),
             (unsigned)uxTaskPriorityGet(NULL));
    ESP_ERROR_CHECK(SE_UART2_StartRx(channel));

    SE_UART_CreateTxAndApplicationTasks();

    frame_decoder_t decoder;
    SE_Frame_Reset(&decoder);
    uint32_t generation = 0;
    for (;;) {
        // @SCHED_EVENT: RX may block if no ISR notification is pending.
        if (xSemaphoreTake(channel->rx_event, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        for (;;) {
            uint8_t byte;
            bool available = SE_Ring_Pop(&channel->ring, &byte);
            // Check after popping, even on empty, before decoding any byte.
            uint32_t current = atomic_load_explicit(&channel->loss_generation,
                                                    memory_order_acquire);
            if (current != generation) {
                // Remember only this loss. A loss during discard is seen next time.
                generation = current;
                SE_Ring_Discard(&channel->ring);
                SE_Frame_Reset(&decoder);
                continue;
            }
            if (!available) {
                break;
            }
            frame_t frame;
            frame_result_t result = SE_Frame_DecodeByte(&decoder, byte, &frame);
            if (result == FRAME_INVALID) {
                state->invalid_frames++;
            } else if (result == FRAME_COMPLETE) {
                state->rx_frames++;
                // @SCHED_EVENT: May make Application READY and request a yield on CPU0.
                if (xQueueSend(state->queue, &frame, 0) != pdPASS) {
                    state->rx_queue_errors++;
                }
            }
        }
    }
}
