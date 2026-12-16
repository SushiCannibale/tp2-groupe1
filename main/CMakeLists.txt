idf_component_register(
    SRCS "app_main.c" "application_task.c" "uart_tx_task.c" "uart_rx_task.c" "uart_service.c" "uart_irq.c"
         "uart_ring_buffer.c" "protocol.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio esp_driver_uart esp_hw_support esp_timer hal soc
)
