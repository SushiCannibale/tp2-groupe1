# TP02 — FreeRTOS SMP and UART2

Use ESP-IDF v5.5.5 for the original ESP32, two ESP32-WROOM-32 boards and two USB data cables. The host tests require Bash and a C11 compiler with pthreads. The detailed assignment is on Moodle.

## Wiring

With power disconnected, connect each board’s GPIO25 (TX) to the other board’s GPIO26 (RX) and join both grounds. Use 3.3 V logic. Strap GPIO27 to 3V3 on UNIT A and to GND on UNIT B before reset.

## Starter code

The starter builds but stops at a startup check until you complete the five `TODO(student)` functions.

- [main/uart_irq.c](main/uart_irq.c) — `SE_UART2_Configure`, `Si_UART2_InstallInterrupt`, `SE_UART2_StartRx`
- [main/uart_service.c](main/uart_service.c) — `SE_UART_Start`, `SE_UART_CreateTxAndApplicationTasks`

## Build and test

Adjust the ESP-IDF installation path if necessary.

```sh
git clone https://github.com/emmanuelgarret/embedded-systems-freertos-uart.git
cd embedded-systems-freertos-uart
source ~/esp/esp-idf/export.sh
idf.py --version
tests/run_host_tests.sh
idf.py build
```

## Flash and monitor

Use the same firmware on both boards. Run the following in separate ESP-IDF terminals from the project directory, substituting the actual serial ports.

ESP-IDF documents `Ctrl+]` as the shortcut to exit the monitor. Your terminal may intercept this key combination. If the shortcut is unavailable, close the dedicated monitor terminal.

```sh
idf.py -p /dev/ttyUSB0 flash monitor
idf.py -p /dev/ttyUSB1 flash monitor
```
