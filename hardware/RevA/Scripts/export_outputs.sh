#!/usr/bin/env bash
# Export every generated output of the SoloPix RevA project with kicad-cli (KiCad 10).
# Run from anywhere:  bash hardware/RevA/Scripts/export_outputs.sh
# Writes: Schematic/ (PDF), Manufacturing/Assembly/ (BOM, CPL, JLCPCB BOM/CPL), Manufacturing/Fabrication/ (Gerbers, drill, zip),
#         STEP/ (board STEP), Images/render_RevA_*.png, Manufacturing/Reports/ (ERC, DRC).
# The same script runs in CI (.github/workflows/hardware-outputs.yml) on every push that touches hardware/RevA.
set -euo pipefail
cd "$(dirname "$0")/.."
P=SoloPix_RevA
CLI=${KICAD_CLI:-kicad-cli}
mkdir -p Schematic Manufacturing/Assembly Manufacturing/Fabrication/Gerbers Manufacturing/Reports STEP Images

echo "== schematic PDF"
$CLI sch export pdf -o "Schematic/$P.pdf" "$P.kicad_sch"

echo "== ERC and DRC reports (written even when they find errors)"
$CLI sch erc --format report -o "Manufacturing/Reports/$P-ERC.rpt" "$P.kicad_sch" || true
$CLI pcb drc --format report --schematic-parity -o "Manufacturing/Reports/$P-DRC.rpt" "$P.kicad_pcb" || true

echo "== BOM"
$CLI sch export bom -o "Manufacturing/Assembly/$P-BOM.csv" \
  --fields 'Reference,Value,Footprint,${QUANTITY},MPN,LCSC,${DNP}' \
  --labels 'Reference,Value,Footprint,Qty,MPN,LCSC,DNP' \
  --group-by 'Value,Footprint,MPN,LCSC,${DNP}' --exclude-dnp "$P.kicad_sch"

echo "== pick and place"
$CLI pcb export pos --format csv --units mm --side both --exclude-dnp -o "Manufacturing/Assembly/$P-CPL.csv" "$P.kicad_pcb"
python3 Scripts/jlc_files.py "Manufacturing/Assembly/$P-BOM.csv" "Manufacturing/Assembly/$P-CPL.csv" Manufacturing/Assembly

echo "== Gerbers and drill (JLCPCB 4-layer set)"
rm -f Manufacturing/Fabrication/Gerbers/*
$CLI pcb export gerbers -o Manufacturing/Fabrication/Gerbers/ --no-protel-ext \
  -l F.Cu,In1.Cu,In2.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts "$P.kicad_pcb"
$CLI pcb export drill -o Manufacturing/Fabrication/Gerbers/ --format excellon --excellon-separate-th \
  --generate-map --map-format gerberx2 "$P.kicad_pcb"
(cd Manufacturing/Fabrication/Gerbers && rm -f "../${P}_GERBERS.zip" && zip -q "../${P}_GERBERS.zip" ./*)

echo "== 3D STEP of the assembled board"
# Assembly drawing: every designator (the silkscreen shows only the TPs and a few key parts). Bottom page is mirrored,
# i.e. seen from the bottom side.
mkdir -p Docs/Assembly
$CLI pcb export pdf --mode-single --sp --ev --scale 4 --black-and-white -l F.Fab,Edge.Cuts -o "Docs/Assembly/${P}_assembly_top.pdf" "$P.kicad_pcb"
$CLI pcb export pdf --mode-single --sp --ev --scale 4 --black-and-white --mirror -l B.Fab,Edge.Cuts -o "Docs/Assembly/${P}_assembly_bottom.pdf" "$P.kicad_pcb"
$CLI pcb export step --subst-models --no-dnp -f -o "STEP/$P.step" "$P.kicad_pcb"

echo "== renders"
for side in top bottom; do
  $CLI pcb render --side $side --quality high --use-board-stackup-colors --width 1960 --height 1960 -o "Images/render_RevA_$side.png" "$P.kicad_pcb" || echo "render $side failed (needs KiCad 9+)"
done
$CLI pcb render --side top --rotate '-45,0,45' --zoom 0.8 --quality high --use-board-stackup-colors --width 1960 --height 1456 -o "Images/render_RevA_iso.png" "$P.kicad_pcb" || echo "render iso failed"
# Schematic previews for the README (needs poppler's pdftoppm; skipped where it is missing)
if command -v pdftoppm >/dev/null; then
  rm -f Images/schematic_RevA-*.png
  pdftoppm -r 110 -png "Schematic/$P.pdf" Images/schematic_RevA
fi
echo "done"
