# Chain Captain — Chain Demo Firmware

Auto-detects M5Stack Chain modules and shows a live demo for each one.
Built for the **M5Stack Chain Captain** (ESP32-S3, 240×240 display)
using **ESP-IDF v5.5.5**, M5Unified, and the **EspHub SDK v9.6.3**
(`eh_agent`).

## Hardware

Tested with these chains (one at a time and daisy-chained):

| Chain | Demo |
|---|---|
| Encoder | Big dial value + step; LED colour follows the dial |
| Joystick | Stick follows X/Y; green normally, orange when pressed |
| RGB (8×8 matrix) | Rainbow, Chase, Columns, Off — `A`/`B` cycle patterns |
| ToF | Live distance in mm; LED bands: purple (far), blue < 600 mm, green < 300 mm, red < 80 mm |

## Connecting

1. Plug the chain into a chain port — **Port B (right)** was used for
   testing (Port A, left, is also scanned).
2. **The connector must be reversed**: the arrow on the chain should
   point **away** from the Chain Captain. Plugged the other way, the
   chain does not answer at all.
3. Chains can be daisy-chained — the firmware scans up to 16 per port
   and rescans every ~1.8 s, so plugging/unplugging works live.

## Controls

| Button | Action |
|---|---|
| `A` | Next chain / next RGB pattern |
| `B` | Previous chain / previous RGB pattern |
| `C` | Open/close the detail screen for the selected chain |

## Install with EspHub (recommended)

The demo is published as an EspHub project, so flashing is done
over Wi-Fi (OTA) through the Hub — no USB cable needed after setup.

1. **Connect the board once over USB.** Add the Chain Captain in the
   EspHub dashboard (or let your agent do it with the EspHub skill /
   dashboard prompt). The agent registers the device, sets up Wi-Fi,
   and flashes the EspHub bootloader over USB.
2. **Enter download mode.** Power the board off by pressing the
   **red button twice**, then hold the red button until the
   **green LED** (same side as the USB-C port) starts blinking.
3. **Flash the demo from the dashboard / agent.** The Hub uploads the
   firmware OTA and starts the app. Verify: the device shows
   `online = true` and the demo screen appears.

For a manual return to Bootloader without USB: hold **BtnB**
(GPIO 4) while powering on.

## Build & flash (local)

Requires ESP-IDF (tested with v5.5.5). The build fetches
`eh_agent` at tag `v9.6.3` automatically.

```bash
. $IDF_PATH/export.sh
idf.py build
idf.py flash
idf.py monitor
```

`M5Unified` and `M5GFX` are vendored under `components/`, so no
dependency fetch is needed. Chain port power is enabled via
`M5.Power.setExtOutput(true)` in `main/main.cpp`. The flash bus is
quad (16 MB); do not set `CONFIG_ESPTOOLPY_OCT_FLASH` — PSRAM
is octal, flash is not.

## Layout

```text
main/
  main.cpp    entry point, button handling (eh_agent_start / eh_manage_wifi)
  boot_key.c  hold BtnB on power-on to return to Bootloader
  chain.h/cpp chain UART protocol (both ports)
  demo.h/cpp  detection, polling, effects, screen UI
components/
  M5Unified/  vendored
  M5GFX/      vendored
partitions.csv  EspHub 16 MB A/B layout (launcher + app + littlefs)
sdkconfig.defaults  SDK settings (quad flash, octal PSRAM, USB console)
```

## Protocol

Taken from the official `M5Chain-Captain-UserDemo`
(`hal/hal_chain.cpp`): 115200 baud, `AA 55 … 55 AA` frames.
Count `0xFE`, type `0xFB`, UID `0xF8`, RGB LED `0x20`/`0x21`,
encoder `0x10`/`0x11`, joystick `0x35`, ToF `0x50`, RGB matrix
mode/brightness/buffer `0x10`/`0xE2`/`0x31`.
Port A: UART1, TX GPIO 7, RX GPIO 6. Port B: UART2, TX GPIO 18,
RX GPIO 17.

## Troubleshooting

- **No chains listed** — check the connector is reversed (arrow
  pointing away from the Captain), and that the USB cable is
  powering the device.
- **Chain listed but values frozen** — the module needs ~400 ms
  after power-on before it answers; the firmware waits for that.
- **Blank screen after flashing** — the app is not running yet: the
  device may still be in Bootloader/download mode. Power-cycle
  normally (no keys held) and check `online` in the dashboard.
- **Build hang / flash timing tuning fail** — `CONFIG_ESPTOOLPY_OCT_FLASH`
  must be off: flash is quad, PSRAM is octal.
