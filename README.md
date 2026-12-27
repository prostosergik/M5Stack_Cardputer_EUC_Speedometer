# EUC Speedometer

EUC (single-wheel electric unicycle) live-speedometer display for the [M5 Cardputer](https://docs.m5stack.com/en/core/Cardputer). It connects to a wheel over BLE, decodes the live telemetry frame, and renders it with a swappable theme.

The sketch starts on a device list, advertising nearby BLE wheels. Select one with **Enter**, then the active theme draws speed, PWM estimate, battery, motor temperature, and distance. Switch theme at runtime with **N**.

## Features

- BLE scan, filter, and reassembly of the wheel telemetry frames (0x55 0xAA sync, 0x5A frame end).
- Live speed, estimated PWM, battery %, motor temperature, total and trip km.
- Two built-in themes: **Classic** and **Minimal**. Swap themes at runtime with **N**.
- PWM alarm: a short beep when the estimated motor power exceeds a threshold.
- Robust device table with de-duplication, RSSI, timeout-based pruning, and first-seen ordering.
- Works with WheelLog-class wheels advertising the `ffe0/ffe1` service.

## Hardware

- [M5 Cardputer](https://docs.m5stack.com/en/core/Cardputer) (ESP32-S3)
- WheelLog-compatible electric unicycle

## Pinout

No custom wiring is required. The sketch uses the Cardputer's built-in display, speaker, keyboard, and BLE radio.

## Build Instructions

### Prerequisites

1. Install the [Arduino IDE](https://www.arduino.cc/en/software).
2. Install the ESP32 board package:
   - **File > Preferences** → add to *Additional Board URLs*:
     ```
     https://espressif.github.io/arduino-esp32/board/package_esp32_index.json
     ```
   - **Tools > Board > Board Manager** → search *ESP32* and install *esp32 by Espressif Systems*.
3. Install the M5Stack board package the same way:
   - **File > Preferences** → add to *Additional Board URLs*:
     ```
     https://m5stack-arduino.s3.amazonaws.com/package_M5Stack_index.json
     ```
   - **Tools > Board > Board Manager** → install *M5Stack* by M5Stack.
4. Install the **M5Cardputer** library:
   - **Sketch > Include Library > Manage Libraries** → search *M5Cardputer* and install.

### Compile & Upload

1. Copy this folder into your `Arduino` directory (e.g. `/Documents/Arduino/`).
2. Open `CardputerEUCSpeedometer.ino` in the Arduino IDE.
3. Select the board and port:
   - **Tools > Board > M5Stack > Cardputer**
   - **Tools > Port** → select the connected device.
4. Click **Upload** (→).

After flashing, open the **Serial Monitor** (`115200` baud) to log discovered devices and their raw advertisement payloads.

## Controls

| Screen        | Key     | Action                          |
|---------------|---------|---------------------------------|
| Device list   | `;` / `.` | Move selection up / down      |
| Device list   | **Enter** | Connect to selected device    |
| Device list   | `R`     | Rescan                        |
| Theme screen  | `N`     | Next theme                    |
| Theme screen  | `D`     | Disconnect, back to list        |

## Add Your Own Theme

1. Add a class to `Themes.cpp` deriving from `Theme`:
   ```cpp
   class MyTheme : public Theme {
   public:
     const char* name() const override { return "MyTheme"; }
     void enter() override;
     void update(const WheelData& d) override;
   };
   ```
2. Implement `enter()` for the static layout and `update()` to draw from `WheelData` (speed, pwm, battery, temp, total/trip km, name).
3. Declare the instance in `Themes.cpp`, add it to the ` THEMES[]` registry, and `THEME_COUNT` updates automatically via `sizeof`.

`Theme` is a minimal contract: `enter()` draws static parts once, `update(const WheelData&)` runs every frame. Every theme reads the same `WheelData`, so new themes never touch BLE or decoding.

## Calibration

Edit the constants at the top of `CardputerEUCSpeedometer.ino`:

- `SPEED_SCALE` — km/h per raw speed unit.
- `ROT_SPEED`, `ROT_VOLT`, `POWER_F` — parameters for the estimated-power (PWM) calculation.
- `ALARM_PWM_VALUE`, `BEEP_*` — alarm beep behaviour.

## Project Structure

```
CardputerEUCSpeedometer.ino   Sketch: BLE, frame decode, UI loop, input
Themes.h                      Theme declarations, WheelData contract, UI widgets
Themes.cpp                    Theme implementations, colours, widgets
```

## License

Distributed under the [MIT License](LICENSE).
