# STM32 FDCAN Driver

A register-level CAN FD driver in C for the **STM32G474** (NUCLEO-G474RE), written from the
reference manual without ST's HAL. The repo also has a Unity unit test suite that runs on the
board, pytest hardware-in-the-loop tests, and a cycle-accurate benchmark against ST's HAL.

## Results

All results were measured on the board with the DWT cycle counter. Each number is the median of
64 runs, with timer overhead subtracted. Every frame was checked, and there were 0 data errors.

| 64-byte payload | My driver | ST HAL | Speed-up |
|---|---:|---:|---:|
| Send | 298 cycles | 519 cycles | **1.74×** |
| Receive | 286 cycles | 1,261 cycles | **4.41×** |

Switching the payload copy from bytes to 32-bit words made 64-byte sends 4.5× faster and
receives 2.7× faster than the first version of the driver.

## Features

- **CAN FD with bit-rate switching:** 500 kbit/s arbitration and 2 Mbit/s data from an 80 MHz
  FDCAN clock. Timing is set through `Fdcan_Time_Config_t`, with defaults from
  `FDCAN_TIME_CONFIG_DEFAULT()`.
- **Message RAM and FIFOs:** writes the TX FIFO and reads RX FIFO 0 directly from SRAMCAN. The
  driver handles all 16 valid FD lengths, converts between length and DLC, and zero-pads up to
  the next DLC size.
- **Standard and extended IDs** (11-bit and 29-bit).
- **Modes:** normal, restricted, bus monitoring, and internal and external loopback. The RX FIFO
  can block or overwrite when full.
- **Interrupt-driven receive:** `FDCAN1_IT0_IRQHandler` drains the hardware's 3-frame RX FIFO
  into a lock-free single-producer, single-consumer ring buffer in RAM. Its size is set at
  compile time with `FDCAN_RX_RING_SIZE` and must be a power of 2. Dropped frames are counted
  by `FDCAN_GetRxOverflowCount()`.
- **Diagnostics:** TX and RX error counters, error-passive and bus-off flags, and decoding of
  the last error code.

```c
Fdcan_Config_t cfg = {
    .fdcan_mode         = FDCAN_MODE_NORMAL,
    .fdcan_rx_fifo_mode = FDCAN_FIFO_MODE_BLOCKING,
    .fdcan_time_config  = NULL,              // NULL = 500k / 2M defaults
};
FDCAN_Init(&cfg);

Fdcan_Frame_t tx = { .id = 0x123, .len = 64 };
memcpy(tx.data, payload, 64);
FDCAN_SendTxMessage(&tx);

Fdcan_Frame_t rx;
if (FDCAN_ReadRxMessage(&rx) == FDCAN_OK) { /* rx.id, rx.len, rx.data */ }
```

## Board bring-up (`lib/board/`)

The board setup is register-level too: it configures the PLL from the Nucleo's 24 MHz HSE,
sets up SysTick, the FDCAN1 pins, and an LPUART1 debug port at 115200 baud.

While bringing the board up, the debug UART printed garbage. A logic analyzer measured
2.878 µs per bit, which works out to about 347 kbit/s instead of 115.2 kbit/s. That 3× error
traced back to the clock configuration. After the fix, the same measurement read 8.625 µs per
bit, which decodes cleanly.

## Repo layout

```
lib/fdcan_driver/        the driver
lib/board/               clock, SysTick, pins, debug UART
src/main.c               benchmark: my driver vs HAL in internal loopback, printed over UART
src/hal_adapter.c        the same send/receive done with ST HAL, for comparison
test/test_fdcan/         Unity tests that run on the Nucleo (pio test)
test_fdcan_python/       pytest + python-can hardware-in-the-loop tests over a USB-CAN adapter
benchmark/               earlier study: send/receive/ISR latency/code size across -Os and -O0
```

## Build, test, benchmark

Uses [PlatformIO](https://platformio.org/) with the `nucleo_g474re` environment.

```sh
pio run -t upload          # flash the HAL comparison benchmark and read results at 115200 baud
pio test -e nucleo_g474re  # Unity tests on the board
```

The hardware-in-the-loop tests need firmware that echoes every frame it receives (see the
commented echo loop at the end of `src/main.c`), plus a USB-CAN FD adapter in slcan mode. Set
`CAN_PORT` and `UART_PORT` in `test_fdcan_python/configtest.py`, then run:

```sh
pip install pytest python-can pyserial
pytest test_fdcan_python
```

- `test_echo.py`: every FD length, with standard and extended IDs.
- `test_stress.py`: 10,000 random frames, then a 100-frame burst that checks ordering.
