# Firmware

Written by Claude (Anthropic).

The SoloPix firmware listens to the room through the board's microphone, finds the beat of the music, and lights
the 16 LEDs on it. It tracks the beat itself rather than the loudness, so the light lands on the beat and keeps
going through a quiet verse. When there is nothing to react to, it idles with a slow glow. The user picks one of three looks
with the buttons. Every frame passes through two hard safety limits before it reaches the LEDs: a cap on total LED
current and a cap of three whole-band flashes per second.

```mermaid
flowchart LR
    MIC["Microphone<br/>I²S, 16 kHz"] --> BD["Beat detection"]
    BD --> SHOW["Light show<br/>3 looks"]
    BTN["Buttons"] --> SHOW
    SHOW --> SAFE["Safety limits<br/>LED current cap<br/>max 3 flashes/s"]
    SAFE --> LED["LED driver<br/>16 RGB LEDs"]
    BATT["Battery monitor"] --> SAFE
```

> **Status.** The firmware runs on a breadboard prototype (ESP32-C3 dev kit, the same microphone, a 5 × 5 LED grid).
> It has not been ported to the RevA board yet; that happens at board bring-up.

| Folder | What |
|---|---|
| [`src/`](src) | The application: board pins (`Board.h`), main loop, light show, LED driver, power and safety limits |
| [`lib/beat/`](lib/beat) | The beat detector |
| [`tools/`](tools) | Tests that run on a computer, and the design notes |

Build with [PlatformIO](https://platformio.org): `pio run -d firmware`.

Licence: [GPL-3.0](LICENSE).
