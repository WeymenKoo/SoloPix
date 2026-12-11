# 3D models

Every model the board uses is in this folder and may be redistributed (J2 uses this project's own PH header model; JST's model stays optional and local, see the table). Footprints point here with
`${KIPRJMOD}/lib/3d_models/<file>`, so the 3D viewer and the STEP export work on any machine without KiCad's own 3D library.

| File | Used by | Source | Licence |
|---|---|---|---|
| C_0402_1005Metric.step, C_0603_1608Metric.step, C_0805_2012Metric.step | capacitors | KiCad library 10.0.8 | CC-BY-SA 4.0 + KiCad design exception |
| R_0402_1005Metric.step | resistors, TH1 | KiCad library 10.0.8 | CC-BY-SA 4.0 + exception |
| L_0603_1608Metric.step | FB1 | KiCad library 10.0.8 | CC-BY-SA 4.0 + exception |
| LED_0603_1608Metric.step | D2 | KiCad library 10.0.8 | CC-BY-SA 4.0 + exception |
| Fuse_1206_3216Metric.step | F1 | KiCad library 10.0.8 | CC-BY-SA 4.0 + exception |
| D_SOD-323.step | D1 | KiCad library 10.0.8 | CC-BY-SA 4.0 + exception |
| SOT-23.step, SOT-23-6.step, TSOT-23-5.step | Q1-Q3, U1, U2, U3 | KiCad library 10.0.8 | CC-BY-SA 4.0 + exception |
| SW_SPST_B3U-3000P.step | SW1, SW2 | KiCad library 10.0.8 | CC-BY-SA 4.0 + exception |
| InvenSense_ICS-43434-6_3.5x2.65mm.step | U5 | KiCad library 10.0.8 | CC-BY-SA 4.0 + exception |
| ESP32-C3-MINI-1.STEP | U4 | Espressif, [espressif/kicad-libraries](https://github.com/espressif/kicad-libraries) | CC-BY-SA 4.0 + KiCad design exception |
| LED_WS2812B-2020_PLCC4_2.0x2.0mm.step | D3-D18 | this project, a build123d script (not kept), from the WS2812B-2020 datasheet | CERN-OHL-S-2.0 (this project) |
| USB_C_Receptacle_HRO_TYPE-C-31-M-12.step | J1 | this project, a build123d script (not kept), from the HRO drawing and the footprint | CERN-OHL-S-2.0 |
| vendor/JST_S2B-PH-SM4-TB.step (**not in the repo**) | not used since 2026-12-11 (J2 uses PH_2P_SMD_RA_SoloPix.step below, so CI needs no vendor file); point J2 at it in your own copy only if you want JST's look | JST's own model of S2B-PH-SM4-TB, from jst-mfg.com. JST gives no right to republish it, so it stays in the git-ignored `vendor/` folder: download it from JST and save it under that name, or J2 shows no 3D body | JST, not redistributable |
| PH_2P_SMD_RA_SoloPix.step | J2: 2-pin 2.0 mm side-entry SMD header (housing with plug cavity, latch window, contacts, fixing tabs) | this project, a build123d script (not kept), drawn from scratch from the footprint and outline dimensions; no vendor model used | CERN-OHL-S-2.0 |
| JST_PH_S2B-PH-SM4-TB_mated.step | not on the board (envelope of the header with the cell plug in it, for enclosure work) | this project, a build123d script (not kept) | CERN-OHL-S-2.0 |
| Adafruit_1578_500mAh_battery.step | source for the cell below (unused directly) | [adafruit/Adafruit_CAD_Parts](https://github.com/adafruit/Adafruit_CAD_Parts), "1578 500mAh battery" | MIT, Copyright (c) 2016 Adafruit Industries |
| Cell_Adafruit_1578_centred.step | not on the board (BT201 removed; for enclosure CAD): Adafruit 1578 / PKCell LP503035, 36 x 29 x 4.75 mm | Adafruit's model moved to its centre by a build123d script (not kept) | MIT, Copyright (c) 2016 Adafruit Industries |
| Cell_leads_to_J202.step | not on the board (for enclosure CAD): red and black leads from the cell into the plug on J2 | this project, a build123d script (not kept) | CERN-OHL-S-2.0 |
| Cell_503035_500mAh.step | not used (older envelope of the same cell, kept for enclosure scripts) | this project, a build123d script (not kept), 36 x 29 x 4.75 mm | CERN-OHL-S-2.0 |

KiCad library licence: <https://www.kicad.org/libraries/license/>. Adafruit_CAD_Parts is MIT-licensed: keep the copyright line above with any copy of the two Adafruit-derived files. The design exception means boards and outputs made
with these models are not bound by CC-BY-SA; the model files themselves keep their licence and attribution.

Project-made models are envelopes for fit and enclosure work: outline and height from the datasheet, not the internal detail.

## Rules for adding a model

1. Prefer, in order: KiCad's library, the manufacturer's own KiCad library under an open licence (Espressif's), a model
   made here with a build123d script (not kept) from the datasheet.
2. Do **not** commit models from UltraLibrarian, SnapMagic/SnapEDA, SamacSys/Component Search Engine or LCSC/EasyEDA, or a
   manufacturer download without a licence that allows redistribution. UltraLibrarian's terms give no right to republish its
   content and forbid automated downloading. For a local check against such a model, put it in `lib/3d_models/vendor/`
   (git-ignored) and point a footprint at it only in your own working copy.
3. Add a line to the table above with the source and licence.
