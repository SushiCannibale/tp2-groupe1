/**
 * @file uart_irq.h
 * @brief UART2 hardware and interrupt interface implemented in uart_irq.c.
 *
 * The UART service configures the peripheral. The RX task installs the
 * custom level 1 ISR on CPU1. The ISR drains the FIFO into the ring and
 * signals a binary semaphore when bytes arrive or data is lost.
 */
#pragma once

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "uart_ring_buffer.h"

/**
 * @brief Receive channel allocated by the service for the lifetime of UART2.
 *
 * The ISR produces bytes, gives the semaphore and publishes loss_generation.
 * RX takes the semaphore, drains the ring and checks for loss. Multiple
 * interrupts can share one wake-up. Only the ISR accesses the diagnostic counts.
 */
typedef struct {
    uart_ring_buffer_t ring;             /**< Single ISR producer and single RX consumer. */
    SemaphoreHandle_t rx_event;          /**< Binary signal that RX has work to do. */
    uint32_t fifo_overflows;             /**< Observed hardware overflow events. */
    uint32_t ring_dropped_bytes;         /**< Bytes rejected when the ring was full. */
    _Atomic uint32_t loss_generation;    /**< Advances once per ISR reporting either loss. */
} uart_rx_channel_t;

/**
 * @brief Set UART2 baud rate, 8N1 format and pins with flow control disabled.
 *
 * SE_UART_Start() calls this in task context before creating RX.
 * Interrupts remain disabled until SE_UART2_StartRx().
 * @return ESP_OK on success or an ESP-IDF configuration error.
 */
esp_err_t SE_UART2_Configure(void);

/**
 * @brief Install the ISR, reset the RX FIFO and enable threshold, timeout and overflow interrupts.
 *
 * Called once by the CPU1 RX task so interrupt allocation occurs on its core.
 * Returns without waiting for input.
 * @param[in,out] channel Persistent ISR context with an initialized ring and semaphore.
 * @return ESP_OK on success or an interrupt allocation or core affinity error.
 */
esp_err_t SE_UART2_StartRx(uart_rx_channel_t *channel);
