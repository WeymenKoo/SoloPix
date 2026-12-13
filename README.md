# SoloPix

**A wristband that listens to music through its own microphone and lights up on the beat.**
Open hardware, built around an ESP32-C3. This repository is where it is being developed, in the open.

Designed by **Weymen Koo**.

<p align="center"><img src="docs/renders/hero_concept.jpg" alt="Render: SoloPix in a frosted case on a fabric strap, lit" width="80%"></p>

<p align="center">
  <img src="docs/renders/board.jpg" alt="Render of the RevA board" width="40%">
  <img src="docs/renders/exploded_concept.jpg" alt="Exploded render: case, board, LiPo cell and strap" width="40%">
</p>
<p align="center"><em>Rendered from the KiCad board and CAD case files. Left: the RevA board as ordered. Right: exploded view
with the 500 mAh cell. The case is a concept that has not been printed yet, and the light is illustrative.</em></p>

## Status

| Step | State |
|---|---|
| Breadboard prototype (ESP32-C3 dev kit, same microphone, 5 × 5 LED grid) | Working: the firmware was developed on it |
| RevA board design | Done: schematic, layout and design-rule checks pass |
| RevA boards | Ordered (December 2026), not tested yet |
| Board bring-up and testing | Next |
| Firmware on RevA | After bring-up |
| Case | Concept stage, test prints next |

Nothing on this page has been measured on a RevA board yet. Numbers below are design values.

## What it is meant to do

- Hear music through a microphone on the board, with no app, no phone and no venue equipment.
- Follow the beat, not just the loudness, and keep the beat through a quiet verse.
- Stay calm when there is nothing to react to.
- Offer three looks, chosen with a button: **Ripple** follows the music, **Orb** is a softer glow that swells on the beat,
  and **Penlight** is one steady colour that breathes with the beat.
- Never flash the whole band more than three times a second. This limit is in the firmware.

## Software simulation

<p align="center"><img src="docs/sim/sim_looks.gif" alt="Software simulation of the three looks on the RevA LED layout" width="100%"></p>

**This is a software simulation, not a recording.** The firmware's own code (beat detection, light show and safety
limits) is run on a computer. It hears a synthesized 128 BPM track through a simulated microphone, and the output is
drawn at the 16 real LED positions of RevA. Real LEDs, the case and a real room will look different. How it was made:
[`firmware/tools/sim/page_demo`](firmware/tools/sim/page_demo).

## Hardware: RevA

| | RevA (design) |
|---|---|
| Size | 35 × 44 mm board, 4 layers |
| Light | 16 addressable RGB LEDs: a ring of 12 and 4 in the centre |
| Hearing | one I²S MEMS microphone |
| Brain | ESP32-C3 module (Wi-Fi and Bluetooth LE on board, not used yet) |
| Power | single-cell LiPo, charged over USB-C, with a fuse, a cell thermistor and reverse-polarity protection |
| Controls | two buttons: PWR and MODE |

Battery life, brightness and temperature will be measured at bring-up and added here.

## Repository

| Folder | What you'll find |
|---|---|
| [`hardware/`](hardware) | The RevA board: KiCad 10 project, schematic PDF, library, calculations, manufacturing scripts |
| [`firmware/`](firmware) | The ESP32-C3 firmware and the tests that run without hardware |
| [`mechanical/`](mechanical) | Case concept work |
| [`docs/`](docs) | Design notes in pictures, prototype photos, the simulation |

## Licence

Hardware: [CERN-OHL-S-2.0](hardware/LICENSE). Firmware: [GPL-3.0](firmware/LICENSE).
