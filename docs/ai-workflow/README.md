# AI-assisted design workflow (KiCad + Claude)

This page records how I used Claude (Anthropic's AI assistant) on the SoloPix RevA wristband: what it did, where
it was wrong, and how each of its outputs was checked. I owned the engineering: the requirements, the parts, the
topology, the limits and every sign-off. Claude was my planning and automation
layer: it drafted the schematics from my decisions, ran placement and routing scripts under rules I set, drew the
silkscreen art and the planning pictures, and wrote the firmware. Every "plan" picture below is a file Claude
produced during the design in December 2026. Every "built" picture is rendered from the board files in this repo,
and each caption says how.

**Status of the board:** RevA was ordered on 12 Dec 2026 (4 assembled, 1 bare) and arrived the same month ([photo](../photos/revA_pair.jpg)). Bring-up is next. Nothing on this page is a measurement of RevA. The firmware has been measured only on a
breadboard prototype (ESP32-C3 dev kit, ICS-43434 mic, 5 × 5 LED grid); it has no RevA build target yet.

## Summary

| | |
|---|---|
| What I did | Requirements, every part, topology and limit choice, the board outline and stack-up, the routing rules, placement of the power section, most of the RevA routing, rejecting the first board's routing, every ERC/DRC sign-off and the order |
| What Claude did | Light and power models, the LED-rail SPICE run, part and stock look-ups, both schematics drafted from my decisions, placement and routing scripts on the first board, LED ring, data chain, ground vias, USB pair and first passives on RevA, an independent design review (separate session), silkscreen art, renders, the firmware and its simulator |
| What the team did | No team. Solo project. |
| How it saw the design | Only through files: the KiCad schematic and board files, KiCad 10 ERC/DRC reports from CI, Gerbers, datasheets. It parsed them with its own Python scripts. |
| What it could not do | Open KiCad 10 or see the board as I saw it. It edited KiCad 7 files and checked them with its own geometry script, which was not DRC. It never powered anything. |
| Time, RevA | Restart to "layout done": 15 h 43 min. Restart to order: 44 h 28 min. Measured, wall-clock, from chat timestamps (10 Dec 12:10 → 11 Dec 03:53 → 12 Dec 08:38 UTC). My hands-on time: est. 1–2 days, going back and forth on tweaks (not logged). |
| Time, both boards | First KiCad file to order: 70 h 11 min, measured, wall-clock (9 Dec 10:27 → 12 Dec 08:38 UTC). |

## The workflow at a glance

```mermaid
flowchart TD
    classDef ai fill:#DCEBFA,stroke:#1F77B4,color:#0B2545
    classDef human fill:#DFF3E1,stroke:#2CA02C,color:#12351A
    classDef tool fill:#EEEEEE,stroke:#888888,color:#222222

    R["Requirements, parts, limits<br/>me"]:::human
    M["Light and power models, LED-rail SPICE<br/>Claude"]:::ai
    S["Schematic drafted from my decisions<br/>Claude, netlist-parity gate"]:::ai
    ERC["KiCad 10 ERC in CI"]:::tool
    P["Placement plan and preview pictures<br/>Claude"]:::ai
    L["Placement and routing<br/>me, plus scripted stages I approved"]:::human
    DRC["KiCad 10 DRC in CI"]:::tool
    V["Independent review<br/>Claude, separate session"]:::ai
    F["Fix, accept or reject each finding<br/>me"]:::human
    O["Order"]:::human

    R --> M --> S --> ERC --> P --> L --> DRC --> V --> F --> O
    M -. results .-> R
    ERC -. errors .-> S
    DRC -. violations .-> L
    F -. layout items .-> L
```

## The loop

There is no KiCad plug-in involved. My local KiCad folder was the working copy; Claude worked on files and
handed them back. This loop repeated for each stage of the layout:

```mermaid
flowchart LR
    classDef ai fill:#DCEBFA,stroke:#1F77B4,color:#0B2545
    classDef human fill:#DFF3E1,stroke:#2CA02C,color:#12351A
    classDef tool fill:#EEEEEE,stroke:#888888,color:#222222

    C["I save and close KiCad<br/>my save is committed first"]:::human
    A["Claude reads the board file<br/>plans the stage, draws a preview"]:::ai
    G["I approve or change the plan"]:::human
    W["Claude's script writes the stage<br/>own geometry check"]:::ai
    D["Reopen, refill zones,<br/>KiCad DRC"]:::tool
    T["I fix or reject,<br/>and state the rule"]:::human

    C --> A --> G --> W --> D --> T --> C
```

Rules I kept through the project:

1. **KiCad DRC is the authority.** Claude's own clearance check treated round pads as square and over-reported;
   KiCad 10 DRC (local or in CI) decided.
2. **My save goes into git before any scripted edit, and one session edits the board at a time.** Nothing of mine
   was overwritten.
3. **A preview picture and my approval before each scripted stage.** Placement, crossings and ground vias were
   each shown as a plan first.
4. **The schematic and the board must agree after every change.** Each scripted change ended with a netlist
   comparison showing 0 differences.
5. **Safety limits live in code.** The LED current cap and the 3-flashes-per-second limit are enforced in the
   firmware and checked by `safety_report.py` in CI, not left to a comment.

## 1. Light and power models

Before any copper: how many LEDs, how far apart, and how far from the diffuser, so the band glows as one surface.
These are models, not measurements; the reflectances and wall thickness are assumptions until a printed coupon is
measured.

| Plan (model) | Plan (model) |
|---|---|
| ![LED spacing model](img/01_led_spacing_model.png) | ![36-LED layouts](img/01_led_layouts_36.png) |
| Dot visibility against the LED-to-shell gap. More gap blurs the dots but bleeds into neighbours. | Grid, staggered grid and spiral for the first, 36-LED board. |
| ![16-LED candidates](img/01_led_final_16.png) | ![12 + 4 rings](img/01_led_rings_12_4.png) |
| The same model ranking 16-LED layouts after I cut the count. | The 12 + 4 ring I chose. It is on the ordered board. |

![LED rail switch-on](img/01_led_rail_switch_on.png)

SPICE (ngspice) of the LED supply switch at switch-on, with and without a gate capacitor. Simulated result: about
8.8 A inrush without it, 0.23 A with 100 nF and 10 kΩ. The capacitor is on the schematic. Source:
[`hardware/RevA/Computations/led_rail`](../../hardware/RevA/Computations/led_rail). Not measured yet.

## 2. Schematic drafting

I chose the parts and the protection: BQ21040 charger with a cell NTC, PTC fuse, P-FET reverse protection, the
JST-PH cell connector, 16 LEDs, no IMU or colour sensor. Claude drew the sheets from those decisions with its
drafting script, and each draft had to pass a netlist comparison (drawn netlist equal to the intended one) before I
saw it. ERC was then run in KiCad 10 in CI.

| Released schematic |
|---|
| ![Power sheet](../../hardware/RevA/Images/schematic_RevA-2.png) |
| Power sheet, page 2 of [`Schematic/SoloPix_RevA.pdf`](../../hardware/RevA/Schematic/SoloPix_RevA.pdf), exported by `Scripts/export_outputs.sh`. |

## 3. The first board: 38 × 48 mm, 36 LEDs (not built)

The first board (revs A1 to A10) had 36 LEDs, an IMU and a colour sensor. Claude placed and routed it with scripts,
in stages I approved. Routing took 10 h 29 min of wall-clock time, from the first stage to every net joined
(9 Dec 22:32 to 10 Dec 09:01 UTC, measured). I
rejected the first routing outright, retouched the rest by hand, and set most of the routing rules that RevA used:
0.25 mm grid, pad entry centred and square or at a corner 45°, no bend over 90°, continuous traces, one ground via
per pad. I set this board aside on 10 Dec because it was too big and too costly for a first product. None of it was
ordered.

| Plan | Plan |
|---|---|
| ![Outline and LEDs](img/02_board_outline_top.png) | ![Top, ground vias](img/02_board_top.png) |
| Outline with the 36 LED footprints. | Top side with ground vias. |
| ![Bottom side](img/02_board_bottom_view.png) | ![Crossing plan](img/02_crossing_plan_A9.png) |
| Bottom from below; yellow = cell area. | Which signals cross which, and on which layer. |
| ![USB crossings](img/02_usb_crossings_A9.png) | ![Top routing](img/02_top_routing_A9.png) |
| Eight nets hop over the USB pair on layer 2. | LED power rings and data chain, scripted. |
| ![Bottom routed](img/02_bottom_routed_A10.png) | ![Bottom sweep](img/02_bottom_sweep_A10.png) |
| Bottom layer as the router left it (A10). | After a sweep onto the 0.25 mm grid along my hand-edited paths. |
| ![Silkscreen, bottom](img/02_silkscreen_bottom_view.png) | ![Reference placement](img/02_silkscreen_refs_A10.png) |
| Net names on the test points. The old project name shows on this board. | Designator placement, the pass I called messy. |

## 4. RevA placement and routing

A clean restart: a 35 × 44 mm rectangle that a fab can V-cut, 16 LEDs, one cell under the module. The split of the
work on this board:

| Stage | Who |
|---|---|
| Outline, mounting holes, V-cut edges, which parts are mechanically fixed | me |
| LED ring placement, LED data chain on top, ground vias | Claude, scripted, from my rules |
| Passives around the module, mic and buttons (step 1) | Claude, scripted |
| Charger, MOSFET and LDO blocks (step 2) | Claude laid them out off-board as blocks; I placed them on the board |
| USB pair (0.2 mm, own rule), top-layer LED capacitors | Claude, at my request |
| Remaining routing, "layout is done" (11 Dec 03:53 UTC) | me |
| ERC/DRC clean-up, zone refill, teardrops | Claude; DRC 0 in KiCad 10 |

Plan against built. The built pictures are KiCad renders of
[`SoloPix_RevA.kicad_pcb`](../../hardware/RevA/SoloPix_RevA.kicad_pcb), made by `Scripts/export_outputs.sh`
(commit 61dc368) from the board at 8f2192d, the version the fab package was exported from. The ordered Gerbers
are in [`Manufacturing/Fabrication/SoloPix_RevA_GERBERS.zip`](../../hardware/RevA/Manufacturing/Fabrication/SoloPix_RevA_GERBERS.zip).
A later edit to the board file (8d207c8, 13 Dec) changed silkscreen and mask only and is not on the ordered boards.

| Plan | Built |
|---|---|
| ![First top placement](img/03_placement_first_top.png) | ![RevA top render](../../hardware/RevA/Images/render_RevA_top.png) |
| First placement preview: red = top, blue = bottom, green = vias, brown = LED data chain. | Top, as ordered. |
| ![Step 1, bottom](img/03_step1_bottom.png) | ![RevA bottom render](../../hardware/RevA/Images/render_RevA_bottom.png) |
| Step 1: the fixed parts on the bottom (module, USB-C, buttons, mic, cell connector). | Bottom, as ordered, with the art added later. |

| Plan | Plan |
|---|---|
| ![First bottom placement](img/03_placement_first_bottom.png) | ![Step 2 blocks](img/03_step2_blocks.png) |
| Bottom of the first placement, with antenna keep-out and cell area. | Step 2: charger, switches and regulator as blocks off the board, pads coloured by net, inputs and outputs marked. |
| ![LED capacitors](img/03_led_caps.png) | ![LED capacitor vias](img/03_led_cap_vias.png) |
| LED decoupling capacitors on the top layer, beside their LEDs. | Each capacitor's ground goes straight down its own via. |
| ![USB route](img/03_usb_route.png) | ![USB, zoomed out](img/03_usb_diag.png) |
| USB D+ and D− as a 0.2 mm pair, connector to module. | Same route, zoomed out. The first version hopped D+ through two vias (see Mistakes). |
| ![TH1 keep-out](img/03_th1_keepout.png) | ![Bottom render, all parts](img/03_bottom_rotated.png) |
| 0.5 mm pour keep-out round the cell thermistor TH1, so it reads the cell, not the charger's ground pour. | Bottom with every part placed, before the silkscreen art. |
| ![J2 model](img/03_j2_model.png) | ![J2 close-up](img/03_j2_closeup.png) |
| Cell connector with its 3D model, to check the plug clears the edge. | Connector polarity marks. |

## 5. Review and release

When I called the layout done, a separate Claude session reviewed the schematic and board for return paths and
power distribution against the datasheets. It found no blocker and eight should-fix items, including: TH1 3.6 mm
from the charger, three pad-to-track gaps of 0.09 mm against JLCPCB's 0.10 mm, no way to reset the module with the
cell fitted, and the full-white LED current plus radio current at the fuse's hold rating. I fixed four of the six
layout items, accepted TH1 at 5.4 mm with a bring-up check of the TS pin, and the LED current cap went into the
firmware. KiCad 10 ERC and DRC were 0 in CI before the order.

## 6. Silkscreen and renders

Claude drew the silkscreen art to my direction; I picked from options and corrected it. The pixel-art silkscreen
on the ordered board was added on 12 Dec (commits cf03af0 to 8f2192d).

| Plan | Plan |
|---|---|
| ![Logo mockup](img/04_logo_mockup.png) | ![Logo close-up](img/04_logo_closeup.png) |
| Wordmark mock-up between the LEDs. | Wordmark next to the LEDs. |
| ![Flow line](img/04_flow_line.png) | ![Flow line, whole board](img/04_flow_top.png) |
| A line with arrows along the LED data chain. | The flow line round the board (later replaced). |
| ![Mic label options](img/04_mic_label_options.png) | ![Bottom silkscreen](img/04_bottom_silk.png) |
| Two ways to mark the microphone hole. | Bottom silkscreen layer alone. |

KiCad renders saved through one session on 11 Dec 2026, each one a saved step:

![Top renders](img/05_render_evolution_top.png)
![Bottom renders](img/05_render_evolution_bottom.png)

| | |
|---|---|
| ![Iso render](img/05_render_iso.png) | ![Cell, iso](img/05_iso_cell.png) |
| Top, before the pixel art. | With the 500 mAh cell model and plug, to check stack height. |
| ![Cell, alternative](img/05_iso_cell_alt.png) | ![Two RevA boards](../renders/two_boards.jpg) |
| Same check with a different cell model. | Blender render; the board textures were built from the ordered Gerber package (commit 3d59da8). |

### Plates from the board file (11 Dec, before the final changes)

Drawn from the board file on 11 Dec 2026 (07:15 UTC) in one style, before the debug pads, the rounded corners and
the pixel art were added, so they are not the ordered board. The plotting script was not kept.

| | |
|---|---|
| ![Plate 1](img/07_plate_01_placement_top.png) | ![Plate 2](img/07_plate_02_bottom_view.png) |
| Placement: red = top, faint blue = bottom, green = vias, amber = LED data. | Bottom from below, mirrored. |
| ![Plate 3](img/07_plate_03_led_chain.png) | ![Plate 5](img/07_plate_05_net_map.png) |
| The 16 LEDs in data order. | Every track coloured by what it carries. |
| ![Plate 4](img/07_plate_04_copper_layers.png) | ![Plate 6](img/07_plate_06_silkscreen.png) |
| The four copper layers. | Silkscreen before the pixel art. |

## 7. Firmware: simulation against the breadboard

Claude wrote the firmware and a simulator that runs it on a PC with synthetic audio; CI runs the simulator gates
on every change. The pairs below set a simulated result next to one measured on the breadboard prototype. Details:
[`firmware/tools/DESIGN_NOTES.md`](../../firmware/tools/DESIGN_NOTES.md), section 10.

| Check | Simulated | Measured on the breadboard |
|---|---|---|
| Noise gate in a quiet room | 0–1 % open on hiss, rumble and fan | open 3 % of the time (95 % before the level floor was added) |
| Tempo lock, house 124 BPM, laptop speaker (9 Dec 2026) | — | locked 124.1; light pulse on camera 122.9 BPM |
| Tempo lock at 10–20 dB over a laptop fan, 5 tracks (9 Dec 2026) | — | all correct, lock in 0.3–2.7 s |
| CPU per 8 ms frame | — | ~3.1 ms average, worst 7.1–7.6 ms (dev kit) |

Raw device-mic recordings with their true beat times are in
[`firmware/tools/captures/`](../../firmware/tools/captures). The simulation below is labelled as such everywhere it
appears:

![Software simulation of the three looks](../sim/sim_looks.gif)

*Software simulation, not a recording: the firmware's code, with its safety limits, drawn at the RevA LED
positions.*

The simulator also caught a safety problem before any board existed: the ripple look flashed the whole band up to
11 times a second. The firmware now caps whole-band flashes at 3 per second (`power::FlashLimiter`, commit 244efa1),
and `safety_report.py` checks every look and brightness in CI.

## Mistakes the AI made

Real examples from this board, in the order they happened.

| What | Effect | What caught it |
|---|---|---|
| Firmware assumed 0.35 mA idle and 5 mA per colour per LED; the datasheet says up to 0.6 mA and 12 mA | Optimistic runtime table | Claude, reading the LED datasheet |
| Said USB D+ could back-feed VBUS through the TVS part | False alarm | Me |
| Own clearance check treated round pads as square | Reported clearance errors that did not exist | Me, and KiCad DRC |
| Promised the GPIO re-assignment would remove most layer-2 runs | Only 140 → 106 mm | Claude's own measurement after routing |
| Router ended tracks inside pads but off centre (28 pads) | Bad pad entries, poor teardrops | Me |
| Placed R403 and R404 inside the module courtyard; never ran a courtyard check | Courtyard overlap | Me, from a screenshot |
| Proposed moving two EN parts to line up the I2C pull-ups | Geometrically impossible; my decision was wasted | Claude, on the next pass |
| Branches met tracks mid-segment with no shared point; 29 duplicate pieces | I could not select a whole trace | Me |
| First silkscreen pass: random positions, mixed directions, labels on vias | Messy silk | Me |
| Ripple look flashed the whole band up to 11 times a second | Over the 3 per second photosensitivity limit | Claude's simulator |
| Two wrong 3D models (2020 LED shown with the 5050 body; wrong USB-C) | Wrong 3D view and fit checks | A later model inventory |
| 5 tracks touching other nets and 5 rear mask bridges | DRC errors | KiCad 10 DRC in CI |
| USB-C D+ joined on the same side as D−, forcing a layer hop through 2 vias | Needless vias on the USB pair | Me: the earlier board routed it on one layer |
| Decoupling capacitors sharing ground vias | Weaker high-frequency return | Me |
| TH1 placed 3.6 mm from the charger | Charging likely to pause on charger heat | The independent review |
| Then advised moving TH1 10 mm away, though it already sat under the cell | Wrong fix; the problem was the shared ground pour | Me, asking what TH1 measures |
| Its project rules file took JLCPCB's 0.09 mm track minimum as the clearance floor for all copper, pads included | Three 0.09 mm pad-to-track gaps passed DRC, below JLCPCB's 0.10 mm pad-to-track minimum; floor raised to 0.10 mm | The independent review |
| "Antenna Area" footprint text printed in the Gerbers but hidden in KiCad's 3D view | Unwanted silkscreen | A render built from the Gerbers |

The pattern: its arithmetic on files it could read was reliable, and its claims about how a layout looks or
behaves in KiCad were not. It could not see the board in KiCad 10, so most layout mistakes were caught by me
looking, or by KiCad DRC.

## What I would do the same way next time

1. Commit my own save before any scripted edit, and keep one session on the board at a time.
2. Ask for a preview picture of every scripted stage, and approve it before anything is written.
3. State a rule the moment I correct something (grid, pad entry, one via per pad), so the next stage follows it.
4. Run a separate review session after the layout, against the datasheets, and make each finding a fix or an
   accepted risk with a bring-up check.
5. Put every safety limit in code with a test, and run the tests in CI.

## Reproducing the pictures

- Plan and preview pictures are the files Claude produced during the design, unmodified.
- Built board views are KiCad renders from `hardware/RevA/Scripts/export_outputs.sh`. The schematic picture is a
  page of `hardware/RevA/Schematic/SoloPix_RevA.pdf`.
- The ordered fab package (Gerbers, drill, JLCPCB BOM and positions, exported 12 Dec from 8f2192d) is in
  [`hardware/RevA/Manufacturing/`](../../hardware/RevA/Manufacturing). Its solder-mask layers match the board at
  8f2192d exactly, so the built renders can be checked against it.
