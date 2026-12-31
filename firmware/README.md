# Firmware

Written by Claude (Anthropic).

The SoloPix firmware listens to the room through the board's microphone, finds the beat of the music, and lights
the 16 LEDs on it. It tracks the beat itself rather than the loudness, so the light lands on the beat and keeps
going through a quiet verse. When there is nothing to react to, it idles with a slow glow. The user picks one of four looks
with the buttons. Every frame passes through two hard safety limits before it reaches the LEDs: a cap on total LED
current and a cap of three whole-band flashes per second.

```mermaid
flowchart LR
    MIC["Microphone<br/>I²S, 16 kHz"] --> BD["Beat detection"]
    BD --> SHOW["Light show<br/>4 looks"]
    BTN["Buttons"] --> SHOW
    SHOW --> SAFE["Safety limits<br/>LED current cap<br/>max 3 flashes/s"]
    SAFE --> LED["LED driver<br/>16 RGB LEDs"]
    BATT["Battery monitor"] --> SAFE
```

> **Status.** Running on all four assembled RevA boards from USB (2026-12-30), with no cell yet. All LEDs work.
> Tests with music on the board, on battery and in deep sleep are still to do. To load a board, see
> [Flashing a RevA board](#flashing-a-reva-board).

| Folder | What |
|---|---|
| [`src/`](src) | The application: board pins (`Board.h`), main loop, light show, LED driver, power and safety limits |
| [`lib/beat/`](lib/beat) | The beat detector |
| [`tools/`](tools) | Tests that run on a computer, and the design notes |

Build with [PlatformIO](https://platformio.org): `pio run -d firmware -e revA`. Without `-e` it builds for the
breadboard, whose pins are different.

## Flashing a RevA board

You need a USB data cable (not charge-only) and PlatformIO (`pip install platformio`). Connect **one board at a time**.
Run the commands from the repository root.

**1. Before power, on every new board.** With USB and the cell disconnected, measure VLED to GND with a multimeter in
diode mode. The first board read 1.6 V. Near 0 V is a short, and a single diode drop (about 0.6 V) suggests a reversed
LED: stop and find the fault. Both programs below can switch the LED rail on.

**2. Load the hardware check.**

```sh
pio run -d firmware -e revA_bringup -t upload
pio device monitor -b 115200
```

In the monitor, type `r`. This check leaves the LED rail off. Go on only if it ends with `== passive: 0 fail`.
Then type `l`: each LED lights in turn, dimly, in red, green and blue. Look for 16 LEDs with the right colours, and
`PASS  led walk`. `x`, or the PWR button, switches the LED rail off. Leave the monitor with Ctrl+C.

**3. Load the firmware.**

```sh
pio run -d firmware -e revA -t upload
pio device monitor -b 115200
```

Type `i`: the reply starts with `board revA  leds 16x1 on GPIO21 (budget 100 mA)`. Type `?` for the other commands.
Unplug the board, then repeat from step 1 with the next one.

**If the upload does not start:** close any open serial monitor. Then unplug the board, hold MODE, plug it in and
release MODE. That starts the chip's USB download mode. Upload again, then unplug and replug the board. If several
ports are listed by `pio device list`, choose one with `--upload-port <port>`.

Licence: [GPL-3.0](LICENSE).
