# SoloPix RevA enclosure (current draft)

**Concept stage.** Drawn to the RevA board file and a 500 mAh pouch cell, but not printed or fitted yet. Target:
Bambu A1 Mini, PETG, one material, no supports.

![Concept render: exploded view with board, cell and strap](images/exploded.jpg)

*Concept render, not a printed part.*

| Closed, lit | Side | Open |
|---|---|---|
| ![Concept render, lit](images/closed_lit.jpg) | ![Concept render, side](images/side.jpg) | ![Concept render, open](images/open.jpg) |

The lit view shows where the 16 LEDs sit behind the frosted shell; it is an illustration, not an optical measurement.

`model/`: `top.stl` and `bottom.stl`, each in print orientation.

## How it goes together
- **Bottom cover** prints flat on the bed. It holds the cell on a pocketed seat, four posts with pegs through the
  board's 3.4 mm holes, a snap lip on each long side, the two button tongues and the USB-C tunnel.
- **Top cover** prints seam-down. Thin inner walls carry the dome and land on the board, clamping it onto the posts.
  The seam sits at the board's top face.
- **Strap:** a fabric ribbon runs under the flat back and leaves through an angled slot in each end. It never enters
  the electronics cavity.
- **Buttons:** a 0.8 mm cantilever tongue in the wall with a rod to each side switch.
- **Mic:** a 1.0 mm hole in a shallow dimple, with a gasket ring to the board.
- **Light:** the whole frosted shell is the diffuser. LED to cover is 3.0 to 4.0 mm.

## Numbers (estimates)
| | Value |
|---|---|
| Plan | 47.0 x 57.9 mm |
| Height | 17.3 mm crown, 14.0 mm edge, flat back |
| Stack | floor 1.2, cell seat 2.0, board underside 10.2, seam 11.2 mm |
| Shells (PETG) | bottom 8.8 g + top 4.9 g = 13.7 g |
| Whole unit | about 29 g with the cell (about 10 g) and board (about 5 g) |
| Cell pocket | 37.5 x 29.6 x 5.5 mm, fits a 29 x 36 x 4.75 mm and a 26.5 x 36.9 x 5.0 mm cell with swell room |
| Interference check | no overlap between case, board, cell, module, connectors, switches, LEDs |

## Open items
- **Cell fit:** the board leaves only 29.6 mm between the battery connector and the antenna strip. Measure the real
  cell before printing.
- **Top-cover centre panel** spans about 20 mm between walls, more than the 10 mm a clean bridge wants. Watch for sag.
- **Inner walls may show** as faint lines through the frosted shell when lit.
- **USB-C tunnel** is 13.0 x 7.2 mm, sized from the spec's largest plug boot (recalled, still to be checked).
- **bottom.stl** has 4 non-manifold edges at the button tongues. Bambu Studio repairs them on import.
- Test coupons (button tongue, snap lip strip, USB-C gauge) come before the first full print.
