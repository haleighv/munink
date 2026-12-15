"""Find overlaps in the generated schematic sheets.

Reads each .kicad_sch file (with its embedded lib_symbols) and builds boxes for
everything that is drawn: symbol bodies, pin lines, fields, labels, power
symbol values, notes and wires. Reports text that overlaps other text, wires,
bodies or pins, and wires that cross a symbol body or run along a pin.

Text widths are estimates for Arial, a little on the generous side, so a clean
report leaves some air between things.

Usage: python3 schcheck.py [sheet.kicad_sch ...]   (default: every sheet)
"""
import glob
import math
import sys

import schlib as L

CHAR_W = {"upper": 0.70, "lower": 0.56, "digit": 0.58, "narrow": 0.28, "space": 0.30, "other": 0.60}


def text_w(s, size):
    s = s.replace("~{", "").replace("}", "")
    w = 0.0
    for ch in s:
        if ch.isupper():
            w += CHAR_W["upper"] if ch not in "IJ" else 0.32
        elif ch.islower():
            w += CHAR_W["lower"] if ch not in "ijlft" else 0.28
        elif ch.isdigit():
            w += CHAR_W["digit"]
        elif ch in ".,:;'|!()[]/":
            w += CHAR_W["narrow"]
        elif ch == " ":
            w += CHAR_W["space"]
        else:
            w += CHAR_W["other"]
    return w * size * 1.38


def rot_vec(dx, dy, ang):
    """Rotate a sheet-coordinate vector (y down) by ang degrees, counterclockwise as seen."""
    t = math.radians(ang)
    c, s = round(math.cos(t)), round(math.sin(t))
    return dx * c + dy * s, -dx * s + dy * c


def sym_vec(dx, dy, rot, mirror):
    x, y = rot_vec(dx, dy, rot)
    if mirror == "y":
        x = -x
    if mirror == "x":
        y = -y
    return x, y


def box_of(pts):
    xs = [p[0] for p in pts]
    ys = [p[1] for p in pts]
    return (min(xs), min(ys), max(xs), max(ys))


def text_box(s, at, size, hj, vj, ang=0, rot=0, mirror=None):
    """KiCad's field box: justified text box around 'at', turned by the text angle, then by the symbol."""
    w, h = text_w(s, size), size * 1.35
    x0 = {"left": 0, "right": -w}.get(hj, -w / 2)
    y0 = {"top": 0, "bottom": -h}.get(vj, -h / 2)
    corners = [(x0, y0), (x0 + w, y0 + h)]
    corners = [rot_vec(cx, cy, ang) for cx, cy in corners]
    corners = [sym_vec(cx, cy, rot, mirror) for cx, cy in corners]
    return box_of([(at[0] + cx, at[1] + cy) for cx, cy in corners])


def effects(node):
    eff = L.first(node, "effects")
    size, hj, vj, hide = 1.27, None, None, False
    if eff:
        fnt = L.first(eff, "font")
        if fnt:
            sz = L.first(fnt, "size")
            if sz:
                size = float(sz[1])
        j = L.first(eff, "justify")
        if j:
            for t in j[1:]:
                if t in ("left", "right"):
                    hj = t
                if t in ("top", "bottom"):
                    vj = t
        hide = "hide" in eff
    return size, hj, vj, hide


def lib_geometry(libnode):
    """Body box (symbol coords, y up) and pins of a lib symbol."""
    pts = []
    pins = []
    for sub in L.find(libnode, "symbol"):
        for g in sub:
            h = L.head(g)
            if h == "rectangle":
                for k in ("start", "end"):
                    a = L.first(g, k)
                    pts.append((float(a[1]), float(a[2])))
            elif h in ("polyline", "bezier"):
                for xy in L.find(L.first(g, "pts"), "xy"):
                    pts.append((float(xy[1]), float(xy[2])))
            elif h == "circle":
                c = L.first(g, "center")
                r = float(L.first(g, "radius")[1])
                cx, cy = float(c[1]), float(c[2])
                pts += [(cx - r, cy - r), (cx + r, cy + r)]
            elif h == "arc":
                for k in ("start", "mid", "end"):
                    a = L.first(g, k)
                    if a:
                        pts.append((float(a[1]), float(a[2])))
            elif h == "pin":
                at = L.first(g, "at")
                x, y, a = float(at[1]), float(at[2]), float(at[3]) if len(at) > 3 else 0
                ln = float(L.first(g, "length")[1])
                pins.append((x, y, x + ln * round(math.cos(math.radians(a))), y + ln * round(math.sin(math.radians(a)))))
    return pts, pins


class Item:
    def __init__(self, kind, name, box, owner=None, text=None):
        self.kind, self.name, self.box, self.owner = kind, name, box, owner
        self.text = (text if text is not None else name).replace("~{", "").replace("}", "")


def shrink(b, d):
    return (b[0] + d, b[1] + d, b[2] - d, b[3] - d)


def overlap(a, b, d=0.05):
    a, b = shrink(a, d), shrink(b, d)
    return a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]


def seg_hits_box(p, q, b):
    """Axis-aligned segment against a box (interior)."""
    x0, y0, x1, y1 = b
    if p[1] == q[1]:
        y = p[1]
        lo, hi = sorted((p[0], q[0]))
        return y0 < y < y1 and lo < x1 and hi > x0
    if p[0] == q[0]:
        x = p[0]
        lo, hi = sorted((p[1], q[1]))
        return x0 < x < x1 and lo < y1 and hi > y0
    return overlap(box_of([p, q]), b)


def collinear_overlap(p, q, r, s, tol=0.1):
    if p[1] == q[1] == r[1] == s[1]:
        a0, a1 = sorted((p[0], q[0]))
        b0, b1 = sorted((r[0], s[0]))
        return min(a1, b1) - max(a0, b0) > tol
    if p[0] == q[0] == r[0] == s[0]:
        a0, a1 = sorted((p[1], q[1]))
        b0, b1 = sorted((r[1], s[1]))
        return min(a1, b1) - max(a0, b0) > tol
    return False


def analyse(fname):
    tree = L.parse(open(fname).read())[0]
    libs = {L.unq(s[1]): s for s in L.find(L.first(tree, "lib_symbols") or [], "symbol")}
    texts, bodies, pins, wires = [], [], [], []
    for w in L.find(tree, "wire"):
        xy = L.find(L.first(w, "pts"), "xy")
        wires.append(((float(xy[0][1]), float(xy[0][2])), (float(xy[1][1]), float(xy[1][2]))))
    for sy in L.find(tree, "symbol"):
        libid = L.unq(L.first(sy, "lib_id")[1])
        at = L.first(sy, "at")
        pos, rot = (float(at[1]), float(at[2])), int(float(at[3])) if len(at) > 3 else 0
        m = L.first(sy, "mirror")
        mirror = m[1] if m else None
        ref = next((L.unq(p[2]) for p in L.find(sy, "property") if L.unq(p[1]) == "Reference"), "?")
        pts, pl = lib_geometry(libs[libid])
        tp = lambda x, y: L.transform(x, y, pos, rot, mirror)
        if pts:
            bodies.append(Item("body", ref, box_of([tp(*p) for p in pts]), ref))
        for x0, y0, x1, y1 in pl:
            pins.append((ref, tp(x0, y0), tp(x1, y1)))
        for sub in L.find(libs[libid], "symbol"):
            for t in L.find(sub, "text"):
                size, hj, vj, hide = effects(t)
                a = L.first(t, "at")
                tx, ty, tang = float(a[1]), float(a[2]), float(a[3]) / 10 if len(a) > 3 else 0
                w, h = text_w(L.unq(t[1]), size), size * 1.35
                x0 = {"left": 0, "right": -w}.get(hj, -w / 2)
                corners = [(x0, -h / 2), (x0 + w, h / 2)]
                if tang == 90:
                    corners = [(-cy, cx) for cx, cy in corners]
                texts.append(Item("pintext", f"{ref}:{L.unq(t[1])}", box_of([tp(tx + cx, ty + cy) for cx, cy in corners]),
                                  ref, L.unq(t[1])))
        for p in L.find(sy, "property"):
            size, hj, vj, hide = effects(p)
            val = L.unq(p[2])
            if hide or not val:
                continue
            a = L.first(p, "at")
            ang = float(a[3]) if len(a) > 3 else 0
            b = text_box(val, (float(a[1]), float(a[2])), size, hj, vj, ang, rot, mirror)
            texts.append(Item("field", f"{ref}.{L.unq(p[1])}={val}", b, ref, val))
    for lb in L.find(tree, "label") + L.find(tree, "global_label"):
        name = L.unq(lb[1])
        a = L.first(lb, "at")
        x, y, ang = float(a[1]), float(a[2]), int(float(a[3]))
        size = effects(lb)[0]
        w, h = text_w(name, size), size * 1.35
        if L.head(lb) == "label":
            off = 0.4
            if ang == 0:
                b = (x + 0.2, y - off - h, x + 0.2 + w, y - off)
            elif ang == 180:
                b = (x - 0.2 - w, y - off - h, x - 0.2, y - off)
            elif ang == 90:
                b = (x - off - h, y - 0.2 - w, x - off, y - 0.2)
            else:
                b = (x - off - h, y + 0.2, x - off, y + 0.2 + w)
            texts.append(Item("label", name, b, None))
        else:
            ln, hh = w + 2.6, 1.0
            b = {0: (x, y - hh, x + ln, y + hh), 180: (x - ln, y - hh, x, y + hh),
                 90: (x - hh, y - ln, x + hh, y), 270: (x - hh, y, x + hh, y + ln)}[ang]
            texts.append(Item("glabel", name, b, None))
    for t in L.find(tree, "text"):
        s = L.unq(t[1])
        a = L.first(t, "at")
        size, hj, vj, _ = effects(t)
        lines = s.split("\\n")
        for i, line in enumerate(lines):
            b = text_box(line, (float(a[1]), float(a[2]) + i * size * 1.6), size, hj or "left", vj or "bottom")
            texts.append(Item("text", line[:40], b, None, line))
    return texts, bodies, pins, wires


def check(fname, verbose=True):
    texts, bodies, pins, wires = analyse(fname)
    out = []
    for i, a in enumerate(texts):
        for b in texts[i + 1:]:
            if a.kind == b.kind == "pintext" and a.owner == b.owner:
                if overlap(a.box, b.box, 0.15):
                    out.append(f"symbol text: {a.name} | {b.name}")
                continue
            if overlap(a.box, b.box, -0.25):
                out.append(f"text/text: {a.name} | {b.name}")
        for p, q in wires:
            if seg_hits_box(p, q, shrink(a.box, 0.1)):
                out.append(f"text/wire: {a.name} | wire {p}->{q}")
                break
        for b in bodies:
            if a.kind == "pintext" and a.owner == b.name:
                continue
            if overlap(a.box, b.box, -0.1):
                out.append(f"text/body: {a.name} | {b.name}")
        for ref, p, q in pins:
            if a.kind == "pintext" and a.owner == ref:
                continue
            if seg_hits_box(p, q, shrink(a.box, 0.1)):
                out.append(f"text/pin: {a.name} | {ref} pin at {p}")
                break
    for b in bodies:
        for p, q in wires:
            if seg_hits_box(p, q, shrink(b.box, 0.3)):
                out.append(f"wire/body: wire {p}->{q} | {b.name}")
    for i, a in enumerate(bodies):
        for b in bodies[i + 1:]:
            if overlap(a.box, b.box, 0.2):
                out.append(f"body/body: {a.name} | {b.name}")
    for ref, p, q in pins:
        for r, s in wires:
            if collinear_overlap(p, q, r, s):
                out.append(f"wire/pin: {ref} pin at {p} | wire {r}->{s}")
    out = sorted(set(out))
    if verbose:
        print(f"{fname}: {len(out)}")
        for o in out:
            print("   ", o)
    return out


if __name__ == "__main__":
    files = sys.argv[1:] or sorted(f for f in glob.glob("*.kicad_sch") if f != "munink.kicad_sch")
    total = sum(len(check(f)) for f in files)
    print("total", total)
