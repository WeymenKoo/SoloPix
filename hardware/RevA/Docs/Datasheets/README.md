# Datasheets (SoloPix RevA)

The PDFs are the manufacturers' copyright, so they are **not committed**. `*.pdf` in this folder is git-ignored. Download each one from the link below into this folder. The owner's working copy already has the files marked "local".

| Refs | Part | MPN | Maker | LCSC | Datasheet | Local file |
|---|---|---|---|---|---|---|
| U4 | Wi-Fi/BLE module | ESP32-C3-MINI-1-N4 | Espressif | C2838502 | [espressif.com](https://www.espressif.com/sites/default/files/documentation/esp32-c3-mini-1_datasheet_en.pdf) | ESP32-C3-MINI-1-N4.pdf |
| U3 | Li-ion charger | BQ21040DBVR | Texas Instruments | C202311 | [ti.com](https://www.ti.com/lit/ds/symlink/bq21040.pdf) | BQ21040DBVR.pdf |
| U2 | 3.3 V LDO | RT9080-33GJ5 | Richtek | C841192 | [richtek.com](https://www.richtek.com/assets/product_file/RT9080/DS9080-09.pdf) | RT9080-33GJ5.pdf |
| U1 | USB ESD | USBLC6-2SC6 | STMicroelectronics | C7519 | [st.com](https://www.st.com/resource/en/datasheet/usblc6-2.pdf) | USBLC6-2SC6.pdf |
| U5 | I2S MEMS mic | ICS-43434 | TDK InvenSense | C5656610 | [invensense.tdk.com](https://invensense.tdk.com/products/ics-43434/) (DS-000069 v1.2) | ICS-43434.pdf |
| D3-D18 | RGB LED | WS2812B-2020-V6 | Worldsemi | C52917434 | [lcsc.com](https://www.lcsc.com/product-detail/C52917434.html), V1.2 copy at [tme.com](https://www.tme.com/Document/f57342b0dc3e7d573aa1f8b6b5942fcf/WS2812B-2020-V6_V1.2_EN.pdf) | WS2812B-2020-V6.pdf |
| Q2, Q3 | P-MOSFET | AO3401A | Alpha & Omega | C15127 | [aosmd.com](https://aosmd.com/sites/default/files/res/data_sheets/AO3401A.pdf) | AO3401A.pdf |
| Q1 | N-MOSFET | AO3400A | Alpha & Omega | C20917 | [aosmd.com](https://aosmd.com/sites/default/files/res/data_sheets/AO3400A.pdf) | AO3400A.pdf |
| F1 | PTC fuse 1.1 A | 1206L110THYR | Littelfuse | C126818 | [littelfuse.com 1206L series](https://www.littelfuse.com/products/polyswitch-resettable-pptcs/surface-mount/1206l) | 1206L110THYR.pdf |
| TH1 | NTC 10k | NCP15XH103F03RC | Murata | C77131 | [murata.com NCP15 spec](https://pim.murata.com/asset/pim4/ntcForTemperatureSensor/SPEC_NCP15_PDF_NTCFORTEMPERATURESENSOR) | NCP15XH103F03RC.pdf |
| FB1 | Ferrite bead 600R | GZ1608D601TF | Sunlord | C1002 | [lcsc.com](https://www.lcsc.com/product-detail/C1002.html) | GZ1608D601TF.pdf |
| SW1, SW2 | Tactile switch | B3U-3000P | Omron | C963349 | [omron.com](https://omronfs.omron.com/en_US/ecb/products/pdf/en-b3u.pdf) | B3U-3000P.pdf |
| J2 | Battery connector | XY-S2B-PH-SM4-TB (JST S2B-PH-SM4-TB compatible) | XYECONN | C54582899 | [lcsc.com](https://www.lcsc.com/product-detail/C54582899.html), JST PH series [jst-mfg.com](https://www.jst-mfg.com/product/pdf/eng/ePH.pdf) | JST_PH.pdf |
| J1 | USB-C 16P | TYPE-C-31-M-12 | Korean Hroparts | C165948 | [lcsc.com](https://www.lcsc.com/product-detail/C165948.html) | download from LCSC |
| D1 | Schottky | B5819WS | CJ (Jiangsu Changjing) | C22624 | [lcsc.com](https://www.lcsc.com/product-detail/C22624.html) | download from LCSC |
| D2 | Red LED 0603 | KT-0603R | Hubei KENTO | C2286 | [lcsc.com](https://www.lcsc.com/product-detail/C2286.html) | download from LCSC |
| C1-C4 | 4.7 uF 0603 | CL10A475KO8NNNC | Samsung | C19666 | [lcsc.com](https://www.lcsc.com/product-detail/C19666.html) | download from LCSC |
| C5, C6, C9, C11-C14, C17-C24 | 100 nF 0402 | CL05B104KO5NNNC | Samsung | C1525 | [lcsc.com](https://www.lcsc.com/product-detail/C1525.html) | download from LCSC |
| C7, C10 | 1 uF 0402 | CL05A105KA5NQNC | Samsung | C52923 | [lcsc.com](https://www.lcsc.com/product-detail/C52923.html) | download from LCSC |
| C8 | 10 uF 0603 | CL10A106KP8NNNC | Samsung | C19702 | [lcsc.com](https://www.lcsc.com/product-detail/C19702.html) | download from LCSC |
| C15, C16 | 22 uF 0805 | CL21A226MAQNNNE | Samsung | C45783 | [lcsc.com](https://www.lcsc.com/product-detail/C45783.html) | download from LCSC |
| R1-R19 | 0402 1% resistors | 0402WGFxxxxTCE | UNI-ROYAL | C25905 / C11702 / C25741 / C25744 / C26083 | [lcsc.com (10k)](https://www.lcsc.com/product-detail/C25744.html) (one series sheet covers all values) | download from LCSC |

Refs, MPNs and LCSC numbers re-checked against the schematic and every jlcpcb.com part page on 2026-12-11 after the design-review parts (C17-C24, R19, TP5, C1/C2 to 4.7 uF; the VBUS sense divider was added and then dropped the same day). No new MPN, so no new datasheet. The ESP32-C3-MINI-1-N4X (Espressif datasheet as above, chip v1.1) is the planned replacement for the NRND N4 once JLCPCB stocks it.

LCSC serves its PDFs only to a browser, so open the product page and use its Datasheet link for the rows marked "download from LCSC".
