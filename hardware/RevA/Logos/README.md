# Silkscreen artwork

Silkscreen for SoloPix (white mask, black silk). The SOLOPIX wordmark is LOGO1
(`lib/lib_fp/SoloPix_Art.pretty`), traced from the PNG below. Every other word on the board is plain KiCad text in
JetBrains Mono ExtraBold, italic, so it can be edited in the PCB editor. Install the font
([JetBrains Mono, SIL OFL 1.1](https://github.com/JetBrains/JetBrainsMono)) before opening the board; CI installs it
itself (`.github/workflows/hardware-outputs.yml`).

| File | Size | Notes |
|---|---|---|
| `Logo_SoloPix_Blade3D_1270dpi*.png` | SOLOPIX wordmark | custom-drawn lettering (no font licence involved) |
| `Nameplate_Weymen_1270dpi*.png` | 21.6 x 3.2 mm | original art for the top line DESIGNED BY WEYMEN K, now board text |

Bottom: "Antenna Area" under the ESP32 antenna (part of the ESP32-C3-MINI-1 footprint); knockout text
(silk box, bare letters) PWR at SW1 and MODE at SW2; a polarity box in front of J2 (as long as the connector, split in
two: the pin 1 half filled with + knocked out, the pin 2 half an open outline with a silk -); "NTC" at TH1, "CHG"
at the charge LED D2, "USB-C" at J1. No designators on the silkscreen: test pads carry their signal name
instead (3V3, GND, VBAT, VLED, EN; the UART group 3V3/GND/IO9/RX/TX with every label above its pad). Designators
are in the assembly drawing;
every designator is in the assembly drawing (`Docs/Assembly/`).
Also on the bottom: "REV A" and "DEC 2026" (1.0 mm text) and a QR code (version 3-M, 29 x 0.25 mm
modules, mirrored so it reads from the bottom) for https://github.com/WeymenKoo/Glow_Stick, tagged GITHUB,
between PWR and MODE. It was checked by decoding the render. All bottom text reads with the board held USB-C
on the left and the ESP32 on the right.
Top: designators hidden; a box marks LED 1 (D3, first in the chain); a loose wire line, with one tangle between D5 and D9 and an unplugged plug on a tail after D18, traces the
LED data chain D3 > D7 > D11 > D15 > D4 > D8 > D12 > D16 > D5 > D9 > D13 > D17 > D6 > D10 > D14 > D18;
"DO NOT COVER" with an arrow at the mic port.

PNGs carry 1270 DPI, so KiCad's Image Converter imports them at the sizes above.
Checked for JLCPCB: lines >= 0.15 mm, gaps >= 0.20 mm.
