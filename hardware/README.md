# Hardware

All SoloPix hardware is designed by **Weymen Koo**.

| Folder | What |
|---|---|
| [`RevA/`](RevA) | **The current board.** SoloPix RevA: 35 × 44 mm, 4 layers, ESP32-C3, I2S microphone, 16 LEDs, 1S LiPo with USB-C charging. KiCad 10 project with its own library |

Licence: [CERN-OHL-S-2.0](LICENSE). Supply chain: JLCPCB (fabrication and assembly) and DigiKey.

## History

| Board | Tool | What |
|---|---|---|
| v1 | Altium | "IDOL glowstick", the first light stick |
| v2 | KiCad | "Sound Reactive Lighting": digital mic, MCU, power, LED matrix |
| v3 | Altium | Glowstick on ESP32-C3-MINI-1 with an IMU |
| breadboard | | ESP32-C3 dev kit, I2S mic, 5 × 5 LED grid, one button. All firmware results so far come from this |
| **RevA** | KiCad 10 | SoloPix, the wristband. Designed, not built yet |

v1 to v3 are not in this repository.

## Breadboard prototype

What the firmware runs on today: an ESP32-C3-DevKit-RUST-1, whose ICM-42670-P IMU sits on the board's own I²C bus.

![Breadboard prototype](../docs/photos/breadboard_0645.jpg)

| Signal | GPIO | Notes |
|---|---|---|
| LED data, 5 × 5 NeoPixel grid | 1 | RMT channel 0 |
| Button to GND | 3 | see [`firmware/tools/DESIGN_NOTES.md`](../firmware/tools/DESIGN_NOTES.md) |
| ICS-43434 BCLK / WS / DOUT | 4 / 5 / 6 | L/R pin to GND: left slot |
| I²C SDA / SCL (onboard) | 10 / 8 | IMU |
| Onboard WS2812 / red LED | 2 / 7 | status LEDs, RMT channel 1 |
