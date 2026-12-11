# SoloPix

**A wristband that listens to live music through its own microphone, finds the beat and lights up on it.**
No app, no venue equipment, no setup. Open hardware, built around an ESP32-C3.

Hardware designed by **Weymen Koo**.

<p align="center">
  <img src="hardware/RevA/Images/render_RevA_top.png" alt="SoloPix RevA, top: 16 LEDs" width="45%">
  <img src="hardware/RevA/Images/render_RevA_bottom.png" alt="SoloPix RevA, bottom: ESP32-C3, microphone, charger, USB-C" width="45%">
</p>
<p align="center"><img src="hardware/RevA/Images/render_RevA_iso.png" alt="SoloPix RevA, angled view" width="70%"></p>

| | SoloPix RevA |
|---|---|
| Size | 35 × 44 mm, 4 layers |
| Light | 16 addressable RGB LEDs: a ring of 12 and 4 in the centre |
| Hearing | one I²S MEMS microphone |
| Brain | ESP32-C3 (Wi-Fi and Bluetooth LE on board, unused so far) |
| Power | 500 mAh LiPo cell, charged over USB-C |
| Controls | two buttons: PWR and MODE |

> **Status.** The RevA board is designed and passes its design-rule checks, but has not been built yet.
> The firmware runs on a breadboard prototype today and has not been ported to RevA.

## The prototype

<p align="center"><img src="docs/photos/breadboard_0645.jpg" alt="Breadboard prototype: ESP32-C3 dev kit, I²S microphone, 5 × 5 LED grid, one button" width="60%"></p>

An ESP32-C3 dev kit, the same microphone as the board, a 5 × 5 LED grid and one button. Everything the firmware does was
developed and measured on this.

<p align="center"><img src="docs/gallery/img/06_demo.gif" alt="Simulated preview on the RevA LED layout" width="45%"></p>
<p align="center"><em>A preview, not a recording: the beat detection run in simulation on a synthesized house track, lit onto a render at the real LED positions.</em></p>

## Using it

Put it on, switch it on, and stand near music. It picks up the beat within a few seconds.

| Action | Wristband (PWR + MODE) | Breadboard (one button) |
|---|---|---|
| Next look: ripple → orb → penlight | MODE short press | short press |
| Next penlight colour (8 colours + white) | MODE double-click or long press | double-click |
| Brightness 3 % → 8 % → 20 % | PWR short press | long press, 0.6 to 2 s |
| Switch off | PWR hold 1.5 s | hold 2 s |
| Switch on | press PWR | press ~0.3 s, or shake it |

- It remembers the look, brightness and colour when switched off.
- It switches itself off after 15 minutes in a quiet room.
- Low battery: it drops to the lowest brightness and shows one red pixel. When the cell is empty it switches off until charged.
- Charge it through the USB-C port.
- There is no strobe: nothing flashes faster than the beat itself.

### The three looks

| Ripple: the music look | Orb | Penlight: one colour you pick |
|---|---|---|
| ![ripple](docs/guide/look_ripple.gif) | ![orb](docs/guide/look_orb.gif) | ![penlight](docs/guide/look_penlight.gif) |
| Pulses on every beat, lights up fully on every kick, and changes pattern and colour every phrase | A glowing ball that swells on the beat and blooms on kicks. Uses the least battery | A steady concert-penlight colour that breathes with the beat. Works with no music at all |

### What you will see in the ripple look

| Effect | Looks like (simulated) | When |
|---|---|---|
| **Idle glow** | ![idle](docs/guide/idle.gif) | Nothing to react to (a quiet room, a fan, chatter between songs): a slow breathing glow instead of flicker |
| **Variety** | ![variety](docs/guide/variety.gif) | Every 8 or 16 beats a new pattern and palette |
| **Hush and drop** | ![drop](docs/guide/drop.gif) | The DJ pulls the music down: the band calms and waits. When the music comes back: a white flash and a half-beat colour scramble |
| **No kick** | ![kickless](docs/guide/kickless.gif) | A vocal verse or a build-up with no thump: the band keeps pulsing on the beat you still feel |

These animations come from the firmware's own show code fed with synthetic audio, drawn on an 8 × 8 test matrix.
On the breadboard the motion sensor adds a few extras (tilt shifts the colour, a deliberate shake gives one white blink);
the RevA board has no motion sensor.

## What makes it different

- It tracks the **beat**, not the volume. It predicts the next beat and fires slightly early, so the light lands on the beat.
- Its settings were tuned on 1,700 real music clips run through a simulation of this microphone in a room.
- It keeps the beat when the kick goes away, the way a dancer keeps it in their head.
- It knows when there is nothing to react to, and idles instead of flickering.

## Repository

| Folder | What you'll find |
|---|---|
| [`hardware/`](hardware) | The RevA board: KiCad 10 project, library, simulations, manufacturing scripts |
| [`firmware/`](firmware) | The ESP32-C3 firmware, the beat detector, and the tests and tuning tools that run without hardware |
| [`docs/`](docs) | The design art book, usage animations, prototype photos, roadmap |

Each folder has its own README with the technical detail.

## Licence

Hardware: [CERN-OHL-S-2.0](hardware/LICENSE). Firmware: [GPL-3.0](firmware/LICENSE).

SoloPix is designed by Weymen Koo.
