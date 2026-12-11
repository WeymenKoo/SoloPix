# SoloPix design art book

How the SoloPix wristband board came together, told through the planning previews drawn along the way.
Most of these pictures were never meant to be pretty: they are quick plots made to answer one
question each (where do the LEDs go, can the USB pair cross here, does the logo fit). Together they
show the design taking shape, from a light model to a finished 35 × 44 mm, 4-layer board.

Chapters run in the order the work happened. The last chapter, **[Plates](#7-plates-the-current-board)**,
is redrawn from the current board file in one consistent style, and can be regenerated at any time.

Hardware licence: CERN-OHL-S-2.0, see [`hardware/LICENSE`](../../hardware/LICENSE).

**Contents**
1. [Finding the light](#1-finding-the-light)
2. [The first board: 38 × 48 mm, 36 LEDs](#2-the-first-board-38--48-mm-36-leds)
3. [Starting over smaller: 35 × 44 mm, 16 LEDs](#3-starting-over-smaller-35--44-mm-16-leds)
4. [Identity on silkscreen](#4-identity-on-silkscreen)
5. [Renders, hour by hour](#5-renders-hour-by-hour)
6. [It lights up](#6-it-lights-up)
7. [Plates: the current board](#7-plates-the-current-board)

---

## 1. Finding the light

Before any copper: how many LEDs, how far apart, and how far from the diffuser, so the wristband
glows as one surface instead of showing a grid of dots.

<p align="center"><img src="img/01_led_spacing_model.png" alt="LED spacing model" width="760"></p>
*Visibility of individual dots against the gap from LED to shell. More gap blurs the dots but
lets light bleed into the neighbours.*

<p align="center"><img src="img/01_led_layouts_36.png" alt="36-LED layouts" width="760"></p>
*Three ways to put 36 LEDs on the first, rounded board: a grid, a staggered grid and a spiral.*

<p align="center"><img src="img/01_led_final_16.png" alt="16-LED candidates" width="760"></p>
*When the board shrank, the same model ranked 16-LED layouts.*

<p align="center"><img src="img/01_led_rings_12_4.png" alt="12 + 4 rings" width="760"></p>
*The chosen pattern: an outer ring of 12 and a centre square of 4.*

<p align="center"><img src="img/01_led_rail_switch_on.png" alt="LED rail switch-on" width="560"></p>
*SPICE check of the LED supply switch: the inrush when the rail turns on, with and without a
capacitor to slow it down.*

## 2. The first board: 38 × 48 mm, 36 LEDs

The first wristband board (rev A9 to A10): rounded corners, 36 LEDs on top, an IMU and colour
sensor, and everything else underneath. It grew too big and too costly for a first product, and
it was set aside on 10 Dec 2026.

<p align="center"><img src="img/02_board_outline_top.png" alt="Outline and LEDs" width="420"></p>
*The outline with the 36 LED footprints.*

<p align="center"><img src="img/02_board_top.png" alt="Top, ground vias" width="420"></p>
*Top side, with the ground vias.*

<p align="center"><img src="img/02_board_bottom_view.png" alt="Bottom side" width="420"></p>
*Bottom, seen from below. The yellow area is where the cell sits.*

<p align="center"><img src="img/02_crossing_plan_A9.png" alt="Crossing plan" width="420"></p>
*Crossing plan: which signals have to cross which, and on which layer.*

<p align="center"><img src="img/02_usb_crossings_A9.png" alt="USB crossings" width="560"></p>
*Eight signals hop over the USB pair on an inner layer.*

<p align="center"><img src="img/02_top_routing_A9.png" alt="Top routing" width="420"></p>
*The LED power rings and data chain on the top layer.*

<p align="center"><img src="img/02_bottom_sweep_A10.png" alt="Bottom sweep" width="560"></p>
*Bottom layer after a clean-up sweep onto a 0.25 mm grid: the predicted ground pour in green, ground carried by pour and vias.*

<p align="center"><img src="img/02_bottom_routed_A10.png" alt="Bottom routed" width="560"></p>
*The bottom layer routed.*

<p align="center"><img src="img/02_silkscreen_bottom_view.png" alt="Silkscreen, bottom" width="420"></p>
*Bottom silkscreen: net names on the test points so the board can be probed without the schematic.*

<p align="center"><img src="img/02_silkscreen_refs_A10.png" alt="Reference placement" width="420"></p>
*Reference designators placed next to their parts.*

## 3. Starting over smaller: 35 × 44 mm, 16 LEDs

A clean restart: a plain rectangle that a fab can V-cut, 16 LEDs, a single LiPo cell under the
module, and no sensors that the music effects do not need.

<p align="center"><img src="img/03_step1_bottom.png" alt="Step 1: bottom" width="560"></p>
*Step 1: the big parts placed on the bottom (module, USB-C, buttons, mic, cell connector).*

<p align="center"><img src="img/03_step2_blocks.png" alt="Step 2: blocks" width="760"></p>
*Step 2: the charger, the power switches and the regulator built as small blocks off the board, pads
coloured by net, before they were placed.*

<p align="center"><img src="img/03_placement_first_top.png" alt="First top placement" width="420"></p>
*The first placement preview of the new board: red = top, blue = bottom, green = vias, brown = the
LED data chain.*

<p align="center"><img src="img/03_placement_first_bottom.png" alt="First bottom placement" width="420"></p>
*The bottom of the same placement, with the antenna keep-out and the cell area marked.*

<p align="center"><img src="img/03_led_caps.png" alt="LED capacitors" width="420"></p>
*Each LED gets its own decoupling capacitor on the top layer, right next to it.*

<p align="center"><img src="img/03_led_cap_vias.png" alt="LED capacitor vias" width="760"></p>
*Close-ups: the capacitor's ground goes straight down a via to the ground plane.*

<p align="center"><img src="img/03_usb_route.png" alt="USB route" width="340"></p>
*USB D+ and D− routed as a 0.2 mm pair from the connector to the module.*

<p align="center"><img src="img/03_usb_diag.png" alt="USB diagram" width="340"></p>
*The same route, zoomed out.*

<p align="center"><img src="img/03_th1_keepout.png" alt="TH1 keep-out" width="560"></p>
*The charger's thermistor (TH1) and the copper kept away from it, so it senses the cell and not the
board.*

<p align="center"><img src="img/03_j2_model.png" alt="J2 model" width="560"></p>
*The cell connector with its 3D model, to check that the plug clears the board edge.*

<p align="center"><img src="img/03_j2_closeup.png" alt="J2 close-up" width="560"></p>
*The connector polarity marks on silkscreen.*

<p align="center"><img src="img/03_bottom_rotated.png" alt="Bottom render" width="560"></p>
*The bottom side with every part in place.*

## 4. Identity on silkscreen

The top of the board is the face of the product, so the art got the same care as the copper.

<p align="center"><img src="img/04_logo_mockup.png" alt="Logo mockup" width="420"></p>
*The SoloPix wordmark on the board, with the LEDs it has to fit between.*

<p align="center"><img src="img/04_logo_closeup.png" alt="Logo close-up" width="760"></p>
*The logo as printed, next to the LEDs.*

<p align="center"><img src="img/04_flow_line.png" alt="Flow line" width="560"></p>
*A wavy line with arrows that follows the LED data chain, so you can see the order the lights run in.*

<p align="center"><img src="img/04_flow_top.png" alt="Flow line, whole board" width="560"></p>
*The flow line around the whole board.*

<p align="center"><img src="img/04_mic_label_options.png" alt="Mic label options" width="760"></p>
*Two ways to mark the microphone hole so nobody covers it.*

<p align="center"><img src="img/04_bottom_silk.png" alt="Bottom silkscreen" width="420"></p>
*Bottom silkscreen layer on its own.*

## 5. Renders, hour by hour

KiCad renders taken through one working session on 11 Dec 2026 (times are UTC). Each one is a
saved step: parts moved, text turned, art added.

<p align="center"><img src="img/05_render_evolution_top.png" alt="Top renders" width="760"></p>
*Top side.*

<p align="center"><img src="img/05_render_evolution_bottom.png" alt="Bottom renders" width="760"></p>
*Bottom side: the QR code, the button labels and the date block arrive one by one.*

<p align="center"><img src="img/05_render_iso.png" alt="Iso render" width="560"></p>
*The finished top.*

<p align="center"><img src="img/05_iso_cell.png" alt="Cell, iso" width="560"></p>
*With the 500 mAh cell and its plug, to check the stack height.*

<p align="center"><img src="img/05_iso_cell_alt.png" alt="Cell, alternative" width="560"></p>
*The same check with a different cell model.*

### The product renders

<p align="center"><img src="../renders/two_boards.jpg" alt="Two RevA boards" width="560"></p>
*Two RevA boards, top and bottom.*

<p align="center"><img src="../renders/opening_concept.jpg" alt="Case opening, concept render" width="560"></p>
*Concept render: the case opening, board and cell inside.*

<p align="center"><img src="../renders/hero_concept.jpg" alt="Closed and lit, concept render" width="560"></p>
*Concept render: closed and lit on the strap. The light is illustrative.*

## 6. It lights up

<p align="center"><img src="../sim/sim_looks.gif" alt="Software simulation of the three looks" width="760"></p>
*Software simulation, not a recording: the firmware's own code, with its safety limits, hearing a synthesized
track through a simulated microphone, drawn at the RevA LED positions.*

## 7. Plates: the current board

Redrawn straight from [`hardware/RevA/SoloPix_RevA.kicad_pcb`](../../hardware/RevA/SoloPix_RevA.kicad_pcb),
all in one style. Axes are millimetres from the board's top-left corner.

| | |
|---|---|
| ![Plate 1](img/07_plate_01_placement_top.png) | ![Plate 2](img/07_plate_02_bottom_view.png) |
| **Plate 1, placement.** Red = top, faint blue = bottom seen through, green = vias, amber = LED data tracks. | **Plate 2, bottom from below.** Mirrored, as you hold it upside down. |
| ![Plate 3](img/07_plate_03_led_chain.png) | ![Plate 5](img/07_plate_05_net_map.png) |
| **Plate 3, LED data chain.** The 16 LEDs numbered in the order the data reaches them. | **Plate 5, net map.** Every track coloured by what it carries. |

![Plate 4](img/07_plate_04_copper_layers.png)
**Plate 4, four copper layers.** Each layer on its own: pours, tracks, pads and vias.

![Plate 6](img/07_plate_06_silkscreen.png)
**Plate 6, silkscreen art.** Top and bottom ink on white mask.

### Regenerating the plates

The plates were drawn from the board file with a one-off script (not kept in the repository).
