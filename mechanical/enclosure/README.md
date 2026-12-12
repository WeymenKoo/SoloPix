# SoloPix RevA enclosure (current draft)

**Concept stage.** Drawn to the RevA board file and a 500 mAh pouch cell, but not printed or fitted yet. Target:
Bambu A1 Mini, 0.4 mm nozzle, PETG, one material, no supports. The bottom cover has been reworked for printing and
checked layer by layer; the top cover is still the earlier draft.

![Concept render: exploded view with board, cell and strap](images/exploded.jpg)

*Concept render, not a printed part.*

| Closed, lit | Side | Open |
|---|---|---|
| ![Concept render, lit](images/closed_lit.jpg) | ![Concept render, side](images/side.jpg) | ![Concept render, open](images/open.jpg) |

The lit view shows where the 16 LEDs sit behind the frosted shell; it is an illustration, not an optical measurement.

`model/`: `top.stl` and `bottom.stl`, each in print orientation. The renders above predate the bottom-cover rework
(buttons, strap slots); the plain view below is the current `bottom.stl`.

![Bottom cover as modelled, four views](images/bottom_print_views.png)

## Printing the bottom cover
Flat back on the bed, as exported. PETG, 0.2 mm layers, 3 walls, 5 top and bottom layers, 20 % gyroid, Arachne walls,
no supports, no brim, elephant-foot compensation 0.15 mm. About 8 g.

Checked on the mesh: one watertight body, 47.0 x 57.3 x 13.7 mm, no face steeper than a 45 degree overhang, nothing
that starts in the air. One exception is accepted: under the USB-C tunnel the strap slot ends in a flat strip
11 mm long and 2 mm deep, printed as a bridge between its two ends.

## How it goes together
- **Bottom cover** prints flat on the bed. It holds the cell on a pocketed seat, four posts with pegs through the
  board's 3.4 mm holes, a snap lip on each long side, the two button tongues and the USB-C tunnel. The post beside
  the battery connector is cut back so the cell plug's wires can leave the plug.
- **Top cover** prints seam-down. Thin inner walls carry the dome and land on the board, clamping it onto the posts.
  The seam sits at the board's top face.
- **Strap:** a fabric ribbon runs under the flat back, climbs a 45 degree slot in each end, passes over a strap bar
  and leaves through the end. It never enters the electronics cavity. The slot is 20.8 x 1.5 mm: ribbon up to about
  1 mm thick.
- **Buttons:** each is a strip of the side wall, two lines thick and as tall as the wall, cut free along the floor
  and at one end. It stands on the bed while printing and bends sideways, along the layers. A rib with a 45 degree
  underside carries the push to the side switch.
- **Mic:** a 1.0 mm hole in a shallow dimple, with a gasket ring to the board.
- **Light:** the whole frosted shell is the diffuser. LED to cover is 3.0 to 4.0 mm.

## Numbers (estimates)
| | Value |
|---|---|
| Plan | 47.0 x 57.9 mm |
| Height | 17.3 mm crown, 14.0 mm edge, flat back |
| Stack | floor 1.2, cell seat 2.0, board underside 10.2, seam 11.2 mm |
| Shells (PETG) | bottom 8.2 g + top 4.9 g = 13.1 g |
| Whole unit | about 29 g with the cell (about 10 g) and board (about 5 g) |
| Cell pocket | 37.5 x 29.6 x 5.5 mm, fits a 29 x 36 x 4.75 mm and a 26.5 x 36.9 x 5.0 mm cell with swell room |
| Above a 4.75 mm cell | 3.45 mm to the board, 1.05 mm to the radio module's can (0.75 mm of that is swell room) |
| Interference check | no overlap between case, board, cell, module, connectors, cell plug and wires, switches, LEDs |

## Open items
- **Cell fit:** the board leaves only 29.6 mm between the battery connector and the antenna strip. Measure the real
  cell before printing.
- **Insulate the cell top:** the module's metal can and bare ground copper sit over the pouch. Put a layer of
  polyimide tape or fish paper on the cell's top face.
- **Button feel** is a calculation (about 4 N), not a measurement. The tongues bend across 8 mm; check them on the
  first print before trusting the numbers.
- **Strap bar** is about 1.5 to 2 mm wide and 2.4 mm tall. Fine for wearing; a hard yank on the ribbon has not been tested.
- **Left snap lip** is short (12 mm, between the two buttons). The right side carries the full 35 mm.
- **Top cover** is the earlier draft and has not been through the same print check. Its centre panel spans about
  20 mm between walls, more than the 10 mm a clean bridge wants, and its inner walls may show when lit.
- **USB-C tunnel** is 13.0 x 7.2 mm, sized from the spec's largest plug boot (recalled, still to be checked).
