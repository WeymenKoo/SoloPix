# SoloPix RevA enclosure: mockup v6 (frosted puck)

**Mockup heading toward printable, not final CAD.** Target: Bambu A1 Mini, PETG, fine layers. There are no tolerances,
no snap bead geometry and no slicer test yet. The scripts that made it live outside the repo (project files,
`enclosure/src/`).

![Concept render: off, USB-C end, USB-C end with ribbon, back, button side, lit (illustration)](preview.png)

*Concept render, not a printed part.* The lit view is an illustration of where the 16 LEDs sit, not an optical simulation.

`model/`: `top.stl`, `bottom.stl`, each in print orientation.

## v6 changes (owner, 2026-12-11)
- **USB-C opening.** A plain obround tunnel, 13.0 x 7.2 mm, with a 0.8 mm rounded lip. No funnel. It is sized for the
  largest plug boot the USB Type-C spec allows (12.35 x 6.5 mm, recalled from the spec and still to be checked against
  it) plus 0.35 mm a side, so any compliant cable fits. It cannot be as small as a phone's port: the receptacle sits
  about 4.5 mm inside the round outline, so the cable's boot has to enter the tunnel.
- **0.8 mm thicker** (back wall 2.0 mm), with the ribbon slots at 40 degrees. That leaves a clean band of shell between
  the strap slot and the USB-C opening. Edge 14.0 mm, crown 17.3 mm.

## From v5
- **Frosted all over.** One matte translucent shell is the diffuser: no separate LED windows, one material. The gap from
  LED to cover is 3.0 to 4.0 mm.
- **No strap tabs.** The ribbon lies under the flat back and leaves through an angled slot (20.8 x 1.5 mm) in each end.
  It never enters the electronics cavity.

## Numbers (estimates)
| | Value |
|---|---|
| Plan | 47.0 x 57.9 mm |
| Height | 17.3 mm crown, 14.0 mm edge, flat back |
| Shell mass (PETG, solid walls) | top 5.3 g + bottom 12.1 g = 17.4 g |
| Whole unit | about 32 g: shells 17.4, cell about 10 (500 mAh class), assembled board about 5 |
| Reference | a 2-LED coin-cell band is 24 g (its maker's figure) |

Weight levers: pocket the 2.0 mm back wall from inside where nothing needs it (about 3 g), core the solid end blocks
(about 2 g), 1.2 mm side walls (about 2 g), and a 250 to 300 mAh cell (about 4 g).

## Carried over from v4
- Two-part sandwich, seam at the board's top face. A snap lip on the long sides, with a pry notch at the antenna end.
  Four pegs go through the board's 3.4 mm holes.
- Buttons: a 0.8 mm horizontal cantilever tongue with a 1.6 mm teardrop rod to each side switch (about 2.4 N for 0.3 mm
  plus the switch force, about 1.3 % strain, estimated).
- Mic: a 1.0 mm hole in a 7 mm dimple, with a gasket ring to the PCB and an optional hydrophobic mesh. Resonance is about
  17 to 18.5 kHz against an 8 kHz audio band.
- Printing: the bottom cover prints flat with no supports. The inside of the top dome still needs support.

## Open items for the board thread
- Centre USB-C J1, or let it overhang further, so the port can sit flush.
- Round the board corners (and move the peg holes in) to shrink the case to about 43 x 54.
