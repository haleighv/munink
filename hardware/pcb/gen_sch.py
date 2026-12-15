"""Write the munink schematic from design.py: a root sheet plus one sheet per subsystem.

Standard KiCad library symbols (resistor, capacitor, diode, MOSFET, switch,
connectors, test points, power), drawn with wires. Power rails use power
symbols, signals that leave a sheet use global labels. ICs without a library
symbol get a box with pins grouped by function.

Pin-to-net data comes from design.py, so check_sch() at the end compares the
exported netlist with design.py pin by pin and fails on any difference.
Symbol and sheet UUIDs are kept in sym_uuids.json so the board's footprint
links survive regeneration.
"""
import json
import os
import re
import subprocess
import uuid

import design as D
import schlib as L

G = 2.54
PROJECT = "munink"
BY_REF = {p["ref"]: p for p in D.PARTS}
UU = json.load(open("sym_uuids.json")) if os.path.exists("sym_uuids.json") else {}
UU.setdefault("root", str(uuid.uuid4()))
UU.setdefault("syms", {})
UU.setdefault("sheets", {})
ROOT = UU["root"]
RAILS = ["GND", "VBUS", "VSYS", "VBAT", "3V3", "3V3_MCU", "3V3_SENS", "3V3_EPD"]


def U():
    return str(uuid.uuid4())


def arial(text):
    """Every text item in Arial (KiCad falls back to its own font where Arial is missing)."""
    return re.sub(r'\(font \(size', '(font (face "Arial") (size', text)


def q(s):
    return L.q(str(s))


def f(v):
    return f"{v:.2f}".rstrip("0").rstrip(".") if "." in f"{v:.2f}" else f"{v}"


# ------------------------------------------------------------ symbol library
def ic_symbols():
    pi, po, bi, inp, out, pas, nc = "power_in", "power_out", "bidirectional", "input", "output", "passive", "no_connect"
    S = {}
    S["U1"] = L.box("munink:BQ25180", "U", "BQ25180", {
        "L": [("A2", "IN", pi), None, None, None, None, None, None, None, ("D1", "TS/~{MR}", bi)],
        "R": [("B2", "SYS", po), None, ("C2", "BAT", pi), None, None, None, None, None,
              ("A1", "~{INT}", out), ("B1", "SCL", inp), ("C1", "SDA", bi)],
        "B": [("D2", "GND", pi)]}, width=15.24, desc="1A I2C linear charger with power path and ship mode")
    S["U3"] = L.box("munink:MAX17048", "U", "MAX17048", {
        "L": [("3", "VDD", pi), ("2", "CELL", inp), None, ("1", "CTG", pas), ("6", "QSTRT", inp)],
        "R": [("8", "SDA", bi), ("7", "SCL", inp), ("5", "~{ALRT}", out)],
        "B": [("4", "GND", pi), None, ("9", "EP", pas)]}, width=12.7, desc="1-cell fuel gauge, ModelGauge")
    S["Q1"] = L.box("munink:8205A", "Q", "8205A", {
        "T": [("4", "G1", inp), None, ("5", "G2", inp)],
        "L": [("2", "S1", pas), ("3", "S1", pas)],
        "R": [("6", "S2", pas), ("7", "S2", pas)],
        "B": [("1", "D", pas), None, ("8", "D", pas)]},
        width=15.24, desc="Dual N-MOSFET, common drain (FET 1: S1/G1, FET 2: S2/G2)")
    S["U4"] = L.box("munink:DW01A", "U", "DW01A", {
        "L": [("5", "VCC", pi), ("6", "GND", pi)],
        "R": [("2", "CS", inp), ("4", "TD", pas)],
        "B": [("1", "OD", out), None, ("3", "OC", out)]}, width=12.7, desc="1-cell Li-ion protection")
    S["U2"] = L.box("munink:TPS62840DLC", "U", "TPS62840DLC", {
        "L": [("2", "VIN", pi), None, ("4", "EN", inp), None, ("3", "MODE", inp), ("6", "STOP", inp)],
        "R": [("7", "SW", po), None, ("8", "VOS", inp), None, ("5", "VSET", pas)],
        "B": [("1", "GND", pi)]}, width=12.7, desc="750 mA, 60 nA Iq step-down converter")
    S["U6"] = L.box("munink:LIS2DW12", "U", "LIS2DW12", {
        "L": [("9", "VDD", pi), ("10", "VDD_IO", pi), ("2", "CS", inp), ("3", "SDO/SA0", bi), None, ("5", "NC", pas), ("7", "RES", pas)],
        "R": [("4", "SDA", bi), ("1", "SCL", inp), None, ("12", "INT1", out), ("11", "INT2", out)],
        "B": [("6", "GND", pi), None, ("8", "GND", pi)]}, width=12.7, desc="3-axis accelerometer, I2C")
    panel = [(str(i), BY_REF["J5"]["names"][str(i)].split(":", 1)[1], pas) for i in range(1, 25)]
    S["J5"] = L.box("munink:FH12-24S_GDEY029T94", "J", "FH12-24S-0.5SH", {
        "R": panel, "B": [("MP", "MP", pas)]}, width=15.24,
        desc="24-pin 0.5 mm bottom-contact FPC, wired for the GDEY029T94 panel (pin n = panel pin n)")
    return S


def lib_for(p):
    r = re.match(r"[A-Z]+", p["ref"]).group(0)
    return {
        "R": ("Device", "R"), "JP": ("Device", "R"), "C": ("Device", "C"), "L": ("Device", "L"),
        "RT": ("Device", "Thermistor_NTC"), "SW": ("Switch", "SW_Push"), "TP": ("Connector", "TestPoint"),
        "H": ("Mechanical", "MountingHole"), "FID": ("Mechanical", "Fiducial"),
    }.get(r) or {
        "D1": ("Power_Protection", "USBLC6-2SC6"), "Q2": ("Transistor_FET", "AO3400A"),
        "U4": ("Battery_Management", "DW01A"), "U5": ("RF_Module", "ESP32-C6-MINI-1"),
        "U7": ("Sensor_Temperature", "TMP1075DGK"), "U8": ("Power_Management", "TPS22917DBV"),
        "J1": ("Connector_Generic", "Conn_01x04"), "J2": ("Connector_Generic_MountingPin", "Conn_01x04_MountingPin"),
        "J3": ("Connector_Generic_MountingPin", "Conn_01x02_MountingPin"),
        "J6": ("Connector_Generic", "Conn_01x08"), "J7": ("Connector_Generic", "Conn_01x02"),
        "J8": ("Connector_Generic", "Conn_01x02"),
    }.get(p["ref"]) or (("Device", "D_Schottky") if p["ref"] in ("D2", "D3", "D4") else None)


SYMS = {}
IC = ic_symbols()


def symbol_for(ref):
    if ref in IC:
        s = IC[ref]
    else:
        libn, name = lib_for(BY_REF[ref])
        key = f"{libn}:{name}"
        if key not in SYMS:
            SYMS[key] = L.from_lib(libn, name)
        s = SYMS[key]
    SYMS[s.libid] = s
    return s


def power_symbol(net):
    libid = f"munink_power:{net}"
    if libid not in SYMS:
        if net == "GND":
            SYMS[libid] = L.renamed_power("power", "GND", net, libid)
        else:
            SYMS[libid] = L.renamed_power("power", "VCC", net, libid)
    return SYMS[libid]


# ------------------------------------------------------------ sheets
class Sheet:
    def __init__(self, name, fname, paper="A4", title=None):
        self.name, self.fname, self.paper = name, fname, paper
        self.title = title or name
        self.uuid = UU["sheets"].setdefault(name, U())
        self.items = []
        self.wires = []           # ((x1,y1),(x2,y2))
        self.points = []          # pin and label connection points
        self.placed = {}          # ref -> (sym, at, rot, mirror)
        self.npwr = 0
        self.libids = set()
        self.no_autolabel = set()

    # ---- placement
    def part(self, ref, x, y, rot=0, mirror=None, fields=None):
        sym = symbol_for(ref)
        self.libids.add(sym.libid)
        at = (x * G, y * G)
        self.placed[ref] = (sym, at, rot, mirror)
        self.items.append(("sym", ref, sym, at, rot, mirror, fields or {}))
        return self

    def P(self, ref, pin):
        sym, at, rot, mirror = self.placed[ref]
        return L.pin_end(sym, pin, at, rot, mirror)

    def out(self, ref, pin, n=1.0):
        """Point n grid units out from a pin, with a wire."""
        sym, at, rot, mirror = self.placed[ref]
        a = self.P(ref, pin)
        dx, dy = L.pin_dir(sym, pin, rot, mirror)
        b = (round(a[0] + dx * n * G, 2), round(a[1] + dy * n * G, 2))
        self.wire(a, b)
        return b

    # ---- connections
    def wire(self, *pts, vfirst=False):
        pts = [tuple(round(c, 2) for c in p) for p in pts]
        for a, b in zip(pts, pts[1:]):
            if a[0] != b[0] and a[1] != b[1]:
                m = (a[0], b[1]) if vfirst else (b[0], a[1])
                self.wires += [(a, m), (m, b)]
            elif a != b:
                self.wires.append((a, b))
        return pts[-1]

    def pwr(self, net, pt, rot=0):
        s = power_symbol(net)
        self.libids.add(s.libid)
        self.npwr += 1
        self.items.append(("pwr", net, s, pt, rot))

    def gnd(self, pt):
        self.pwr("GND", pt)

    def to_gnd(self, ref, pin, n=1.0):
        self.gnd(self.out(ref, pin, n))

    def gl(self, name, pt, side="R", shape="bidirectional"):
        self.items.append(("gl", name, pt, side, shape))

    def lab(self, name, pt, side="R"):
        self.items.append(("lab", name, pt, side))

    def nc(self, pt):
        self.items.append(("nc", pt))

    def text(self, s, x, y, size=1.27, bold=False):
        self.items.append(("text", s, (x * G, y * G), size, bold))

    # ---- common shapes
    def shunt(self, ref, x, y, gnd_pin="2"):
        """Vertical 2-pin part: the non-GND pin at grid (x, y), GND pin below with a GND symbol."""
        top = "1" if gnd_pin == "2" else "2"
        self.part(ref, x, y + 1.5, 0 if top == "1" else 180)
        self.gnd(self.P(ref, gnd_pin))
        return self.P(ref, top)

    def rail_cap(self, ref, x, y, rail):
        """Decoupling cap with its rail symbol above and GND below; returns nothing."""
        top = self.shunt(ref, x, y)
        self.pwr(rail, top)

    # ---- output
    def junctions(self):
        ends = {}
        for a, b in self.wires:
            for p in (a, b):
                ends[p] = ends.get(p, 0) + 1
        pts = set()
        for p, n in ends.items():
            extra = sum(1 for c in self.points if c == p)
            if n + extra >= 3:
                pts.add(p)
        return pts

    def split_wires(self):
        """Break wires wherever another wire, pin or label ends on them, so KiCad sees the T."""
        pts = set(self.points)
        for a, b in self.wires:
            pts.add(a)
            pts.add(b)
        out = []
        for a, b in self.wires:
            cuts = sorted([p for p in pts if on(p, a, b)], key=lambda p: abs(p[0] - a[0]) + abs(p[1] - a[1]))
            chain = [a] + cuts + [b]
            out += [(u, v) for u, v in zip(chain, chain[1:]) if u != v]
        # drop duplicates
        seen, uniq = set(), []
        for a, b in out:
            k = (a, b) if a <= b else (b, a)
            if k not in seen:
                seen.add(k)
                uniq.append((a, b))
        self.wires = uniq

    def label_local_nets(self):
        """Name every net that has no power symbol or label on this sheet, at one of its pins."""
        named = {it[1] for it in self.items if it[0] in ("gl", "lab", "pwr")}
        done = set(named)
        for ref, (sym, at, rot, mirror) in self.placed.items():
            for pad, net in BY_REF[ref]["pins"].items():
                if not net or net in done or pad not in sym.pins or net in self.no_autolabel:
                    continue
                n_here = sum(1 for r in self.placed for pp, nn in BY_REF[r]["pins"].items() if nn == net)
                if n_here < 2:
                    continue
                done.add(net)
                p = L.pin_end(sym, pad, at, rot, mirror)
                dx, dy = L.pin_dir(sym, pad, rot, mirror)
                side = {(1, 0): "R", (-1, 0): "L", (0, -1): "U", (0, 1): "D"}.get((dx, dy), "R")
                self.items.append(("lab", net, p, side))

    def shorts(self):
        """Union-find over wires, pins and labels; report groups that join different design nets."""
        par = {}

        def F(x):
            par.setdefault(x, x)
            while par[x] != x:
                par[x] = par[par[x]]
                x = par[x]
            return x

        def J(a, b):
            par[F(a)] = F(b)
        self.split_wires()
        for a, b in self.wires:
            J(a, b)
        want = {}
        for ref, (sym, at, rot, mirror) in self.placed.items():
            for pad in sym.pins:
                p = L.pin_end(sym, pad, at, rot, mirror)
                F(p)
                want.setdefault(p, set()).add((ref, pad, BY_REF[ref]["pins"].get(pad)))
        for it in self.items:
            if it[0] in ("gl", "lab"):
                want.setdefault(it[2], set()).add(("label", it[1], it[1]))
            if it[0] == "pwr":
                want.setdefault(it[3], set()).add(("pwr", it[1], it[1]))
        groups = {}
        for p, ws in want.items():
            groups.setdefault(F(p), set()).update(ws)
        bad = []
        for g, ws in groups.items():
            nets = {w[2] for w in ws if w[2]}
            if len(nets) > 1:
                bad.append((sorted(nets), sorted(ws)[:8]))
        for b in bad:
            print(f"  SHORT on {self.name}: {b[0]}  {b[1]}")
        return bad

    def render(self):
        self.shorts()
        self.label_local_nets()
        o = [f'(kicad_sch (version 20230121) (generator eeschema)', f'  (uuid {self.uuid})',
             f'  (paper "{self.paper}")',
             f'  (title_block (title {q("munink main board: " + self.title)}) (date "{DATE}") (rev "A") (company "munink")'
             f' (comment 1 {q("Generated from hardware/pcb/design.py by gen_sch.py")}))',
             "  (lib_symbols"]
        for libid in sorted(self.libids):
            o.append("    " + SYMS[libid].lib_text())
        o.append("  )")
        # register connection points for junction logic
        for it in self.items:
            if it[0] == "sym":
                _, ref, sym, at, rot, mirror, _f = it
                for num in sym.pins:
                    self.points.append(L.pin_end(sym, num, at, rot, mirror))
            elif it[0] == "pwr":
                self.points.append(it[3])
            elif it[0] in ("gl", "lab"):
                self.points.append(it[2])
        self.split_wires()
        for p in sorted(self.junctions()):
            o.append(f'  (junction (at {f(p[0])} {f(p[1])}) (diameter 0) (color 0 0 0 0) (uuid {U()}))')
        for a, b in self.wires:
            o.append(f'  (wire (pts (xy {f(a[0])} {f(a[1])}) (xy {f(b[0])} {f(b[1])})) '
                     f'(stroke (width 0) (type default)) (uuid {U()}))')
        for it in self.items:
            o.append(self.item(it))
        o.append(")")
        return arial("\n".join(o) + "\n")

    def inst(self, ref):
        return (f'(instances (project "{PROJECT}" (path "/{ROOT}/{self.uuid}" '
                f'(reference {q(ref)}) (unit 1))))')

    def item(self, it):
        kind = it[0]
        if kind == "sym":
            _, ref, sym, at, rot, mirror, fields = it
            p = BY_REF[ref]
            sid = UU["syms"].setdefault(ref, U())
            mir = f" (mirror {mirror})" if mirror else ""
            props = prop_positions(ref, sym, at, rot, mirror)
            for k, spec in (fields or {}).items():
                import schcheck as C
                gxx, gyy, al = spec if len(spec) == 3 else (*spec, "c")
                txt = ref if k == "Reference" else p["value"]
                w = C.text_w(txt, 1.27)
                cx = gxx * G + {"l": w / 2, "r": -w / 2}.get(al, 0)
                props[k] = (cx, gyy * G, 0, None, False)
            lc = LCSC_FOR(p)
            fp = p["fp"]
            out = [f'  (symbol (lib_id {q(sym.libid)}) (at {f(at[0])} {f(at[1])} {rot}){mir} (unit 1)',
                   f'    (in_bom {"no" if ref.startswith(("TP", "H", "FID")) else "yes"}) (on_board yes) (dnp no)'
                   + f' (uuid {sid})']
            vals = {"Reference": ref, "Value": p["value"], "Footprint": fp, "Datasheet": "",
                    "MPN": lc[1], "LCSC": lc[0]}
            for k in ("Reference", "Value", "Footprint", "Datasheet", "MPN", "LCSC"):
                x, y, ang, just, hide = props.get(k, (at[0], at[1], 0, None, True))
                ang = 90 if rot in (90, 270) else 0
                eff = '(font (size 1.27 1.27))' + (f' (justify {just})' if just else '') + (' hide' if hide else '')
                out.append(f'    (property {q(k)} {q(vals[k])} (at {f(x)} {f(y)} {ang}) (effects {eff}))')
            for num in sym.pins:
                out.append(f'    (pin {q(num)} (uuid {U()}))')
            out.append("    " + self.inst(ref))
            out.append("  )")
            return "\n".join(out)
        if kind == "pwr":
            _, net, sym, pt, prot = it
            ref = f"#PWR{len(PWR_REFS) + 1:03d}"
            PWR_REFS.append(ref)
            gnd = net == "GND"
            vy = pt[1] + (3.6 if gnd else -3.9)
            vx, vang, vjust = pt[0], 0, ""
            if prot in (90, 270):
                import schcheck as C
                w = C.text_w(net, 1.27)
                # GND turned 90 points right, a rail arrow turned 90 points left
                right = (prot == 90) == gnd
                d = 2.9 + w / 2 if gnd else 3.2 + w / 2
                vx, vy, vang = pt[0] + (d if right else -d), pt[1], 90
            return (f'  (symbol (lib_id {q(sym.libid)}) (at {f(pt[0])} {f(pt[1])} {prot}) (unit 1)\n'
                    f'    (in_bom yes) (on_board yes) (dnp no) (uuid {U()})\n'
                    f'    (property "Reference" "{ref}" (at {f(pt[0])} {f(pt[1] + (6.35 if gnd else -6.35))} 0) (effects (font (size 1.27 1.27)) hide))\n'
                    f'    (property "Value" {q(net)} (at {f(vx)} {f(vy)} {vang}) (effects (font (size 1.27 1.27))))\n'
                    f'    (property "Footprint" "" (at {f(pt[0])} {f(pt[1])} 0) (effects (font (size 1.27 1.27)) hide))\n'
                    f'    (property "Datasheet" "" (at {f(pt[0])} {f(pt[1])} 0) (effects (font (size 1.27 1.27)) hide))\n'
                    f'    (pin "1" (uuid {U()}))\n'
                    f'    {self.inst(ref)}\n  )')
        if kind == "gl":
            _, name, pt, side, shape = it
            ang = {"R": 0, "L": 180, "U": 90, "D": 270}[side]
            just = "left" if side in ("R", "U") else "right"
            return (f'  (global_label {q(name)} (shape {shape}) (at {f(pt[0])} {f(pt[1])} {ang}) (fields_autoplaced)\n'
                    f'    (effects (font (size 1.27 1.27)) (justify {just})) (uuid {U()})\n'
                    f'    (property "Intersheetrefs" "${{INTERSHEET_REFS}}" (at {f(pt[0])} {f(pt[1])} 0)'
                    f' (effects (font (size 1.27 1.27)) hide)))')
        if kind == "lab":
            _, name, pt, side = it
            ang = {"R": 0, "L": 180, "U": 90, "D": 270}[side]
            just = "left bottom" if side in ("R", "U") else "right bottom"
            return (f'  (label {q(name)} (at {f(pt[0])} {f(pt[1])} {ang}) '
                    f'(effects (font (size 1.27 1.27)) (justify {just})) (uuid {U()}))')
        if kind == "nc":
            pt = it[1]
            return f'  (no_connect (at {f(pt[0])} {f(pt[1])}) (uuid {U()}))'
        if kind == "text":
            _, s, (x, y), size, bold = it
            b = " bold" if bold else ""
            return (f'  (text {q(s)} (at {f(x)} {f(y)} 0) (effects (font (size {size} {size}){b}) '
                    f'(justify left bottom)) (uuid {U()}))')
        raise ValueError(kind)


PWR_REFS = []


def on(p, a, b):
    if a[0] == b[0] == p[0]:
        return min(a[1], b[1]) < p[1] < max(a[1], b[1])
    if a[1] == b[1] == p[1]:
        return min(a[0], b[0]) < p[0] < max(a[0], b[0])
    return False


def LCSC_FOR(p):
    from lcsc import LCSC
    if p["ref"].startswith(("TP", "H", "FID")):
        return ("", "")
    lc, mpn, _, _ = LCSC.get(p["value"], ("", p["mpn"], "", ""))
    return (lc, mpn or p["mpn"] or "")


def prop_positions(ref, sym, at, rot, mirror):
    """Where to put Reference and Value for a placed symbol. Small parts get centred text
    beside the body (right of it if the pins are on top and bottom, else above and below),
    sized from the text so nothing overlaps the body. ICs keep their library positions."""
    import schcheck as C
    x, y = at
    r = re.match(r"[A-Z]+", ref).group(0)
    out = {}
    if r in ("R", "C", "L", "JP", "RT", "D", "SW", "Q", "TP", "H", "FID") and ref not in ("D1",) and len(sym.pins) <= 3:
        pts, _ = C.lib_geometry(sym.node)
        if pts:
            b = C.box_of([L.transform(px, py, at, rot, mirror) for px, py in pts])
        else:
            b = (x - 1, y - 1, x + 1, y + 1)
        ends = [L.pin_end(sym, n, at, rot, mirror) for n in sym.pins]
        vertical = (len({round(e[1], 2) for e in ends}) > 1 or r == "TP") and r not in ("H", "FID")
        val = BY_REF[ref]["value"]
        hide_val = r in ("TP", "H", "FID")
        if vertical:
            gap = 0.9
            wr, wv = C.text_w(ref, 1.27), C.text_w(val, 1.27)
            cy = (b[1] + b[3]) / 2
            dy = 0 if hide_val else 1.27

            out["Reference"] = (b[2] + gap + wr / 2, cy - dy, 0, None, False)
            out["Value"] = (b[2] + gap + wv / 2, cy + dy, 0, None, hide_val)
        else:
            cx = (b[0] + b[2]) / 2
            out["Reference"] = (cx, b[1] - 1.3, 0, None, False)
            out["Value"] = (cx, b[3] + 1.3, 0, None, hide_val)
        return out
    import schcheck as C
    pts, _ = C.lib_geometry(sym.node)
    if pts and ref not in ("U8__",):
        b = C.box_of([L.transform(px, py, at, rot, mirror) for px, py in pts])
        ends = [L.pin_end(sym, n, at, rot, mirror) for n in sym.pins]
        top_pins = any(e[1] < b[1] - 0.1 for e in ends)
        val = BY_REF[ref]["value"]
        wr, wv = C.text_w(ref, 1.27), C.text_w(val, 1.27)
        if top_pins:
            # pins on top: put the text in the top-left corner, clear of the top and left pin wires
            out["Reference"] = (b[0] - 1.0 - wr / 2, b[1] - 4.4, 0, None, False)
            out["Value"] = (b[0] - 1.0 - wv / 2, b[1] - 1.9, 0, None, False)
        else:
            out["Reference"] = (b[0] + wr / 2, b[1] - 3.9, 0, None, False)
            out["Value"] = (b[0] + wv / 2, b[1] - 1.4, 0, None, False)
        return out
    if False:
        pass
    elif ref == "U8":
        out["Reference"] = (x - 7.62, y - 8.4, 0, "left", False)
        out["Value"] = (x - 7.62, y - 6.0, 0, "left", False)
    elif ref == "Q2":
        out["Reference"] = (x + 5.08, y - 1.27, 0, "left", False)
        out["Value"] = (x + 5.08, y + 1.27, 0, "left", False)
    else:
        for k in ("Reference", "Value"):
            node = next(c for c in sym.node if L.head(c) == "property" and L.unq(c[1]) == k)
            a = L.first(node, "at")
            px, py = L.transform(float(a[1]), float(a[2]), at, rot, mirror)
            eff = L.first(node, "effects")
            j = L.first(eff, "justify") if eff else None
            just = " ".join(j[1:]) if j else None
            out[k] = (px, py, 0, just, False)
    return out


# ------------------------------------------------------------ sheet layouts
# All coordinates are in grid units (2.54 mm). Sheets are A4 (117 x 82 grid) or A3.

def up(s, pt, n):
    """Wire straight up n grid units; returns the top point."""
    return s.wire(pt, (pt[0], pt[1] - n * G))


def dn(s, pt, n):
    return s.wire(pt, (pt[0], pt[1] + n * G))


def rt(s, pt, n):
    return s.wire(pt, (pt[0] + n * G, pt[1]))


def lf(s, pt, n):
    return s.wire(pt, (pt[0] - n * G, pt[1]))


def gx(pt):
    return pt[0] / G


def gy(pt):
    return pt[1] / G


def sheet_usb():
    s = Sheet("USB input", "usb.kicad_sch")
    s.text("USB input", 8, 8, 2.5, True)
    s.text("Face-mounted USB-C breakout, hand-wired to J1 (0.1 inch header) or J2 (JST PH). Fit one.", 8, 10.5)
    s.text("The breakout must have 5.1k pull-downs on CC1 and CC2; this board has none.", 8, 12)
    # J1 lines run straight across to the MCU labels; D1 sits on the lines.
    s.part("J1", 20, 30, 0, "y", fields={"Reference": (18.3, 29.5, "r"), "Value": (18.3, 30.5, "r")})
    vb = rt(s, s.P("J1", "1"), 6)
    s.pwr("VBUS", up(s, vb, 2))
    dn_ = rt(s, s.P("J1", "2"), 46)
    dp_ = rt(s, s.P("J1", "3"), 46)
    s.gl("USB_DN", dn_, "R")
    s.gl("USB_DP", dp_, "R")
    g = rt(s, s.P("J1", "4"), 3)
    s.gnd(dn(s, g, 1))
    s.part("D1", 44, 40, fields={"Reference": (51.5, 39.5, "l"), "Value": (51.5, 40.5, "l")})
    s.wire(s.P("D1", "3"), (38 * G, s.P("D1", "3")[1]), (38 * G, s.P("J1", "2")[1]))
    s.wire(s.P("D1", "1"), (40 * G, s.P("D1", "1")[1]), (40 * G, s.P("J1", "3")[1]))
    s.wire(s.P("D1", "4"), (50 * G, s.P("D1", "4")[1]), (50 * G, s.P("J1", "2")[1]))
    s.wire(s.P("D1", "6"), (48 * G, s.P("D1", "6")[1]), (48 * G, s.P("J1", "3")[1]))
    s.gnd(dn(s, s.P("D1", "2"), 1))
    s.pwr("VBUS", up(s, s.P("D1", "5"), 1))
    s.text("D1: I/O1 = D+, I/O2 = D-. The lines pass through the package.", 34, 48)
    # J2 in parallel, by label
    s.part("J2", 20, 58, 0, "y", fields={"Reference": (18.3, 57.5, "r"), "Value": (18.3, 58.5, "r")})
    s.pwr("VBUS", up(s, rt(s, s.P("J2", "1"), 6), 2))
    s.lab("USB_DN", rt(s, s.P("J2", "2"), 8), "R")
    s.lab("USB_DP", rt(s, s.P("J2", "3"), 8), "R")
    s.gnd(dn(s, rt(s, s.P("J2", "4"), 3), 1))
    s.nc(s.P("J2", "MP"))
    s.text("J2 is in parallel with J1 (same order: V, D-, D+, G).", 34, 60)
    return s


def sheet_charger():
    s = Sheet("Charger", "charger.kicad_sch")
    s.text("Charger: BQ25180 (I2C 0x6A)", 8, 8, 2.5, True)
    s.text("SYS = 4.5 V on USB, battery otherwise. Ship mode from the button (hold 10 s) or I2C; press it or plug in USB to wake.", 8, 10.5)
    s.part("U1", 56, 36)
    # IN: rail up, C1 to the left
    a = lf(s, s.P("U1", "A2"), 6)
    s.pwr("VBUS", up(s, a, 3))
    c = lf(s, a, 4)
    s.shunt("C1", gx(c), gy(c))
    # TS/MR: NTC and the user button (SW2 on the board, J7 to the rear button)
    t = lf(s, s.P("U1", "D1"), 8)
    s.shunt("RT1", gx(t), gy(t))
    t2 = lf(s, t, 8)
    s.part("SW2", gx(t2), gy(t2) + 2, 270)
    s.wire(t2, s.P("SW2", "1"))
    s.gnd(s.P("SW2", "2"))
    s.gl("CHG_TS", lf(s, t2, 3), "L", "passive")
    s.gnd(dn(s, s.P("U1", "D2"), 1))
    # SYS and BAT go up to rails, caps hang from the top
    b = rt(s, s.P("U1", "B2"), 4)
    bt = up(s, b, 5)
    s.pwr("VSYS", bt)
    c2 = rt(s, bt, 3)
    s.shunt("C2", gx(c2), gy(c2))
    v = rt(s, s.P("U1", "C2"), 12)
    vt = up(s, v, 7)
    s.pwr("VBAT", vt)
    c3 = rt(s, vt, 3)
    s.shunt("C3", gx(c3), gy(c3))
    # INT with pull-up, I2C
    i = rt(s, s.P("U1", "A1"), 6)
    s.part("R1", gx(i), gy(i) - 1.5, 180)
    s.wire(i, s.P("R1", "1"))
    s.pwr("3V3", s.P("R1", "2"))
    s.gl("CHG_INT", rt(s, i, 12), "R", "output")
    s.gl("I2C_SCL", rt(s, s.P("U1", "B1"), 18), "R", "input")
    s.gl("I2C_SDA", rt(s, s.P("U1", "C1"), 18), "R")
    s.text("RT1: 10k NTC (B 3435) on the board next to U1, for JEITA charge limits.", 8, 56)
    s.text("Firmware: disable the I2C watchdog (else charge current returns to 10 mA after 160 s), then set ICHG.", 8, 57.5)
    return s


def sheet_battery():
    s = Sheet("Battery", "battery.kicad_sch")
    s.text("Battery: connector, protection, fuel gauge", 8, 8, 2.5, True)
    s.text("LiPo on J3. DW01A + 8205A open the negative leg (about 4.3 V / 2.4 V / 3 A). GND = system ground, BAT_NEG = cell -.", 8, 10.5)
    s.part("J3", 12, 22, 0, "y", fields={"Reference": (10.3, 21.5, "r"), "Value": (10.3, 22.5, "r")})
    s.nc(s.P("J3", "MP"))
    s.text("Pin 1 = + (red)", 5.5, 27.5)
    bp = s.P("J3", "1")
    # BAT_P along the top: BAT_P label, R2 tap, JP1 to VBAT
    s.part("JP1", 50, gy(bp), 90)
    s.wire(bp, s.P("JP1", "1"))
    s.gl("BAT_P", up(s, (18 * G, bp[1]), 2), "U", "passive")
    s.pwr("VBAT", up(s, rt(s, s.P("JP1", "2"), 4), 2))
    s.text("JP1 I_BAT: lift to measure battery current", 40, 26)
    # DW01A
    s.part("U4", 36, 34)
    s.part("R2", 24, gy(bp) + 1.5, 0)
    vcc = s.P("U4", "5")
    s.wire(s.P("R2", "2"), (24 * G, vcc[1]), vcc)
    s.part("C4", 27, gy(vcc) + 1.5, 0)
    s.nc(s.P("U4", "4"))
    # Q1 under U4: gates straight down from OD/OC
    s.part("Q1", 36, 48, fields={"Reference": (43.5, 47.5, "l"), "Value": (43.5, 48.5, "l")})
    s.wire(s.P("U4", "1"), s.P("Q1", "4"))
    s.wire(s.P("U4", "3"), s.P("Q1", "5"))
    # BAT_NEG: J3 pin 2, C4, U4 GND and the S1 pins on one line
    s1a, s1b = s.P("Q1", "2"), s.P("Q1", "3")
    ybus = s1a[1]
    xj = s1a[0] - 2 * G
    s.wire(s1b, (xj, s1b[1]), (xj, ybus))
    s.wire(s.P("J3", "2"), (16 * G, s.P("J3", "2")[1]), (16 * G, ybus), s1a)
    s.wire(s.P("C4", "2"), (27 * G, ybus))
    g6 = lf(s, s.P("U4", "6"), 1)
    s.wire(g6, (g6[0], ybus))
    s.lab("BAT_NEG", (20 * G, ybus), "R")
    # S2 to GND, drains joined
    s2a, s2b = s.P("Q1", "6"), s.P("Q1", "7")
    xg = s2a[0] + 2 * G
    s.wire(s2a, (xg, s2a[1]))
    s.wire(s2b, (xg, s2b[1]), (xg, s2a[1]))
    s.gnd(dn(s, (xg, s2b[1]), 1))
    d1, d8 = s.P("Q1", "1"), s.P("Q1", "8")
    s.wire(d1, (d1[0], d1[1] + G), (d8[0], d8[1] + G), d8)
    s.lab("FET_D", (d8[0], d8[1] + G), "R")
    # current sense
    cs = rt(s, s.P("U4", "2"), 5)
    s.part("R3", gx(cs) + 1.5, gy(cs), 90)
    s.wire(cs, s.P("R3", "1"))
    s.gnd(dn(s, rt(s, s.P("R3", "2"), 1), 1))
    s.text("Q1 FET 1 (S1, G1) blocks discharge (OD); FET 2 (S2, G2) blocks charge (OC).", 8, 58)
    # Fuel gauge
    s.part("U3", 92, 36)
    vd = lf(s, s.P("U3", "3"), 4)
    s.wire(s.P("U3", "2"), (vd[0], s.P("U3", "2")[1]), vd)
    vt = up(s, vd, 5)
    s.pwr("VBAT", vt)
    c5 = lf(s, vt, 4)
    s.shunt("C5", gx(c5), gy(c5))
    xq = s.P("U3", "1")[0] - 2 * G
    s.wire(s.P("U3", "1"), (xq, s.P("U3", "1")[1]))
    s.wire(s.P("U3", "6"), (xq, s.P("U3", "6")[1]), (xq, s.P("U3", "1")[1]))
    s.gnd(dn(s, (xq, s.P("U3", "6")[1]), 1))
    gp, ep = s.P("U3", "4"), s.P("U3", "9")
    s.wire(gp, (gp[0], gp[1] + G), (ep[0], ep[1] + G), ep)
    s.gnd(dn(s, (gp[0], gp[1] + G), 1))
    s.gl("I2C_SDA", rt(s, s.P("U3", "8"), 6), "R")
    s.gl("I2C_SCL", rt(s, s.P("U3", "7"), 6), "R", "input")
    s.gl("SENS_ALERT", rt(s, s.P("U3", "5"), 6), "R", "output")
    s.text("MAX17048 fuel gauge (0x36), on VBAT, no sense resistor. CTG, QSTRT unused (GND).", 74, 52)
    return s

def sheet_buck():
    s = Sheet("3V3 buck", "buck.kicad_sch")
    s.text("3.3 V buck: TPS62840DLC", 8, 8, 2.5, True)
    s.text("VSET resistor R4 = 267k 1% selects 3.3 V (read once at start-up). EN tied to VIN: always on. MODE = GND: power save. STOP = GND.", 8, 10.5)
    s.part("U2", 50, 34)
    vin = lf(s, s.P("U2", "2"), 6)
    s.pwr("VSYS", up(s, vin, 3))
    s.wire(s.P("U2", "4"), (gx(vin) * G + 2 * G, s.P("U2", "4")[1]), (gx(vin) * G + 2 * G, vin[1]))
    c6 = lf(s, vin, 4)
    s.shunt("C6", gx(c6), gy(c6))
    for pin in ("3", "6"):
        s.wire(s.P("U2", pin), (s.P("U2", pin)[0] - 2 * G, s.P("U2", pin)[1]))
    xm = s.P("U2", "3")[0] - 2 * G
    s.wire((xm, s.P("U2", "3")[1]), (xm, s.P("U2", "6")[1]))
    s.gnd(dn(s, (xm, s.P("U2", "6")[1]), 1))
    s.gnd(dn(s, s.P("U2", "1"), 1))
    sw = rt(s, s.P("U2", "7"), 2)
    s.part("L1", gx(sw) + 2.5, gy(sw), 90)
    s.wire(sw, s.P("L1", "1"))
    o = rt(s, s.P("L1", "2"), 5)
    s.pwr("3V3", up(s, o, 3))
    s.shunt("C7", gx(o), gy(o))
    s.wire(s.P("U2", "8"), (gx(o) * G - 2 * G, s.P("U2", "8")[1]), (gx(o) * G - 2 * G, o[1]))
    vs = rt(s, s.P("U2", "5"), 3)
    s.shunt("R4", gx(vs), gy(vs))
    s.text("Output feedback (VOS) is taken after L1, at C7.", 8, 46)
    return s


def sheet_mcu():
    s = Sheet("MCU", "mcu.kicad_sch")
    s.text("MCU: ESP32-C6-MINI-1-N4", 8, 8, 2.5, True)
    s.text("4 MB flash, PCB antenna (antenna end on the board edge, copper keepout on all layers).", 8, 10.5)
    s.part("U5", 56, 38)
    # 3V3_MCU from 3V3 through JP2, with C8/C9 at the pin
    p3 = up(s, s.P("U5", "3"), 7)
    s.pwr("3V3_MCU", p3)
    c = rt(s, p3, 4)
    s.shunt("C8", gx(c), gy(c))
    c = rt(s, c, 5)
    s.shunt("C9", gx(c), gy(c))
    s.part("JP2", 30, 18, 90)
    s.pwr("3V3", lf(s, s.P("JP2", "1"), 2))
    s.pwr("3V3_MCU", rt(s, s.P("JP2", "2"), 2))
    s.text("JP2 I_MCU: lift to measure MCU current", 24, 21.5)
    s.gnd(dn(s, s.P("U5", "1"), 1))
    # left side
    s.gl("ESP_EN", lf(s, s.P("U5", "8"), 6), "L", "passive")
    for pin, net, shape in (("12", "ACC_INT1", "input"), ("13", "CHG_INT", "input"), ("5", "SENS_ALERT", "input"),
                            ("6", "EPD_PWR_EN", "output"), ("15", "I2C_SDA", "bidirectional"),
                            ("16", "I2C_SCL", "output")):
        s.gl(net, lf(s, s.P("U5", pin), 6), "L", shape)
    s.gl("ESP_IO8", lf(s, s.P("U5", "22"), 6), "L", "passive")
    s.gl("BTN_BOOT", lf(s, s.P("U5", "23"), 6), "L", "passive")
    for pin in ("32", "33", "34", "35", "4", "7", "21"):
        s.nc(s.P("U5", pin))
    # headlights and spare button: label each pin on whichever side it sits
    for pin, net, shape in (("9", "BTN2", "input"), ("10", "LED_B", "output"), ("19", "LED_R", "output"),
                            ("20", "LED_G", "output")):
        dx, _ = L.pin_dir(s.placed["U5"][0], pin, 0, None)
        s.gl(net, s.out("U5", pin, 6), "L" if dx < 0 else "R", shape)
    # right side
    for pin, net, shape in (("31", "UART_TX", "output"), ("30", "UART_RX", "input"), ("17", "USB_DN", "bidirectional"),
                            ("18", "USB_DP", "bidirectional"), ("24", "EPD_MOSI", "output"), ("25", "EPD_SCK", "output"),
                            ("26", "EPD_CS", "output"), ("27", "EPD_DC", "output"), ("28", "EPD_RST", "output"),
                            ("29", "EPD_BUSY", "input")):
        s.gl(net, rt(s, s.P("U5", pin), 6), "R", shape)
    # bus pull-ups
    for i, (ref, net) in enumerate((("R8", "I2C_SDA"), ("R9", "I2C_SCL"), ("R10", "SENS_ALERT"))):
        x = 90 + i * 9
        s.part(ref, x, 26, 180)
        s.pwr("3V3", s.P(ref, "2"))
        s.gl(net, dn(s, s.P(ref, "1"), 2), "D")
    s.text("Bus pull-ups to 3V3", 88, 20, 1.5, True)
    s.text("R8, R9 4k7 (I2C); R10 10k (open-drain alert)", 88, 21.5)
    # reset and boot strapping
    bx, byy = 14, 66
    s.text("Reset and boot strapping", 8, 57, 1.5, True)
    s.part("R5", bx, byy - 1.5, 0)
    s.pwr("3V3_MCU", s.P("R5", "1"))
    en = s.P("R5", "2")
    c10 = rt(s, en, 4)
    s.shunt("C10", gx(c10), gy(c10))
    s.gl("ESP_EN", lf(s, en, 2), "L", "passive")
    s.part("R7", bx + 14, byy - 1.5, 0)
    s.pwr("3V3_MCU", s.P("R7", "1"))
    s.gl("ESP_IO8", rt(s, s.P("R7", "2"), 3), "R", "passive")
    s.part("R6", bx + 26, byy - 1.5, 0)
    s.pwr("3V3_MCU", s.P("R6", "1"))
    b9 = s.P("R6", "2")
    s.part("SW1", gx(b9), gy(b9) + 3, 270)
    s.wire(b9, s.P("SW1", "1"))
    s.gnd(s.P("SW1", "2"))
    s.gl("BTN_BOOT", rt(s, b9, 4), "R", "passive")
    s.text("Download mode: hold BOOT (SW1) during reset. IO8 must be high.", 8, 74)
    s.text("Deep-sleep wake pins are IO0 to IO7: ACC_INT1 (IO0), CHG_INT (IO1), SENS_ALERT (IO2).", 8, 75.5)
    s.text("IO3 holds EPD_PWR_EN low in sleep. IO4: spare button BTN2 (wakes). IO5, IO14, IO15: headlight LEDs.", 8, 77)
    return s
def sheet_sensors():
    s = Sheet("Sensors", "sensors.kicad_sch")
    s.text("Sensors: LIS2DW12 accelerometer (0x19), TMP1075 temperature (0x48)", 8, 8, 2.5, True)
    s.text("Both on 3V3_SENS (JP3 lets you measure their current). INT1 wakes the MCU; ALERT is shared with the fuel gauge.", 8, 10.5)
    s.part("JP3", 14, 20, 90)
    s.pwr("3V3", lf(s, s.P("JP3", "1"), 2))
    s.pwr("3V3_SENS", rt(s, s.P("JP3", "2"), 2))
    s.text("JP3 I_SENS", 12, 17)
    s.part("U6", 40, 40)
    xs = s.P("U6", "9")[0] - 3 * G
    for pin in ("9", "10", "2", "3"):
        s.wire(s.P("U6", pin), (xs, s.P("U6", pin)[1]))
    s.wire((xs, s.P("U6", "9")[1]), (xs, s.P("U6", "3")[1]))
    top = up(s, (xs, s.P("U6", "9")[1]), 4)
    s.pwr("3V3_SENS", top)
    c = lf(s, top, 4)
    s.shunt("C11", gx(c), gy(c))
    c = lf(s, c, 4)
    s.shunt("C12", gx(c), gy(c))
    for pin in ("5", "7"):
        s.wire(s.P("U6", pin), (xs, s.P("U6", pin)[1]))
    s.wire((xs, s.P("U6", "5")[1]), (xs, s.P("U6", "7")[1]))
    s.gnd(dn(s, (xs, s.P("U6", "7")[1]), 1))
    g6, g8 = s.P("U6", "6"), s.P("U6", "8")
    s.wire(g6, (g6[0], g6[1] + G), (g8[0], g8[1] + G), g8)
    s.gnd(dn(s, (g6[0], g6[1] + G), 1))
    s.gl("I2C_SDA", rt(s, s.P("U6", "4"), 8), "R")
    s.gl("I2C_SCL", rt(s, s.P("U6", "1"), 8), "R", "input")
    s.gl("ACC_INT1", rt(s, s.P("U6", "12"), 8), "R", "output")
    s.nc(s.P("U6", "11"))
    s.text("CS and SDO/SA0 tied to VDD: I2C, address 0x19. Their internal pull-ups then draw nothing", 14, 54)
    s.text("(SA0 to GND would cost about 150 uA). NC (5) and RES (7) to GND per datasheet.", 14, 55.5)
    s.part("U7", 92, 40)
    t = up(s, s.P("U7", "8"), 5)
    s.pwr("3V3_SENS", t)
    c = rt(s, t, 5)
    s.shunt("C13", gx(c), gy(c))
    xa = s.P("U7", "7")[0] - 2 * G
    for pin in ("5", "6", "7"):
        s.wire(s.P("U7", pin), (xa, s.P("U7", pin)[1]))
    s.wire((xa, s.P("U7", "7")[1]), (xa, s.P("U7", "5")[1]))
    s.gnd(dn(s, (xa, s.P("U7", "5")[1]), 1))
    s.gnd(dn(s, s.P("U7", "4"), 1))
    s.gl("I2C_SDA", rt(s, s.P("U7", "1"), 6), "R")
    s.gl("I2C_SCL", rt(s, s.P("U7", "2"), 6), "R", "input")
    s.gl("SENS_ALERT", rt(s, s.P("U7", "3"), 6), "R", "output")
    s.text("A0 to A2 = GND: address 0x48", 84, 50)
    return s


def sheet_epaper():
    s = Sheet("E-paper", "epaper.kicad_sch", paper="A3")
    s.text("E-paper: GDEY029T94 (SSD1680) on J5", 8, 8, 2.5, True)
    s.text("U8 switches the panel supply. The SSD1680 runs the boost (Q2, L2, D2) and the charge pump (C17, D3, D4) for the gate rails (about +20 V / -20 V).", 8, 10.5)
    # load switch
    s.part("U8", 40, 26)
    vin = lf(s, s.P("U8", "1"), 8)
    s.pwr("3V3", up(s, vin, 2))
    c = lf(s, vin, 10)
    s.shunt("C14", gx(c), gy(c))
    on = lf(s, s.P("U8", "3"), 4)
    s.shunt("R11", gx(on), gy(on))
    s.gl("EPD_PWR_EN", lf(s, on, 3), "L", "input")
    s.nc(s.P("U8", "4"))
    s.gnd(dn(s, s.P("U8", "2"), 1))
    vo = rt(s, s.P("U8", "6"), 4)
    s.wire(s.P("U8", "5"), (vo[0], s.P("U8", "5")[1]), vo)
    s.pwr("3V3_EPD", up(s, vo, 2))
    c = rt(s, vo, 4)
    s.shunt("C15", gx(c), gy(c))
    c = rt(s, c, 5)
    s.shunt("C16", gx(c), gy(c))
    s.text("QOD to VOUT: output discharged when off. CT open: fastest turn-on.", 22, 35)
    # boost: L2 into the switch node, Q2 below it, D2 to VGH
    by = 54
    s.part("L2", 20, by, 90)
    s.pwr("3V3_EPD", up(s, lf(s, s.P("L2", "1"), 2), 1))
    sw = rt(s, s.P("L2", "2"), 8)
    s.part("Q2", gx(sw) - 1, by + 5)
    s.wire(sw, s.P("Q2", "3"))
    rese = dn(s, s.P("Q2", "2"), 2)
    s.shunt("R13", gx(rese), gy(rese))
    s.lab("EPD_RESE", rt(s, rese, 5), "R")
    gdr = lf(s, s.P("Q2", "1"), 4)
    s.shunt("R12", gx(gdr), gy(gdr))
    s.lab("EPD_GDR", lf(s, gdr, 8), "L")
    a = rt(s, sw, 14)
    s.part("D2", gx(a) + 4, by, 180)                    # anode (2) on the left
    s.wire(a, s.P("D2", "2"))
    s.lab("EPD_VGH", rt(s, s.P("D2", "1"), 4), "R")
    s.part("C17", gx(a), by + 3, 0)
    s.wire(a, s.P("C17", "1"))
    pump = dn(s, s.P("C17", "2"), 8)
    s.part("D4", gx(pump) - 4, gy(pump), 0)             # K (1) left = GND, A (2) right = PUMP
    s.wire(pump, s.P("D4", "2"))
    s.gnd(dn(s, lf(s, s.P("D4", "1"), 1), 1))
    s.part("D3", gx(pump) + 4, gy(pump), 0)             # K (1) left = PUMP, A (2) right = VGL
    s.wire(pump, s.P("D3", "1"))
    s.lab("EPD_VGL", rt(s, s.P("D3", "2"), 4), "R")
    s.text("SSD1680 drives Q2 from GDR and senses its current on RESE across R13.", 8, 76)
    s.text("D2 rectifies the switch node into VGH; C17, D4 and D3 pump it negative into VGL.", 8, 77.5)
    # panel connector
    s.part("J5", 104, 46)
    nets = BY_REF["J5"]["pins"]
    gl = {"EPD_BUSY": "output", "EPD_RST": "input", "EPD_DC": "input", "EPD_CS": "input",
          "EPD_SCK": "input", "EPD_MOSI": "input"}
    for i in range(1, 25):
        pin = str(i)
        n = nets[pin]
        if n is None:
            s.nc(s.P("J5", pin))
        elif n == "GND":
            rt(s, s.P("J5", pin), 18)
        elif n == "3V3_EPD":
            pass
        elif n in gl:
            s.gl(n, rt(s, s.P("J5", pin), 6), "R", gl[n])
        else:
            s.lab(n, rt(s, s.P("J5", pin), 4), "R")
    e15, e16 = s.P("J5", "15"), s.P("J5", "16")
    x3 = e15[0] + 2 * G
    s.wire(e16, (x3, e16[1]), (x3, e15[1]))
    s.wire(e15, (x3, e15[1]))
    s.pwr("3V3_EPD", rt(s, (x3, e15[1]), 8), 270)
    xg = s.P("J5", "8")[0] + 18 * G
    s.wire((xg, s.P("J5", "8")[1]), (xg, s.P("J5", "24")[1] + 3 * G))
    s.gnd((xg, s.P("J5", "24")[1] + 3 * G))
    s.nc(s.P("J5", "MP"))
    s.text("BS1 (8) = GND: 4-wire SPI. Not connected: 1, 4 (NC), 6, 7 (TSCL, TSDA), 19 (VPP).", 88, 80)
    # panel rail caps
    caps = [("C18", "EPD_VDD"), ("C19", "EPD_VSH1"), ("C20", "EPD_VGH"), ("C21", "EPD_VSL"),
            ("C22", "EPD_VGL"), ("C23", "EPD_VCOM"), ("C24", "EPD_VSH2")]
    for k, (ref, net) in enumerate(caps):
        x = 90 + k * 8
        top = s.shunt(ref, x, 92)
        s.lab(net, up(s, top, 2), "R")
    s.text("Panel rail caps, placed at J5: 1 uF 50 V", 88, 85)
    return s

def sheet_ui():
    s = Sheet("Headlights and buttons", "ui.kicad_sch")
    s.text("Headlights and buttons", 8, 8, 2.5, True)
    s.text("Two 3 mm common-anode RGB LEDs in the bus headlights, hand-wired to J6. Both show the same color:", 8, 10.5)
    s.text("LED_R/G/B low = on, PWM from LEDC. Each LED has its own resistors so neither hogs the current.", 8, 12)
    # J6 pins get net labels; the resistors stand in a row, LED line on top, headlight line below
    s.part("J6", 92, 28)
    for pin, net in sorted(BY_REF["J6"]["pins"].items(), key=lambda kv: int(kv[0])):
        if net == "3V3":
            lf(s, s.P("J6", pin), 10)
        else:
            s.lab(net, lf(s, s.P("J6", pin), 3), "L")
    a1, a5 = s.P("J6", "1"), s.P("J6", "5")
    xa = a1[0] - 10 * G
    s.wire((xa, a5[1]), (xa, a1[1]))
    s.pwr("3V3", up(s, (xa, a1[1]), 2))
    for i, ref in enumerate(("R14", "R15", "R16", "R17", "R18", "R19")):
        x = 16 + i * 8 + (4 if i >= 3 else 0)
        s.part(ref, x, 30)
        led, hl = BY_REF[ref]["pins"]["1"], BY_REF[ref]["pins"]["2"]
        s.gl(led, up(s, s.P(ref, "1"), 3), "U", "input")
        s.lab(hl, dn(s, s.P(ref, "2"), 3), "D")
    s.text("Headlight 1", 16, 41)
    s.text("Headlight 2", 44, 41)
    s.text("J6 pins: A1 R1 G1 B1 (headlight 1), A2 R2 G2 B2 (headlight 2). A = common anode.", 8, 46)
    s.text("Red 470R, green 220R, blue 100R: about 2 to 5 mA each at 3.3 V. Tune brightness in PWM.", 8, 47.5)
    s.text("Buttons", 8, 53, 1.5, True)
    s.part("J7", 40, 58)
    s.gl("CHG_TS", lf(s, s.P("J7", "1"), 10), "L", "passive")
    s.gnd(dn(s, lf(s, s.P("J7", "2"), 2), 1))
    s.text("J7: rear button beside the USB-C, in parallel with SW2 on the charger's TS/MR pin.", 52, 57)
    s.text("The charger times presses (0.3 to 1 s, 2 to 3 s, 10 s) and raises CHG_INT, which wakes the MCU.", 52, 58.5)
    s.part("J8", 40, 72)
    a = lf(s, s.P("J8", "1"), 6)
    s.part("R20", gx(a), gy(a) - 1.5, 0)
    s.wire(a, s.P("R20", "2"))
    s.pwr("3V3", s.P("R20", "1"))
    s.gl("BTN2", lf(s, a, 4), "L", "output")
    s.gnd(dn(s, lf(s, s.P("J8", "2"), 2), 1))
    s.text("J8: spare second button on IO4 (wake-capable). Unpopulated; R20 pulls it up.", 52, 62)
    return s


def sheet_tp():
    s = Sheet("Test points", "testpoints.kicad_sch")
    s.text("Test points and mechanical", 8, 8, 2.5, True)
    s.text("1 mm pads on the top side, labelled on the silk. See docs/08-board-and-fab.md for positions.", 8, 10.5)
    tps = [p for p in D.PARTS if p["ref"].startswith("TP")]
    for i, p in enumerate(tps):
        col, row = i % 6, i // 6
        x, y = 14 + col * 16, 22 + row * 14
        net = p["pins"]["1"]
        if net in RAILS and net != "GND":
            s.part(p["ref"], x, y, 180)                # pad below, connection on top
            s.pwr(net, up(s, s.P(p["ref"], "1"), 2))
        else:
            s.part(p["ref"], x, y)
            e = dn(s, s.P(p["ref"], "1"), 2)
            if net == "GND":
                s.gnd(e)
            else:
                s.gl(net, e, "D", "passive")
    for i, ref in enumerate(["H1", "H2", "H3", "H4", "FID1", "FID2", "FID3"]):
        s.part(ref, 14 + i * 9, 62)
    s.text("H1 to H4: M2 mounting holes. FID1 to FID3: fiducials.", 8, 68)
    return s


SHEET_NOTES = {
    "USB input": ["J1 / J2: wires from the USB-C breakout", "D1 USBLC6-2SC6: ESD on D+, D-, VBUS",
                  "Out: VBUS, USB_DP, USB_DN"],
    "Charger": ["U1 BQ25180: linear charger, power path", "RT1 NTC and the button on TS/MR",
                "VBUS in, VSYS and VBAT out", "I2C 0x6A, CHG_INT to the MCU"],
    "Battery": ["J3: LiPo, JST PH2", "U4 DW01A + Q1 FS8205A: protection",
                "U3 MAX17048: fuel gauge, I2C 0x36", "JP1: battery current shunt"],
    "3V3 buck": ["U2 TPS62840: 60 nA Iq step-down", "VSYS in, 3V3 out (750 mA)", "R4 sets 3.3 V"],
    "MCU": ["U5 ESP32-C6-MINI-1-N4", "Reset, BOOT button (SW1), strapping",
            "I2C and alert pull-ups", "JP2: MCU current shunt"],
    "Sensors": ["U6 LIS2DW12: accelerometer, 0x19", "INT1 wakes the MCU",
                "U7 TMP1075: temperature, 0x48", "JP3: sensor current shunt"],
    "E-paper": ["U8: load switch, 3V3 to 3V3_EPD", "Q2, L2, D2 to D4: gate rail boost",
                "J5: 24-pin FPC to the GDEY029T94"],
    "Headlights and buttons": ["J6: two RGB headlights, R14 to R19", "J7: rear button on TS/MR",
                               "J8: spare button on IO4"],
    "Test points": ["TP1 to TP18: rails and signals", "H1 to H4: M2 mounting holes", "FID1 to FID3: fiducials"],
}

I2C_TABLE = [("Address", "Device", "Ref", "Sheet", "Notes"),
             ("0x19", "LIS2DW12", "U6", "Sensors", "SA0 high"),
             ("0x36", "MAX17048", "U3", "Battery", "Fixed"),
             ("0x48", "TMP1075", "U7", "Sensors", "A0 to A2 low"),
             ("0x6A", "BQ25180", "U1", "Charger", "Fixed")]


def root(sheets):
    o = [f'(kicad_sch (version 20230121) (generator eeschema)', f'  (uuid {ROOT})', '  (paper "A4")',
         f'  (title_block (title "munink main board") (date "{DATE}") (rev "A") (company "munink")'
         ' (comment 1 "Generated from hardware/pcb/design.py by gen_sch.py")'
         ' (comment 2 "Rails use power symbols; signals between sheets use global labels"))',
         "  (lib_symbols)"]

    def text(t, x, y, sz=1.27, bold=False):
        b = " bold" if bold else ""
        o.append(f'  (text {q(t)} (at {f(x)} {f(y)} 0) (effects (font (size {sz} {sz}){b}) (justify left bottom)) (uuid {U()}))')

    def line(x0, y0, x1, y1, w=0.15):
        o.append(f'  (polyline (pts (xy {f(x0)} {f(y0)}) (xy {f(x1)} {f(y1)})) (stroke (width {w}) (type solid)) (uuid {U()}))')

    text("munink main board, rev A", 20, 28, 3, True)
    for k, t in enumerate(["ESP32-C6 e-paper Muni arrival display, LiPo powered.",
                           "One sheet per subsystem; design notes in hardware/pcb/docs/.",
                           "",
                           "Power: VBUS > BQ25180 charger > VSYS > TPS62840 buck > 3V3",
                           "3V3 > JP2 > 3V3_MCU;  JP3 > 3V3_SENS;  U8 > 3V3_EPD",
                           "Headlights: IO14 / IO15 / IO5 (R / G / B, low = on)",
                           "Button: charger TS/MR, reported on CHG_INT (IO1)"]):
        if t:
            text(t, 20, 36 + k * 5, 1.4)

    # I2C address table
    tx, ty = 163, 34
    cols = [0, 20, 44, 58, 78, 106]
    rh = 5.0
    text("I2C addresses", tx, ty - 2, 1.8, True)
    text("I2C_SDA = IO6, I2C_SCL = IO7; 4k7 pull-ups R8, R9 (MCU sheet)", tx, ty + 5 * 5.0 + 5, 1.27)
    top = ty
    for r, row in enumerate(I2C_TABLE):
        y = top + (r + 1) * rh
        for c, cell in enumerate(row):
            text(cell, tx + cols[c] + 1.5, y - 1.4, 1.27, r == 0)
    nrows = len(I2C_TABLE)
    for r in range(nrows + 1):
        line(tx, top + r * rh, tx + cols[-1], top + r * rh, 0.3 if r in (0, 1, nrows) else 0.15)
    for c in cols:
        line(tx + c, top, tx + c, top + nrows * rh, 0.3 if c in (cols[0], cols[-1]) else 0.15)

    # sheet boxes with what is on each sheet
    bw, bh = 60, 25
    for i, sh in enumerate(sheets):
        col, row = i % 4, i // 4
        x, y = 20 + col * 66, 80 + row * 40
        o.append(f'  (sheet (at {x} {y}) (size {bw} {bh}) (fields_autoplaced)\n'
                 f'    (stroke (width 0.2) (type solid)) (fill (color 0 0 0 0.0000)) (uuid {sh.uuid})\n'
                 f'    (property "Sheetname" {q(sh.name)} (at {x} {y - 0.8} 0) (effects (font (size 1.6 1.6) bold) (justify left bottom)))\n'
                 f'    (property "Sheetfile" {q(sh.fname)} (at {x} {y + bh + 0.8} 0) (effects (font (size 1.1 1.1)) (justify left top)))\n'
                 f'    (instances (project "{PROJECT}" (path "/{ROOT}" (page "{i + 2}"))))\n  )')
        for k, t in enumerate(SHEET_NOTES.get(sh.name, [])):
            text(t, x + 2, y + 6 + k * 5, 1.27)
    o.append('  (sheet_instances (path "/" (page "1")))')
    o.append(")")
    return arial("\n".join(o) + "\n")


DATE = "2026-12-14"


def build():
    sheets = [sheet_usb(), sheet_charger(), sheet_battery(), sheet_buck(), sheet_mcu(), sheet_sensors(),
              sheet_epaper(), sheet_ui(), sheet_tp()]
    for sh in sheets:
        open(sh.fname, "w").write(sh.render())
    open("munink.kicad_sch", "w").write(root(sheets))
    for nick in ("munink", "munink_power"):
        syms = [SYMS[k] for k in sorted(SYMS) if k.split(":")[0] == nick]
        body = "\n".join("  " + re.sub(r'^\(symbol "[^"]*:', '(symbol "', sm.lib_text()) for sm in syms)
        open(f"{nick}.kicad_sym", "w").write(arial(f"(kicad_symbol_lib (version 20220914) (generator gen_sch)\n{body}\n)\n"))
    UU["sheet_of"] = {ref: sh.uuid for sh in sheets for ref in sh.placed}
    json.dump(UU, open("sym_uuids.json", "w"), indent=1)
    missing = [p["ref"] for p in D.PARTS if p["ref"] not in UU["sheet_of"]]
    if missing:
        raise SystemExit(f"parts not on any sheet: {missing}")
    print("sheets:", ", ".join(sh.fname for sh in sheets))


def check_sch():
    """Compare the exported netlist with design.py, pin by pin."""
    subprocess.run(["kicad-cli", "sch", "export", "netlist", "-o", "/tmp/munink_sch.net", "munink.kicad_sch"],
                   check=True, stdout=subprocess.DEVNULL)
    s = open("/tmp/munink_sch.net").read()
    got = {}
    for m in re.finditer(r'\(net \(code "?\d+"?\) \(name "([^"]*)"\)(.*?)\)\s*(?=\(net |\)\s*\)\s*$)', s, re.S):
        name = m.group(1).split("/")[-1]
        for r, pn in re.findall(r'\(node \(ref "([^"]+)"\) \(pin "([^"]+)"\)', m.group(2)):
            got[(r, pn)] = name
    bad = []
    for p in D.PARTS:
        for pad, net in p["pins"].items():
            g = got.get((p["ref"], pad))
            if net is None:
                if g and not g.startswith("unconnected"):
                    bad.append((p["ref"], pad, None, g))
            elif g != net:
                bad.append((p["ref"], pad, net, g))
    print(f"netlist check: {len(got)} pins, {len(bad)} mismatches")
    for b in bad[:40]:
        print("  ", b)
    return not bad


if __name__ == "__main__":
    build()
    ok = check_sch()
    raise SystemExit(0 if ok else 1)
