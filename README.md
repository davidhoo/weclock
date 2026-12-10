# WeClock

[English](README.md) · [简体中文](README.zh-CN.md)

An offline e-paper desk clock. It shows the time, date, indoor temperature, humidity, and battery level at a glance. No Wi-Fi, account, or weather service is needed.

![WeClock display: large 18:33 clock, date and Chinese weekday, battery icon, 26.2 °C and 48.0% humidity](docs/images/weclock-display.png)

*Screen preview rendered from the firmware’s 296 × 128 monochrome layout. Readings are examples.*

## What you’ll see

- A large 24-hour clock, with the date and weekday underneath. The current firmware displays the weekday in Chinese.
- Indoor temperature in °C and relative humidity in %, both to one decimal place.
- A battery-level icon without a percentage.

The display updates once a minute. The clock keeps time offline after setup.

## Hardware

| Part | Model or specification |
| --- | --- |
| Microcontroller | ESP8266 (ESP-12F) |
| Display | GDEY029T94, 2.9-inch monochrome e-paper, 296 × 128 in landscape |
| Real-time clock | BM8563 (I²C) |
| Temperature and humidity sensor | SHT40 (I²C) |
| Battery measurement | Voltage divider connected to the ESP8266 A0 input |

Other display models or revisions are not verified. See the [wiring notes](docs/technical-notes.md#hardware-and-wiring) before using a different board.

## Get started

1. On a computer with PlatformIO, open this project and use **Upload** for the `nodemcu` environment while the board is connected with a USB data cable. This replaces the firmware already on the board. No prebuilt download is provided here.
2. **Set the time on first use.** Open the USB serial monitor at **74880 baud** with a newline line ending. Send `set 2026-12-10 18:33:00`, replacing the example with your current local date and time. The clock does not set itself from the internet or change itself for daylight saving time.
3. The regular display shows the corrected time. To check it to the second, send `time` in the serial monitor. If you see dashes instead of the time, set the clock again over USB.

## Good to know

- The whole screen may briefly flash during a refresh. Flicker-free partial refresh has not been verified on the tested hardware.
- Battery bars are approximate. The display can also retain its last image with the power off.
- The fixed drift correction was measured on one board. It is not a guarantee of accuracy on other units.

For pin assignments, build commands, and diagnostics, see the [technical notes](docs/technical-notes.md). Font notices are in [`licenses/`](licenses/).
