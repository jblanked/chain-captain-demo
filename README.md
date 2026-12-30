# Chain Captain — Chain Demo Firmware

Auto-detects M5Stack Chain modules and shows a live demo for each one.
Built for the **M5Stack Chain Captain** (ESP32-S3, 240×240 display)
using **ESP-IDF v5.5.5** and M5Unified.

## Hardware

Tested with these chains (one at a time and daisy-chained):

| Chain | Demo |
|---|---|
| Encoder | Big dial value + step; LED colour follows the dial |
| Joystick | Stick follows X/Y; green normally, orange when pressed |
| RGB (8×8 matrix) | Rainbow, Chase, Columns, Off — `A`/`B` cycle patterns |
| ToF | Live distance in mm with a bar; LED turns red under 80 mm |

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

## Build & flash

Requires ESP-IDF (tested with v5.5.5) and a USB cable.

```bash
. $IDF_PATH/export.sh
idf.py set-target esp32s3
idf.py flash
idf.py monitor
```

`M5Unified` and `M5GFX` are vendored under `components/`, so no
dependency fetch is needed. Chain port power is enabled via
`M5.Power.setExtOutput(true)` in `main/main.cpp`.

## Layout

```text
main/
  main.cpp    entry point, button handling
  chain.h/cpp chain UART protocol (both ports)
  demo.h/cpp  detection, polling, effects, screen UI
components/
  M5Unified/  vendored
  M5GFX/      vendored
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
