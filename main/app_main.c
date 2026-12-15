/**
 * @file app_main.c
 * @brief Firmware entry point and system execution map.
 *
 * Check the SMP configuration and delegate startup to the UART service.
 */

// ============================================================================
// TP02 - FreeRTOS SMP UART COMMUNICATION SERVICE
// ============================================================================
//
// SINGLE UNIT EXECUTION SEQUENCE
//
// CPU0 - APPLICATION        SHARED SRAM             CPU1 - UART SERVICE
// ---------------------------------------------------------------------------
//
// APPLICATION TX PATH
//
// Application Task
//       |
//       | Create request
//       |
//       | xQueueSend(tx_queue)
//       v
//    TX QUEUE  ----------------------------------> UART TX Task
//       |                                               |
//       | Waiting TX task may become READY               |
//       |                                               |
//       +---- FreeRTOS may request CPU1 rescheduling ----+
//                    (IPI if required)                  |
//                                                       |
//                                              xQueueReceive()
//                                                       |
//                                              Encode UART frame
//                                                       |
//                                              Write UART2 TX FIFO
//                                                       |
//                                                       v
//                                                   UART2 TX
//                                                       |
//                                                       v
//                                                Physical UART link
//
//
// APPLICATION RX PATH
//
//                                                Physical UART link
//                                                       |
//                                                       v
//                                                   UART2 RX FIFO
//                                                       |
//                                                       | IRQ
//                                                       v
//                                                  UART2 ISR
//                                                       |
//                                              Read interrupt status
//                                                       |
//                                              Read RX FIFO bytes
//                                                       |
//                                                       v
//                                               RX SW RING BUFFER
//                                                       |
//                                              Clear UART IRQ flag
//                                                       |
//                                              xSemaphoreGiveFromISR()
//                                                       |
//                                                       v
//                                               BINARY SEMAPHORE
//                                                       |
//                                              Waiting RX task may become READY
//                                                       |
//                                              portYIELD_FROM_ISR()
//                                               (if required)
//                                                       |
//                                                       v
//                                                 UART RX Task
//                                                       |
//                                              xSemaphoreTake() returns
//                                                       |
//                                              Read SW Ring Buffer
//                                                       |
//                                              Decode UART frame
//                                                       |
//                                                       v
//    RX QUEUE  <----------------------------------------+
//       |
//       | Waiting application may become READY
//       |
//       +---- FreeRTOS may request CPU0 rescheduling
//                    (cross-core IPI if required)
//       |
//       v
// Application Task
//       |
//       | xQueueReceive() returns
//       |
//       | Process received frame
//       |
//       v
// Application continues
//
//
// NOTES:
// - FreeRTOS is a single SMP kernel shared by CPU0 and CPU1.
// - Tasks are pinned to specific CPU cores.
// - Queues transfer complete messages between CPU cores.
// - The RX ring buffer transfers raw bytes from ISR to RX task.
// - The binary semaphore signals available RX bytes or a receive discontinuity.
// - The semaphore does NOT protect the ring buffer.
// - An IPI is only required when a remote scheduling decision is needed.
// - UART interrupts and FreeRTOS task priorities are independent concepts.
// - READY makes a task eligible to run. The scheduler decides when it runs.
// - Context switching may occur before the next FreeRTOS tick.
// - The UART interrupt handler is C code registered through ESP-IDF.
// - Low-level Xtensa interrupt entry and context save are handled by ESP-IDF.
// ============================================================================

#include "freertos/FreeRTOS.h"
#include "uart_service.h"

_Static_assert(configNUMBER_OF_CORES == 2, "TP02 requires two cores");
_Static_assert(configUSE_PREEMPTION == 1, "TP02 requires preemption");
_Static_assert(configUSE_TIME_SLICING == 1, "TP02 requires time slicing");
_Static_assert(configTICK_RATE_HZ == 100, "TP02 requires a 100 Hz tick");

/**
 * @brief Start the TP02 UART service from the ESP-IDF entry point.
 * @note EXECUTION CONTEXT: ESP-IDF main task on CPU0 with the project configuration.
 * @note SCHEDULING: UART startup creates the RX task, which may become READY on CPU1.
 * @note CONCURRENCY: The service initializes its queues and arguments before publishing them to RX.
 */
void app_main(void)
{
    SE_UART_Start();
}
