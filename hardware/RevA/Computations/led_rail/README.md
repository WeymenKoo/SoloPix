# LED rail straight from the cell: switch-on and drop

Asked for on 2026-12-09 with the decision "direct from cell + P-FET, but run a sim".
Circuit: AO3401A high-side switch (Q2), 100k gate-to-source (R9), 10k from the gate to the AO3400A driver (R8, Q1),
100 nF gate-to-drain (C5). Schematic sheet 2, block "LED rail switch".

## Files

| File | What it answers |
|---|---|
| `01_led_rail_switch.cir` | Inrush and VBAT dip at switch-on; rail voltage under load; gate drive. Every promised number is a `.meas` |
| `results/` | Corner run in ngspice: `corners.csv`, `corners.txt`, `fig1_switch_on.png` |

Run: `ngspice 01_led_rail_switch.cir`. In LTspice: open `01_led_rail_switch.cir` and run; un-comment a `.step` line for a sweep.
**Checked in ngspice 42 only.** The netlist uses syntax LTspice also accepts, but it was not opened in LTspice, and there is no `.asc`
schematic (your package format asks for one): I could not open LTspice here to prove a drawn one, so I did not ship an unproven file.

## Results (ngspice, 2026-12-09)

| # | Statement | Evidence |
|---|---|---|
| 1 | Without C5 the switch-on pulls 6 to 13 A from the cell and VBAT dips 1.3 to 2.1 V: the MCU browns out or the cell's protection trips | `corners.txt` rows `CM=1p`, Fig. 1 red |
| 2 | With C5 = 100 nF and R8 = 10k: inrush 0.23 A, VBAT dip 19 / 39 / 67 mV at 0.10 / 0.20 / 0.35 ohm cell path; rail 0.4 to 3.0 V in 0.85 ms, fully up about 1.7 ms after IO1 (LED_EN) goes high | rows `CM=100n`, Fig. 1 blue |
| 3 | 47 nF still holds the dip under 125 mV; 10 nF does not (0.14 to 0.43 V). So a 100 nF part that loses half its value is still fine | rows `CM=47n`, `CM=10n` |
| 4 | Switch drop is 6 to 29 mV from 80 to 350 mA, typical and worst-case FET, cell 3.4 to 4.2 V. The cell path, not the FET, sets the rail | rows `drop ...` |
| 5 | Gate drive is -0.91 x VBAT (-3.0 V at a 3.4 V cell): inside the AO3401A's rated -2.5 V drive | column `VGS_ON` |

## What the simulation does not tell you

- **How the LEDs look below 3.7 V.** The WS2812B-2020 datasheet (V1.5, JLCPCB C965555) rates the supply 3.7 to 5.3 V. Result 4 says the
  rail is at 3.52 to 3.66 V with a 3.7 V cell, so roughly the lower half of the discharge is outside the datasheet. The LED model here
  is a current step with an assumed cut-off, not a WS2812. Bench test: one LED strip from a supply swept 4.2 to 3.3 V, white and blue.
- The cell path resistance (0.10 to 0.35 ohm) is assumed. Measure the cell with its protection board and connector.
- AO3401A is a VDMOS fit to four datasheet numbers (Vth, RDS(on) at -4.5 and -2.5 V, Ciss, Crss), not the vendor model.

## Derived requirements for the board

- C5 is not optional. Fit 100 nF X7R; never leave it off "to test".
- Firmware: IO1 (LED_EN) high, wait at least 5 ms, then send data. IO21 low before the rail comes up and before sleep.
- Data line (hand calculation, not simulated): 1 k in series with 25 pF gives a 55 ns edge (2.2 RC) against a 220 ns shortest pulse;
  the input threshold is 0.65 x VLED = 2.73 V at 4.2 V, driven from 3.3 V. With the rail off and IO21 high, the resistor holds the
  current into the first LED's input to (3.3 - 0.6) / 1k = 2.7 mA.
