# SoloPix RevA

A sound-reactive LED wristband board: an ESP32-C3 module listens through one I2S microphone and drives 16 addressable LEDs,
from a 1S LiPo cell charged over USB-C. Kept deliberately simple: no IMU, colour sensor or I2C bus. Kept for safety:
resettable fuse, cell thermistor, reverse-polarity P-FET.

![Photo of two assembled RevA boards from above, LED side and component side](../../docs/photos/revA_pair_top.jpg)

The same two sides as KiCad renders:

![Top](Images/render_RevA_top.png) ![Bottom](Images/render_RevA_bottom.png)

> **Status: assembled, bring-up next.** Ordered 12 December 2026, arrived the same month; no RevA test results are published yet. ERC and DRC (with schematic parity) pass with
> 0 violations (kicad-cli 10, 2026-12-11).
>
> **Who did what.** Designed by Weymen Koo: requirements, parts, topology, limits, placement of the power section, most of the
> routing and every sign-off. Claude (AI) drafted the schematic from those decisions, and by script placed the LEDs and the first
> passives and routed the LED data chain, the ground vias and the USB pair. Stage by stage:
> [`docs/ai-workflow`](../../docs/ai-workflow/README.md#4-reva-placement-and-routing).

## Schematic

Five A3 sheets; the full PDF is [`Schematic/SoloPix_RevA.pdf`](Schematic/SoloPix_RevA.pdf).

| | |
|---|---|
| [![Top](Images/schematic_RevA-1.png)](Images/schematic_RevA-1.png) | [![Power](Images/schematic_RevA-2.png)](Images/schematic_RevA-2.png) |
| 1. Top: sheet links and rails | 2. Power: USB-C, charger, cell, 3V3, LED rail switch |
| [![MCU](Images/schematic_RevA-3.png)](Images/schematic_RevA-3.png) | [![Audio](Images/schematic_RevA-4.png)](Images/schematic_RevA-4.png) |
| 3. MCU: ESP32-C3, buttons, test pads | 4. Audio: ICS-43434 microphone |
| [![LEDs](Images/schematic_RevA-5.png)](Images/schematic_RevA-5.png) | |
| 5. LEDs: 16 x WS2812B-2020, one chain | |

## Specifications

| Parameter | SoloPix RevA |
| --- | --- |
| MCU | ESP32-C3-MINI-1-N4 (Wi-Fi, BLE). N4 is NRND; the drop-in N4X (chip v1.1, needs an ESP-IDF release that supports v1.1) had 0 stock at JLCPCB on 2026-12-11 (C50390200), so N4 stays until it does |
| Audio input | ICS-43434 I2S MEMS microphone |
| LEDs | 16 x WS2812B-2020 (12 outer ring + 4 centre), one data chain |
| Power | 1S LiPo, 500 mAh class (503035), BQ21040 linear charger, RT9080 3.3 V LDO |
| Connectors | USB-C (HRO TYPE-C-31-M-12, power and USB-serial/JTAG), JST PH 2-pin cell connector |
| Controls | PWR and MODE buttons (MODE on IO9 doubles as the download button) |
| Board | 35 x 44 mm, 4 layers, 1.0 mm, white mask, JLCPCB rules |
| Mounting | 4 x 3.4 mm non-plated holes, 3 mm from the corners (nylon screws or printed pegs) |

## Open it

KiCad 10 or newer. Clone the repository and open `SoloPix_RevA.kicad_pro`. Nothing else to install: every symbol, footprint and
3D model the design uses is inside this folder and referenced through `${KIPRJMOD}`, so it does not depend on KiCad's own
libraries or on anyone's machine. The project tables (`sym-lib-table`, `fp-lib-table`) add one library each, `SoloPix`.

## Directory structure

```
hardware/RevA
├── SoloPix_RevA.kicad_pro / .kicad_sch / .kicad_pcb / .kicad_dru   # KiCad project (top sheet + 2_power, 3_mcu, 4_audio, 5_leds)
├── sym-lib-table, fp-lib-table   # project library tables, ${KIPRJMOD} paths only
├── Computations                  # LED spacing study, LED rail switch SPICE (ngspice)
├── Docs                          # pin map for the firmware, LED position and chain table
├── Images                        # LED layout, renders
├── Logos                         # silkscreen artwork sources (footprints in lib/lib_fp/SoloPix_Art.pretty)
├── Manufacturing                 # generated: BOM, CPL, Gerbers, drill, ERC/DRC reports (see Manufacturing/README.md)
│   ├── Assembly
│   └── Fabrication
├── STEP                          # generated: 3D model of the assembled board
├── Schematic                     # schematic PDF
├── Scripts                       # output export, JLCPCB file conversion, 3D model generators, designator placement
└── lib
    ├── 3d_models                 # component 3D models, with source and licence of each (lib/3d_models/README.md)
    ├── lib_fp                    # footprint libraries SoloPix.pretty, SoloPix_Art.pretty (logos)
    └── lib_sym                   # symbol library SoloPix.kicad_sym (each part has MPN and LCSC fields)
```

## Outputs

`bash Scripts/export_outputs.sh` (needs `kicad-cli` 10) writes the schematic PDF, BOM, pick-and-place, JLCPCB BOM/CPL,
Gerbers and drill (zipped), board STEP, renders and ERC/DRC reports. GitHub Actions runs the same script on every push that
touches this folder (`.github/workflows/hardware-outputs.yml`) and attaches the files to the run.
Check part rotations in JLCPCB's placement preview before ordering.

## Firmware

[`firmware/`](../../firmware) in this repository (PlatformIO). Pin map for this board: [`Docs/PIN_MAP_RevA.md`](Docs/PIN_MAP_RevA.md).
The firmware runs on the breadboard prototype today; its `Board.h` has no RevA target yet.

## Design notes

Board (2026-12-10): 35 x 44 mm rectangle for V-cut panels; the USB-C edge is milled so the connector can sit 1.3 mm proud. Keep copper at least 0.4 mm from the V-cut lines.
Four 3.4 mm non-plated holes 3 mm in from the corners (nylon screws or printed pegs; the top two are in the antenna strip: no metal).
Height set by the cell: a 500 mAh 503035-class pouch (29 x 36 x 4.75 mm) across the board, on the module can, plugged
into J2, a JST PH side-entry header (XYECONN XY-S2B-PH-SM4-TB, C54582899) beside the USB-C. Pin 1 = + (SparkFun / Adafruit
convention): meter every cell plug first.
Cell connector (2026-12-11): J2 at (21.0, 39.35) mm, turned -90 so the opening faces the right edge, pins next to the USB-C.
It is the only spot in the 8.5 mm strip under the cell that keeps the plug on the board: facing the USB-C puts the pins on H4,
facing down puts the plug 5.4 mm past the USB edge. Costs: the cell must nest at y 6.0 to 35.0 (0.5 mm nearer the module than
first assumed; 0.35 mm left to the header body), its PCM end goes on the right, and H4 must carry a peg, not a screw head or nut,
under the plug's wires. VLED bulk caps C15/C16 sit at the end of the lane J2, fuse, reverse FET, Q2 (x 16 to 24, y 28 to 34,
under the cell, parts up to 2.4 mm): VLED pads face that lane over solid top VLED pour, GND pads face right.
On the board: module, USB-C, ESD, CC resistors, buttons, cell connector, microphone, 16 LEDs and their capacitors. The rest waits
beside the board for hand placement. LED data chain drawn on top; VLED pour checked to stay one piece.
Stack: L1 LEDs and a VLED pour, L2 GND and +3V3 pours, L3 GND plane (carries the +3V3 ring today; review S4 moves it to L2), L4 parts with GND, +3V3 and VLED pours. Zones keep 0.3 mm from other
nets; copper keeps 0.5 mm from the edge (battery nets excepted, `.kicad_dru`). Vias 0.3 / 0.6 mm, tented.

## Scripts

| Script | What |
|---|---|
| `Scripts/export_outputs.sh` | all manufacturing and documentation outputs (KiCad 10 `kicad-cli`) |
| `Scripts/jlc_files.py` | BOM and position files to JLCPCB's upload columns (called by the export script) |

## Licence

Hardware design files in this folder: [CERN-OHL-S-2.0](../LICENSE) (strongly reciprocal). Third-party 3D models keep their own
licences, listed in `lib/3d_models/README.md` (KiCad and Espressif libraries: CC-BY-SA 4.0 with the KiCad design exception).
