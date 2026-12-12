# Silkscreen artwork

Silkscreen for SoloPix (white mask, black silk). All of the artwork is drawn as filled polygons straight on the
board, in four groups you can select in the PCB editor: "Pixel art top: silk", "Pixel art bottom: silk" and the two
"bare copper squares" groups. One 3 x 5 pixel alphabet (0.2 mm cells, 1.0 mm tall) is used for every label.

Bottom: SO / LO and P, I, X in blocks; a crowd of 0.55 mm pixels on a grid tilted 7 degrees that falls out of line
toward the middle; a ring of squares round each mounting hole; a pixel toucan perched above SO. The labels are part of
the graphic and stay next to what they name: PWR at SW1 and MODE at SW2 (knockout bars), test pads by signal name (3V3,
GND, VBAT, VLED, EN and the UART group 3V3/GND/IO9/RX/TX, each UART pad half-ringed in squares), NTC at TH1 with a small
flame, CHG at the charge LED D2, USB-C beside J1, and a knockout bar in front of J2 with + at pin 1 and a skull over the
- at pin 2. "REV A / 12.26 / BLEND / OUT." is the revision block. A QR code (version 1-M, 21 x 0.21 mm modules,
mirrored so it reads from the bottom) holds GITHUB.COM/WEYMENKOO; it was checked by decoding the render. Under the
module there is a line of text, in a slanted pixel-and-triangle alphabet, for whoever desolders it (the module
footprint's "Antenna Area" text was removed to make room). Designators are in the assembly drawing (`Docs/Assembly/`).

Top: SOLOPIX in blocks with a 45 degree extrusion, in the antenna strip; "DO NOT COVER" with an arrow at the mic port; a
box marks LED 1 (D3); a loose wire line, with one hopeless earbud-style knot between D5 and D9 and an unplugged pixel plug on a tail
after D18, traces the LED data chain D3 > D7 > D11 > D15 > D4 > D8 > D12 > D16 > D5 > D9 > D13 > D17 > D6 > D10 >
D14 > D18; a stamp "DESIGNED BY" with the name blocked out, and "FILE 12.2026".

Bare copper squares: 0.5 mm solder mask openings, on the top only over the solid VLED pour and on the bottom only
over the solid GND pour. Each is at least 0.5 mm from any via, track, pad or other net, and none is in the antenna
keep-out. They come out gold with ENIG and silver with HASL.

Checked for JLCPCB: lines >= 0.15 mm (the triangle tips in the text under the module are thinner), gaps >= 0.20 mm, 0.25 mm
from pads.

## Earlier artwork (not on the board any more)

| File | Notes |
|---|---|
| `Logo_SoloPix_Blade3D_1270dpi*.png`, `lib/lib_fp/SoloPix_Art.pretty/Logo_SoloPix_Blade3D.kicad_mod` | first SOLOPIX wordmark, custom-drawn lettering |
| `Nameplate_Weymen_1270dpi*.png` | first name plate, 21.6 x 3.2 mm |

PNGs carry 1270 DPI, so KiCad's Image Converter imports them at the sizes above.
