"""Turn kicad-cli's BOM and position files into JLCPCB's upload format.
Usage: python3 Scripts/jlc_files.py <BOM.csv> <CPL.csv> <out folder>
BOM columns: Comment, Designator, Footprint, LCSC Part #.  CPL columns: Designator, Mid X, Mid Y, Layer, Rotation.
Parts without an LCSC number (test points, the 3D-only cell) are left out of the JLCPCB BOM and CPL and listed on stdout.
Rotations are KiCad's: check every part's orientation in JLCPCB's placement preview before paying (polarised parts, LEDs, USB-C)."""
import csv, os, re, sys


def expand(refs):
    """kicad-cli writes runs as ranges ("C1-C4"); JLCPCB and the CPL match need every designator."""
    out = []
    for part in refs.replace(" ", "").split(","):
        m = re.fullmatch(r"([A-Za-z#]+)(\d+)-\1?(\d+)", part)
        out += [f"{m[1]}{i}" for i in range(int(m[2]), int(m[3]) + 1)] if m else [part]
    return out


bom_in, cpl_in, out = sys.argv[1:4]
rows = list(csv.DictReader(open(bom_in, newline="", encoding="utf-8")))
lcsc_refs, skipped = set(), []
with open(os.path.join(out, "SoloPix_RevA-JLCPCB-BOM.csv"), "w", newline="", encoding="utf-8") as f:
    w = csv.writer(f); w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #"])
    merged = {}  # one line per LCSC number: JLCPCB loads one feeder per part, whatever the schematic value says
    for r in rows:
        refs = expand(r["Reference"])
        if not r.get("LCSC"):
            skipped += refs; continue
        lcsc_refs |= set(refs)
        m = merged.setdefault(r["LCSC"], {"values": [], "refs": [], "fp": r["Footprint"].split(":")[-1]})
        m["values"].append(r["Value"]); m["refs"] += refs
    for lcsc, m in merged.items():
        w.writerow(["/".join(dict.fromkeys(m["values"])), ",".join(m["refs"]), m["fp"], lcsc])
with open(os.path.join(out, "SoloPix_RevA-JLCPCB-CPL.csv"), "w", newline="", encoding="utf-8") as f:
    w = csv.writer(f); w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
    for r in csv.DictReader(open(cpl_in, newline="", encoding="utf-8")):
        if r["Ref"] in lcsc_refs:
            w.writerow([r["Ref"], r["PosX"] + "mm", r["PosY"] + "mm", "Top" if r["Side"] == "top" else "Bottom", r["Rot"]])
print("not assembled by JLCPCB (no LCSC number):", " ".join(sorted(skipped)) or "none")
