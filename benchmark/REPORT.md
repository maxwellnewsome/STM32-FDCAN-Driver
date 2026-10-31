# FDCAN driver metrics: yours vs ST HAL vs optimized

Board: NUCLEO-G474RE, SYSCLK = FDCAN clock = 80 MHz (your `Board_ClockInit`), flash 2 WS, ART I-cache on, prefetch off (reset default).
Bus: internal loopback, CAN FD + BRS, 500 kbit/s nominal / 2 Mbit/s data, TDC offset 31. HAL is configured to match exactly.
Toolchain: GCC 7.2.1, STM32CubeG4 HAL 1.6.3. All numbers were measured on the board, not estimated.

## How it was measured

| Metric | Method |
|---|---|
| Cycles per send / receive | DWT `CYCCNT` read right before and right after the single driver call. Frame/header prep is outside the window. 64 runs per length, **median** reported, DWT read overhead subtracted. SysTick IRQ masked during measurement. Every received frame checked (ID, length, payload, zero padding): **0 errors in every run.** |
| ISR latency | Send a frame with the NVIC line disabled, spin until `IR.RF0N` sets, timestamp, enable the NVIC line, then timestamp inside the ISR. "Frame ready" = frame is in application memory. |
| Flash / RAM | Linker map (`-Wl,-Map`), counting only the driver's own object file after `--gc-sections`, with an equivalent function set linked (init, send, read, error counters, protocol status). |
| GPIO | PA5 (D13) high during send, PA6 (D12) during read, PA7 (D11) during ISR. No logic analyzer was connected, so these pulses exist for you to check; DWT numbers are the source of truth (1 cycle = 12.5 ns, finer than a 24 MS/s analyzer). |

**HAL is given a small head start:** HAL makes the caller convert length↔DLC. That conversion is done outside HAL's timed window, while your driver does it inside its own call.

## 1. Send: cycles per `FDCAN_SendTxMessage` / `HAL_FDCAN_AddMessageToTxFifoQ`

**-Os** (PlatformIO release default)

| Payload (B) | Yours | ST HAL | Optimized | Opt vs yours |
|---:|---:|---:|---:|---:|
| 0 | **87** | 107 | 116 | +33% (slower) |
| 1 | 156 | 141 | **126** | −19% |
| 8 | 297 | 166 | **139** | −53% |
| 12 | 375 | 191 | **151** | −60% |
| 13 | 444 | 216 | **165** | −63% |
| 32 | 756 | 316 | **211** | −72% |
| 64 | 1326 | 516 | **307** | **−77% (4.3×)** |

**-O0** (your current `build_type = debug`)

| Payload (B) | Yours | ST HAL | Optimized |
|---:|---:|---:|---:|
| 0 | 266 | **261** | 268 |
| 8 | 1062 | 427 | **336** |
| 32 | 2876 | 925 | **538** |
| 64 | 5164 | 1589 | **810** (6.4×) |

## 2. Receive: cycles per `FDCAN_ReadRxMessage` / `HAL_FDCAN_GetRxMessage`

**-Os**

| Payload (B) | Yours | ST HAL | Optimized (poll) | Optimized (ISR mode, ring pop) |
|---:|---:|---:|---:|---:|
| 0 | **78** | 165 | 86 | 88 |
| 1 | **89** | 184 | 95 | 90 |
| 8 | 166 | 296 | 114 | **107** |
| 12 | 210 | 360 | 128 | **117** |
| 32 | 430 | 680 | 198 | **167** |
| 64 | 782 | 1192 | 310 | **247** |
| *FIFO empty* | **34** | 58 | 36 | 38 |

**-O0**

| Payload (B) | Yours | ST HAL | Optimized (poll) | Optimized (ISR) |
|---:|---:|---:|---:|---:|
| 0 | **184** | 327 | 239 | 226 |
| 8 | 496 | 631 | 313 | **296** |
| 32 | 1432 | 1543 | 535 | **506** |
| 64 | 2680 | 2759 | 831 | **786** |

**64-byte send + receive round trip (-Os):** yours 2108 cyc (26.4 µs), HAL 1708 (21.4 µs), optimized 617 (**7.7 µs**).

## 3. ISR latency (flag set → …)

Your driver has no ISR: it polls, so latency equals however often you call `FDCAN_ReadRxMessage`. HAL uses CubeMX's standard pattern: `FDCAN1_IT0_IRQHandler` → `HAL_FDCAN_IRQHandler` → `HAL_FDCAN_RxFifo0Callback` → `HAL_FDCAN_GetRxMessage`.

| -Os, cycles | ISR entry | **Frame in app memory** | ISR body | Total CPU per frame |
|---|---:|---:|---:|---:|
| HAL, 8 B | 27 | 473 | 565 | 616 |
| Optimized, 8 B | 37 | **195** | 157 | **226** |
| HAL, 64 B | 27 | 1425 | 1517 | 1568 |
| Optimized, 64 B | 37 | **349** | 311 | **380** |

| -O0, cycles | ISR entry | Frame in app memory | Total CPU |
|---|---:|---:|---:|
| HAL 8 B / 64 B | 55 / 55 | 970 / 3098 | 1198 / 3326 |
| Optimized 8 B / 64 B | 64 / 64 | **354 / 830** | **436 / 912** |

The entry figure for the optimized ISR includes its register-save prologue and the call into the trace hook. HAL's figure is stamped on the wrapper's very first instruction. Raw Cortex-M4 entry is 12 cycles for both.

**Burst test** (6 frames arrive while the main loop is busy for 5 ms):

| | Yours | HAL (polling) | Optimized (poll) | Optimized (ISR) |
|---|---|---|---|---|
| Frames received | 3 / 6 | 3 / 6 | 3 / 6 | **6 / 6** |

The G474's hardware Rx FIFO 0 has only 3 slots. Any polling driver loses frames once the main loop stalls for more than 3 frame times.

## 4. Init (one-time)

| cycles | Yours | ST HAL | Optimized |
|---|---:|---:|---:|
| -Os | 662 | 1737 | **476** |
| -O0 | 1399 | 5492 | **1127** |

## 5. Flash / RAM (driver object only)

| -Os, bytes | Yours | ST HAL | Optimized | Optimized + ISR | HAL + ISR |
|---|---:|---:|---:|---:|---:|
| .text | 1104 | 1176 | 988 | 1236 | 1766 |
| .rodata | 172 | 16 | 269 | 269 | 16 |
| .data | 32 | 0 | 0 | 0 | 0 |
| **Flash total** | 1308 | **1192** | 1257 | 1505 | 1782 |
| **Driver RAM** | 33 | 0 (+100 B handle, +76 B headers kept by your app) | **1** | 589 (576 B ring) | 0 (+176 B app) |

At -O0: yours 2592 B, HAL 2284, optimized 2389, optimized+ISR 2749, HAL+ISR 3546.

Your driver is not smaller in flash than the equivalent HAL subset. The HAL's `assert_param` checks compile to nothing (`USE_FULL_ASSERT` off), and `--gc-sections` strips every HAL function you don't call. Your extra bytes come from parameter validation in `FDCAN_Time_Init` (388 B) and the error-name strings (124 B), both of which are deliberate. Your driver is "lighter" in API size, RAM (no handle) and speed, not in flash bytes.

## 6. What was changed (lib/fdcan_driver_opt) and why

API, functions, structs and behaviour are the same, and your Unity suite passes 9/9 on all three builds (original, optimized, optimized+ISR). Every edit carries an `OPT:` comment. One new public function was added: `FDCAN_GetRxOverflowCount`.

1. **Word-wide payload copy (biggest win).** Message RAM sits on APB, so every access is a bus transaction. The original read RX one byte at a time (64 bus reads for 64 B). It also built each TX word through a nested byte loop with a `need_padding` flag. Both now move 32-bit words, using CMSIS `__UNALIGNED_UINT32_READ/WRITE` because `Fdcan_Frame_t.data` sits at offset 9. The tail word is masked and zero padding is written up to the DLC length, so exactly the same bytes reach message RAM as before.
2. **Length→DLC lookup:** a 65-byte table instead of a loop of up to 16 iterations.
3. **Status registers read once:** `TXFQS` and `RXF0S` were each read twice per call.
4. **Init register writes collapsed:** `NBTP` and `DBTP` are written once each instead of 8–9 read-modify-writes, and `CCCR` mode/feature bits are built in a local and written once. Init is 28% faster.
5. **`default_time_config` is `const`:** it moved from `.data` (flash + 32 B RAM) to flash only.
6. **Optional RX interrupt** (`-DFDCAN_RX_USE_ISR`): `FDCAN1_IT0_IRQHandler` drains the hardware FIFO into an 8-slot ring of raw, word-aligned message-RAM elements. `FDCAN_ReadRxMessage` decodes from SRAM instead of APB. This fixes the 3-slot overflow and removes polling. Off by default, so default behaviour stays polling.

**One finding from your original code:** I first merged `CCCR |= CCE` and `CCCR |= FDOE` into one write. It broke every frame over 8 bytes: `FDOE` is only writable once `CCE` is already 1, so the controller stayed in classic CAN. Your two separate writes are required, and the optimized copy keeps them with a comment saying why.

**Where the optimized version is slower:**
- Zero-length send at -Os: +29 cycles. Roughly half of that is flash fetch (with prefetch on, the gap is 13 cycles); the rest is table/padding setup. From 1 byte up it is faster.
- -O0 read of 0–1 bytes: +55 cycles, because the shared copy helper isn't inlined at -O0.
- Flash: the 65-byte DLC table and the ISR code. The ISR ring costs 576 B RAM; change `FDCAN_RX_RING_SIZE` to adjust it.

## 7. Recommendations (not applied, your code)

- **Build release (-Os) for anything real.** Your own driver's 64-byte send is 3.9× faster at -Os than at the -O0 your `build_type = debug` produces.
- **Turn on flash prefetch** (`FLASH->ACR |= FLASH_ACR_PRFTEN` in `Board_ClockInit`). It's free and cut 5–12 cycles per call in a diagnostic run.
- **`efc = 1`:** every send stores a Tx event, but nothing reads the Tx Event FIFO, so it fills after 3 frames and sets `TEFL`. It's harmless, but either set `efc = 0` or read the events. The optimized copy keeps `efc = 1` so behaviour doesn't change.
- **Use ISR mode** if the main loop can ever stall for more than about 3 frame times.

## Reproduce

```
cd benchmark
~/.platformio/penv/Scripts/python.exe run_bench.py        # all 10 builds, results/ *.txt
~/.platformio/penv/Scripts/python.exe size_report.py      # flash/RAM table
~/.platformio/penv/Scripts/pio.exe test -e test_mine -e test_opt -e test_optisr   # your Unity suite on each driver
```

To use the optimized driver in the main project, include `fdcan_driver_opt.h` instead of `fdcan_driver.h`. PlatformIO then links only that one. For interrupt RX, add `-DFDCAN_RX_USE_ISR` to `build_flags`.
