# Scripts

| Script | What | Needs |
|---|---|---|
| `export_outputs.sh` | every generated output: schematic PDF, BOM, CPL, Gerbers, drill, STEP, renders, ERC/DRC reports. CI runs the same script | `kicad-cli` 10 |
| `jlc_files.py` | BOM and position files in JLCPCB's upload columns (called by the export script) | Python 3 |
