"""JLCPCB fab files: gerbers zip, BOM and CPL (top side only)."""
import csv, collections, glob, os, re, zipfile
import design as D
from lcsc import LCSC

HAND = {"J1", "J6", "J7", "J8"}    # through-hole pads for wires (USB, headlights, buttons): soldered by hand
SKIP = ("TP", "H", "FID")

rows = collections.OrderedDict()
for p in D.PARTS:
    if p["ref"].startswith(SKIP) or p["ref"] in HAND:
        continue
    fp = p["fp"].split(":")[1]
    key = (p["value"], fp, p["mpn"])
    rows.setdefault(key, []).append(p["ref"])
# One line per LCSC number: JLC rejects the same part number on two lines.
merged = collections.OrderedDict()
for (val, fp, mpn), refs in rows.items():
    lc, lmpn, cls, note = LCSC.get(val, ("", mpn, "", "NO LCSC PICK"))
    m = merged.setdefault(lc or (val, fp), dict(vals=[], fp=fp, lc=lc, mpn=lmpn, cls=cls, notes=[], refs=[]))
    if val not in m["vals"]: m["vals"].append(val)
    if note and note not in m["notes"]: m["notes"].append(note)
    m["refs"] += refs
def rkey(r): return (re.match(r"[A-Z]+", r).group(0), int(re.search(r"\d+", r).group(0)))
with open("fab/munink-BOM-JLC.csv", "w", newline="") as f:
    w = csv.writer(f)
    w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #", "MPN", "Qty", "JLC class", "Note"])
    for m in merged.values():
        refs = sorted(m["refs"], key=rkey)
        w.writerow([" / ".join(m["vals"]), ",".join(refs), m["fp"], m["lc"], m["mpn"], len(refs), m["cls"], "; ".join(m["notes"])])
print(len(merged), "BOM lines")

with open("fab/munink-pos.csv") as f, open("fab/munink-CPL-JLC.csv", "w", newline="") as g:
    r = csv.DictReader(f)
    w = csv.writer(g)
    w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
    for row in r:
        if row["Ref"].startswith(SKIP) or row["Ref"] in HAND:
            continue
        w.writerow([row["Ref"], row["PosX"] + "mm", row["PosY"] + "mm", "Top", row["Rot"]])

with zipfile.ZipFile("fab/munink-gerbers.zip", "w", zipfile.ZIP_DEFLATED) as z:
    for fn in sorted(glob.glob("fab/munink-*.g*") + glob.glob("fab/*.drl")):
        z.write(fn, os.path.basename(fn))
