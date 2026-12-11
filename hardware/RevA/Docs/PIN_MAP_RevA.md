# SoloPix RevA pin map

Firmware hand-off. "A10" is the earlier, larger Glowstick design this board was simplified from. Source: schematic sheet 3 (`3_mcu.kicad_sch`).

| GPIO | Net | Use | Change from A10 |
|---|---|---|---|
| IO0 | VBAT_SENSE | cell voltage / 2 (1M / 1M) | same |
| IO1 | LED_EN | LED rail switch, high = on, 100k pull-down | same |
| IO2 | STRAP_IO2 | strapping pin, 10k pull-up, no other use | was I2C_SCL |
| IO3 | — | free | was I2C_SDA |
| IO4 | — | free | was nIMU_INT (a VBUS sense divider, review N4, was dropped on 2026-12-11) |
| IO5 | nPWR_BTN | PWR button, 100k pull-up, the only deep-sleep wake | same |
| IO6 | MIC_WS | I2S word select | same |
| IO7 | MIC_SD | I2S data in | same |
| IO8 | MIC_BCLK | I2S bit clock (strap, 10k pull-up at the mic) | same |
| IO9 | nMODE_BTN | MODE button, 10k pull-up. Hold MODE while plugging in USB = download mode | **moved from IO20**; was nBOOT pad |
| IO10 | nCHG | charging, low = charging | same |
| IO18 / IO19 | USB_D_N / USB_D_P | native USB (serial + JTAG) | same |
| IO20 | UART_RX | UART0 RX, debug pad TP9 (RX) | was nMODE_BTN |
| IO21 | LED_DATA | 16 x WS2812B-2020-V6 through 1k; also UART0 TX, debug pad TP10 (TX) | same |

Firmware to change: MODE pin 20 -> 9; remove I2C, IMU and colour-sensor code; auto-off used the IMU and needs a timer or
sound-based replacement; LED count 36 -> 16 with the coordinate table `led_map_RevA.csv` (outer ring of 12 clockwise from the
top, then the inner 4). `firmware/src/Board.h` was not edited here (another session owns the firmware).

## Debug without USB (UART pads)

Five 1.0 mm pads on the bottom, left of the ESP32 by PWR, all routed outside the module:
TP6 3V3, TP7 GND, TP8 IO9 (BOOT), TP9 RX (IO20), TP10 TX (IO21). EN is TP5.

- Connect a 3.3 V USB-UART adapter: adapter TX to RX, adapter RX to TX, GND to GND.
  Power from the battery or from TP6, not both.
- TX is also the LED data line, so the ROM boot log and any UART output reach the LEDs.
  Keep LED_EN off while the UART is in use.
- Download mode over UART: hold TP8 (or MODE) to GND, pulse TP5 (EN) to GND, release.
- Native USB (serial + JTAG) remains the primary debug path.

