# LoRa link: STM32F103 + SX1278

![build](https://github.com/Stavyansh/LoRa-low-latency-communication-link/actions/workflows/build.yml/badge.svg)

A bidirectional LoRa link between two STM32F103 (Blue Pill) boards with Ai-Thinker RA-02 (SX1278) radios at 433 MHz. A master sends a packet, a slave answers straight away, and the pair repeat that cycle as fast as the radio allows. LoRa radios are half-duplex, so this request-reply loop is how the link carries data both ways. It was built for rover control and telemetry on Team Vyadh.

The firmware went through three stages, one folder each:

| Folder | What it is | Radio settings |
|---|---|---|
| [`v0-unidirectional-test`](v0-unidirectional-test) | First bring-up: one board only transmits, one only receives | SF7, 125 kHz, preamble 8, 17 dBm |
| [`v1-bidirectional`](v1-bidirectional) | Master sends a 38-byte controller packet, slave replies with 3 bytes (`0xA1` + a 16-bit RPM value) | SF7, 125 kHz, preamble 8, 14 dBm |
| [`v2-bidirectional`](v2-bidirectional) | **Current version.** 128-byte packets both ways, interrupt-driven receive, faster radio settings. [Full write-up](v2-bidirectional/README.md) | SF7, **500 kHz**, preamble 6, 14 dBm |

Each folder holds a master and a slave STM32CubeIDE project.

## How v2 works

```
MASTER  TX 128 B  ──────►  SLAVE  (waiting in RX, DIO0 interrupt fires)
MASTER  RX (≤ 200 ms) ◄──  SLAVE  TX 128 B, then back to RX
repeat
```

- The SX1278 raises **DIO0** when a packet arrives. That pin is an EXTI interrupt on the STM32, so neither side polls the radio over SPI while waiting.
- The master's packet is bytes `00 01 … 7F`. The slave replies with `FF FE … 80`, which makes it easy to tell the two directions apart in a capture.
- The master gives up on a reply after 200 ms and prints `MASTER RX TIMEOUT`, then sends again.
- Both sides log every packet over UART at 115200 baud.

## Timing (calculated, not yet measured)

Time on air from the SX1278 formula for the v2 settings (SF7, 500 kHz, CR 4/5, 6-symbol preamble, explicit header, CRC on):

| Payload | Time on air |
|---|---|
| 16 B | 12.4 ms |
| 32 B | 17.5 ms |
| 64 B | 29.0 ms |
| 128 B (v2) | 53.3 ms |

A v2 round trip is two 128-byte packets, so it spends about **107 ms** on air before SPI, UART logging and RX/TX switching are added. The settings that make it fast: 500 kHz bandwidth makes each symbol 4× shorter than the 125 kHz used in v0 and v1, SF7 is the lowest spreading factor that works with an explicit header, and the preamble is cut from 8 symbols to 6. Shrinking the packet does the most, though: a 16-byte control frame would take about a quarter of the time.

Round-trip latency, packet loss and range have not been measured on the bench yet.

## Hardware

| Part | Notes |
|---|---|
| STM32F103C8T6 Blue Pill | 72 MHz system clock |
| Ai-Thinker RA-02 (SX1278) | 433 MHz LoRa module on SPI1 |

Wiring (the same on master and slave):

| STM32 pin | RA-02 / function |
|---|---|
| PA5 | SPI1 SCK |
| PA6 | SPI1 MISO |
| PA7 | SPI1 MOSI |
| PB0 | NSS (chip select) |
| PB1 | RESET |
| PB10 | DIO0 (EXTI interrupt) |
| PA9 / PA10 | USART1 TX / RX, 115200 baud debug log |
| PA13 / PA14 | SWD |

SPI1 runs at 1.125 Mbit/s (72 MHz / 64).

### Custom PCBs

The firmware runs on Blue Pills wired to RA-02 modules. Two of my PCBs put this kind of link on a single board. Their schematics, layouts and notes are in [PCB-Design](https://github.com/Stavyansh/PCB-Design).

| Raven: Blue Pill LoRa carrier | Vayu V1.0: LoRa + STM32F103 dev board |
|---|---|
| <img src="docs/img/raven.jpg" width="320"/> | <img src="docs/img/vayu.jpg" width="320"/> |
| Blue Pill socket + RA-02 (SX1278, 433 MHz) on SPI, with inline CAN passthrough and an eFuse-protected 5 V input. Same radio module as this firmware, also on SPI1. [Board page](https://github.com/Stavyansh/PCB-Design/tree/master/lora-telemetry-board) | STM32F103 and RFM95W on one 4-layer board, with an SMA antenna connector, USB-C, CAN and a separate LoRa supply rail. Fabricated and partly assembled. It uses an 868 MHz RFM95W, so this 433 MHz firmware has not been ported to it yet. [Board page](https://github.com/Stavyansh/PCB-Design/tree/master/stm32-lora-devboard) |

## Radio settings (v2)

| Parameter | Value |
|---|---|
| Frequency | 433 MHz |
| Spreading factor | SF7 |
| Bandwidth | 500 kHz |
| Coding rate | 4/5 |
| TX power | 14 dBm |
| Preamble | 6 symbols |
| Sync word | `0xF3` |
| CRC | on |

Both nodes must use identical settings.

## Build and flash

**STM32CubeIDE:**

1. Open STM32CubeIDE and pick **File → Import → Existing Projects into Workspace**.
2. Select `v2-bidirectional`; both `Lora_Master2` and `LoRa_slave2` will be listed.
3. Build each project and flash one board as master and one as slave with an ST-Link on SWD.
4. Open a serial terminal at 115200 baud on each board's USART1. The master prints `MASTER BOOT` and then, per successful round trip, a `MASTER RX 128 bytes` line followed by a stats line (round-trip time in ms, OK / timeout / payload-mismatch counts, dropped log messages). The slave prints `SLAVE RX 128 bytes` and its own counters.

**Command line (no IDE):** each v2 project has a plain `Makefile` that mirrors the CubeIDE Debug settings (`-O0 -g3`, Cortex-M3, soft float, nano.specs). With `gcc-arm-none-eabi` installed, run `make` inside `v2-bidirectional/Lora_Master2` or `v2-bidirectional/LoRa_slave2`. Output goes to `build/` and `arm-none-eabi-size` is printed at the end. Warnings in `main.c`, `link.c` and `log.c` are errors; the third-party `LoRa.h` has one `-Wcomment` warning that is left alone. The GitHub Actions workflow `.github/workflows/build.yml` runs this `make` for both v2 projects on every push and pull request.

The v2 projects have been built with `make` (arm-none-eabi-gcc) and in STM32CubeIDE 2.2.0 with 0 errors. None of this has been run on hardware since the refactor into `link.c` / `log.c`. v0 and v1 build in CubeIDE but are not covered by `make` or CI.

## Code layout (v2)

- `Core/Src/main.c`: CubeMX-generated setup plus `link_init()` and `link_poll()` in the user-code blocks.
- `Core/Src/link.c`: radio configuration, DIO0 callback and the explicit state machine (master: IDLE, TX, WAIT_RX, RX_OK / TIMEOUT; slave: LISTEN, RX_OK, TX_REPLY). The state diagram is at the top of the file.
- `Core/Src/log.c`: non-blocking UART log. `log_printf()` writes into a 512-byte ring buffer that is drained with `HAL_UART_Transmit_IT`; if the buffer is full the message is dropped and counted rather than waiting. This needs the USART1 interrupt, which is enabled in the `.ioc`.

## Known limitations

- There are no sequence numbers, so a lost or repeated packet can't be detected. Packet loss is only visible as timeouts.
- The received payload is compared with the expected pattern, but only to count mismatches in the log. A bad packet is still accepted as a reply and nothing is retransmitted.
- UART logging no longer blocks, but the log is still lossy: when the 512-byte ring is full, messages are dropped (the drop count is printed). UART interrupts now run alongside the radio exchange, and their effect on round-trip time has not been measured.
- The round-trip time printed by the master is a difference of HAL ticks (1 ms resolution) and includes SPI and mode-switching time.
- `LoRa_transmit` in the driver still blocks the main loop until the packet is sent (up to its 1000 ms timeout), so the state machine only avoids blocking while it waits for a reply.

## Credits

The SX1278 driver (`Core/Src/LoRa.c`, `LoRa.h`) is an earlier version of [SMotlaq/LoRa](https://github.com/SMotlaq/LoRa), MIT licensed. The rest of the firmware is generated by STM32CubeMX plus my own application code in `link.c`, `log.c` and the user-code blocks of `main.c`.
