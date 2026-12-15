"""JLCPCB fab files: gerbers zip, BOM and CPL (top side only)."""
import csv, math, collections, glob, os, re, zipfile
import design as D
from lcsc import LCSC

HAND = {"J1", "J6", "J7", "J8"}    # through-hole pads for wires (USB, headlights, buttons): soldered by hand
SKIP = ("TP", "H", "FID")

# JLC's 3D models don't share KiCad's zero rotation for some parts. Corrections in degrees
# (counter-clockwise, added to KiCad's rotation), keyed by LCSC number so they follow the part.
# Found in the rev A placement preview: pin-1 dot vs the silk triangle and leads vs pads.
JLC_ROT = {
    "C7519":   -90,   # D1 USBLC6-2SC6 (180 off would swap VBUS and GND)
    "C3682423": -90,  # U1 BQ25180YBGR
    "C2071859": -90,  # U2 TPS62840DLCR
    "C2682616": -90,  # U3 MAX17048G+T10
    "C351410":  -90,  # U4 DW01A
    "C189624":  -90,  # U6 LIS2DW12TR
    "C2864807": -90,  # U7 TMP1075DGKR
    "C5148694": -90,  # Q1 FS8205A
    "C2681320": 180,  # U8 TPS22917DBVR
    "C20917":   180,  # Q2 AO3400A
    "C202112":  180,  # J5 FH12-24S-0.5SH(55)
    "C160354":  180,  # J2 B4B-PH-SM4-TB: housing must sit inboard of the pads
    "C160352":  180,  # J3 B2B-PH-SM4-TB
}
# JLC places some parts by a different origin than KiCad's footprint origin. Offsets in mm,
# in the footprint's own frame (KiCad axes, before rotation), added to the CPL position.
# ESP32-C6-MINI-1: JLC centres on the pad area, KiCad on the module body (antenna included).
JLC_OFS = {
    "C5736265": (0.0, 3.15),
}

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
    lc_of = {r: m["lc"] for m in merged.values() for r in m["refs"]}
    fixed = []
    for row in r:
        if row["Ref"].startswith(SKIP) or row["Ref"] in HAND:
            continue
        d = JLC_ROT.get(lc_of.get(row["Ref"]), 0)
        rot = (float(row["Rot"]) + d) % 360
        x, y = float(row["PosX"]), float(row["PosY"])    # pos file: Y up
        lx, ly = JLC_OFS.get(lc_of.get(row["Ref"]), (0.0, 0.0))
        if lx or ly:
            t = math.radians(float(row["Rot"]))
            bx = lx * math.cos(t) + ly * math.sin(t)      # board frame, Y down
            by = -lx * math.sin(t) + ly * math.cos(t)
            x, y = x + bx, y - by
            fixed.append(f'{row["Ref"]} moved {bx:+.2f},{by:+.2f} mm')
        if d: fixed.append(f'{row["Ref"]} {float(row["Rot"]):g}->{rot:g}')
        w.writerow([row["Ref"], f"{x:f}mm", f"{y:f}mm", "Top", f"{rot:f}"])
    print("JLC rotation fixes:", ", ".join(fixed))

with zipfile.ZipFile("fab/munink-gerbers.zip", "w", zipfile.ZIP_DEFLATED) as z:
    for fn in sorted(glob.glob("fab/munink-*.g*") + glob.glob("fab/*.drl")):
        z.write(fn, os.path.basename(fn))
