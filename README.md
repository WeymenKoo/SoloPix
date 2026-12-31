# SoloPix · RevA

Wristband that hears live music through its own mic and lights 16 LEDs on the beat. ESP32-C3, KiCad 10, 4 layers, 35 × 44 mm.

<table>
  <tr>
    <td width="33%" align="center"><img src="docs/gallery/leds.jpg" alt="Assembled RevA board, LED side up: 16 LEDs joined by a drawn line"><br><sub>RevA, LED side</sub></td>
    <td width="33%" align="center"><img src="docs/gallery/parts.jpg" alt="Assembled RevA board: ESP32-C3 module, microphone, buttons, cell connector and USB-C"><br><sub>RevA, component side</sub></td>
    <td width="33%" align="center"><img src="docs/gallery/pair.jpg" alt="Two assembled RevA boards on a dark table"><br><sub>Both sides</sub></td>
  </tr>
  <tr>
    <td width="33%" align="center"><img src="docs/gallery/case-lit.jpg" alt="Render of the case lit on its strap"><br><sub>Case concept, lit (render)</sub></td>
    <td width="33%" align="center"><img src="docs/gallery/case-open.jpg" alt="Render of the case with the lid lifted"><br><sub>Lid off (render)</sub></td>
    <td width="33%" align="center"><img src="docs/gallery/breadboard.jpg" alt="ESP32-C3 dev kit, microphone and LED grid on a breadboard"><br><sub>Breadboard prototype</sub></td>
  </tr>
</table>
<p align="center"><sub>Photos of the assembled RevA boards, December 2026.</sub></p>

| | RevA |
|---|---|
| MCU | ESP32-C3 module |
| LEDs | 16 addressable RGB (ring of 12 + 4 centre) |
| Mic | I²S MEMS |
| Power | 1S LiPo, USB-C charge, fuse, cell NTC, reverse-polarity protection |
| Controls | PWR, MODE |
| Safety | LED current cap; ≤ 3 full-band flashes/s (firmware) |

## Status

Four assembled RevA boards are flashed and run the firmware from USB, with all LEDs working (Dec 2026). Tests with music, on battery and in deep sleep are still to do. Case is a concept.

<p align="center"><img src="docs/renders/exploded_concept.jpg" alt="Exploded render of the case concept: lid, board, cell, case and strap" width="45%"></p>

<p align="center"><sub>Case concept, rendered from the KiCad board files and the case CAD in <code>mechanical/</code>. Not AI-generated.</sub></p>

<p align="center"><img src="docs/sim/sim_looks.gif" alt="Simulation of three of the four looks on the RevA LED layout" width="100%"></p>

Simulation, not a recording: firmware code on a PC, drawn at the 16 RevA LED positions. Shows three of the four looks; the club look is newer.

## How AI was used

I set the requirements, architecture, parts and limits, and signed off every result. Claude (Anthropic) drafted the schematic from my
part and topology choices, ran placement and routing stages, and wrote the firmware, and I reviewed them. I placed
the power section, finished the routing and signed off on every DRC. The plans, the built board, and the
mistakes it made (and what caught them) are in [`docs/ai-workflow`](docs/ai-workflow/README.md).

<p align="center"><img src="docs/ai-workflow/img/03_step2_blocks.png" alt="Placement plan: power blocks laid out off the board, inputs and outputs marked" width="70%"></p>

## Files

| Path | What |
|---|---|
| [`hardware/RevA/`](hardware/RevA) | KiCad project, schematic PDF, STEP, JLC scripts |
| [`firmware/`](firmware) | ESP32-C3 firmware (written by Claude) |
| [`mechanical/`](mechanical) | Case |
| [`docs/`](docs) | Renders, photos, sim |

Hardware: [CERN-OHL-S-2.0](hardware/LICENSE). Firmware: [GPL-3.0](firmware/LICENSE).
