# Computations

Simulations and studies behind design decisions. Each folder has its inputs and saved results.

| Folder | Question | Tool |
|---|---|---|
| [`led_rail/`](led_rail) | Can the LED rail be switched straight from the cell without browning out? Inrush, VBAT dip, drop | ngspice |
| [`led_spacing/`](led_spacing/results) | How many LEDs, and where? Optical model of LEDs under a white diffuser; result: the 12 + 4 ring layout | Python (numpy, matplotlib) |
