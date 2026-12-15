"""Fill the generated tables in docs/*.md from design.py and lcsc.py.

Each doc marks generated blocks like this:
    <!-- gen:parts Charger -->
    ...replaced on every run...
    <!-- /gen -->
Kinds: parts <group>, pins <group>, links <group>, testpoints, gpio, i2c.
Run: python3 gen_docs.py
"""
import glob
import re

import design as D
from lcsc import LCSC

BY_REF = {p["ref"]: p for p in D.PARTS}
NETS = D.nets()
GROUP_OF = {p["ref"]: p["group"] for p in D.PARTS}


def short_fp(fp):
    return fp.split(":")[-1]


def pos(p):
    x, z, rot = p["at"]
    return f"{x - D.BOARD_X0:.1f}, {z - D.BOARD_Z0:.1f}, {rot:g}°"


def table(head, rows):
    out = ["| " + " | ".join(head) + " |", "|" + "|".join("---" for _ in head) + "|"]
    out += ["| " + " | ".join(str(c) for c in r) + " |" for r in rows]
    return "\n".join(out)


def parts(group):
    rows = []
    for p in D.PARTS:
        if p["group"] != group:
            continue
        lc, mpn, cls, _ = LCSC.get(p["value"], ("", p["mpn"], "", ""))
        if p["ref"].startswith(("TP", "H", "FID")):
            lc, mpn, cls = "", "", ""
        if p["ref"] in ("J1", "J6", "J7", "J8"):
            lc, cls = "hand-solder", ""
        rows.append([p["ref"], p["value"], f"`{short_fp(p['fp'])}`", mpn or "", lc, cls, pos(p)])
    return table(["Ref", "Value", "Footprint", "MPN", "LCSC", "JLC", "Position X, Z, rot"], rows)


def pins(group):
    out = []
    for p in D.PARTS:
        if p["group"] != group or len(p["pins"]) <= 3 or not p["names"]:
            continue
        def key(pad):
            m = re.match(r"([A-Z]*)(\d+)", pad)
            return (m.group(1), int(m.group(2))) if m else (pad, 0)
        rows = [[pad, p["names"].get(pad, ""), f"`{net}`" if net else "not connected"]
                for pad, net in sorted(p["pins"].items(), key=lambda kv: key(kv[0]))
                if not (p["ref"] == "U5" and p["names"].get(pad) == "GND" and int(pad) > 35)]
        if p["ref"] == "U5":
            rows.append(["36 to 53", "GND (centre pads)", "`GND`"])
        out.append(f"**{p['ref']} {p['value']}**\n\n" + table(["Pad", "Pin", "Net"], rows))
    return "\n\n".join(out)


def links(group):
    """Nets this subsystem shares with other subsystems."""
    rows = []
    for net, nodes in sorted(NETS.items()):
        if net == "GND":
            continue
        mine = [f"{r}.{pad}" for r, pad in nodes if GROUP_OF[r] == group]
        other = sorted({GROUP_OF[r] for r, _ in nodes if GROUP_OF[r] not in (group, "Test points")})
        if mine and other:
            tp = [r for r, _ in nodes if r.startswith("TP")]
            rows.append([f"`{net}`", ", ".join(mine), ", ".join(other), ", ".join(tp) or ""])
    return table(["Net", "Here", "Also in", "Test point"], rows)


def testpoints(_=None):
    rows = [[p["ref"], f"`{p['pins']['1']}`", pos(p).rsplit(",", 1)[0]]
            for p in D.PARTS if p["ref"].startswith("TP")]
    return table(["TP", "Net", "Position X, Z"], rows)


def gpio(_=None):
    u5 = BY_REF["U5"]
    rows = []
    for pad, net in sorted(u5["pins"].items(), key=lambda kv: int(kv[0])):
        name = u5["names"][pad]
        if net and net not in ("GND",) and name not in ("GND",):
            rows.append([name, pad, f"`{net}`"])
    return table(["ESP32-C6 pin", "Module pad", "Net"], rows)


I2C = [("BQ25180", "U1", "0x6A", "runs from `VBUS` or `VBAT`"),
       ("MAX17048", "U3", "0x36", "`VBAT`"),
       ("LIS2DW12", "U6", "0x19", "`3V3_SENS`"),
       ("TMP1075", "U7", "0x48", "`3V3_SENS`")]


def i2c(_=None):
    return table(["Device", "Ref", "Address (7-bit)", "Supply"], [list(r) for r in I2C])


KINDS = dict(parts=parts, pins=pins, links=links, testpoints=testpoints, gpio=gpio, i2c=i2c)
PAT = re.compile(r"(<!-- gen:(\w+)\s*([^>]*?)\s*-->\n)(.*?)(<!-- /gen -->)", re.S)

if __name__ == "__main__":
    for fn in sorted(glob.glob("docs/*.md")):
        s = open(fn).read()
        n = s
        n = PAT.sub(lambda m: m.group(1) + KINDS[m.group(2)](m.group(3)) + "\n" + m.group(5), s)
        if n != s:
            open(fn, "w").write(n)
            print("updated", fn)
