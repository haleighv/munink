"""Read symbols from KiCad's standard libraries and write them in KiCad 7 syntax.

The libraries on B's Mac are KiCad 9 files; KiCad 7 (used here for export)
doesn't accept some newer tokens, so symbols are parsed and re-emitted.
Pin positions are also exposed so the schematic generator can wire to them.
"""
import math
import os
import re

def _libdir():
    for d in (os.environ.get("KICAD_SYMBOL_DIR"), os.path.join(os.path.dirname(os.path.abspath(__file__)), "lib", "symbols"),
              "/Applications/KiCad/KiCad.app/Contents/SharedSupport/symbols", "/usr/share/kicad/symbols"):
        if d and os.path.exists(os.path.join(d, "Device.kicad_sym")):
            return d
    raise SystemExit("KiCad symbol libraries not found: set KICAD_SYMBOL_DIR")


LIBDIR = _libdir()


# ------------------------------------------------------------ s-expressions
def parse(text):
    tokens = re.findall(r'\(|\)|"(?:[^"\\]|\\.)*"|[^\s()]+', text)
    stack = [[]]
    for t in tokens:
        if t == "(":
            stack.append([])
        elif t == ")":
            node = stack.pop()
            stack[-1].append(node)
        else:
            stack[-1].append(t)
    return stack[0]


def q(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def unq(t):
    return t[1:-1].replace('\\"', '"').replace("\\\\", "\\") if t.startswith('"') else t


def emit(node, ind=0):
    if not isinstance(node, list):
        return node
    inner = " ".join(emit(c, ind + 1) for c in node)
    return "(" + inner + ")"


def head(n):
    return n[0] if isinstance(n, list) and n else None


def find(n, h):
    return [c for c in n if head(c) == h]


def first(n, h):
    r = find(n, h)
    return r[0] if r else None


# ------------------------------------------------------------ v9 -> v7
DROP = {"exclude_from_sim", "in_pos_files", "duplicate_pin_numbers_are_jumpers", "embedded_fonts",
        "show_name", "do_not_autoplace", "exclude_from_board", "exclude_from_bom", "body_style",
        "embedded_files"}
FLAGS = {"bold", "italic", "hide"}


def to_v7(n, parent=None):
    """Convert a KiCad 9 node to KiCad 7 syntax."""
    if not isinstance(n, list):
        return n
    h = head(n)
    if h == "power":                     # (power global) -> (power)
        return ["power"]
    out = [h]
    hide = False
    for c in n[1:]:
        if isinstance(c, list):
            ch = head(c)
            if ch in DROP:
                continue
            if ch in FLAGS and len(c) == 2:          # (hide yes) -> hide
                if c[1] == "yes":
                    if ch == "hide" and h == "property":
                        hide = True                   # moves into effects
                    else:
                        out.append(ch)
                continue
            out.append(to_v7(c, h))
        else:
            out.append(c)
    if h == "property" and hide:
        eff = first(out, "effects")
        if eff is None:
            eff = ["effects", ["font", ["size", "1.27", "1.27"]]]
            out.append(eff)
        if "hide" not in eff:
            eff.append("hide")
    return out


# ------------------------------------------------------------ library access
_cache = {}


def lib(name):
    if name not in _cache:
        tree = parse(open(os.path.join(LIBDIR, name + ".kicad_sym")).read())[0]
        _cache[name] = {unq(s[1]): s for s in find(tree, "symbol")}
    return _cache[name]


def resolved(libname, sym):
    """The symbol node with 'extends' resolved (graphics copied from the base)."""
    syms = lib(libname)
    node = syms[sym]
    ext = first(node, "extends")
    if not ext:
        return node
    base = resolved(libname, unq(ext[1]))
    bname = unq(base[1])
    props = {unq(p[1]): p for p in find(node, "property")}
    out = ["symbol", q(sym)]
    for c in base[2:]:
        if head(c) == "property":
            out.append(props.pop(unq(c[1]), c))
        elif head(c) == "symbol":
            sub = list(c)
            sub[1] = q(unq(c[1]).replace(bname, sym, 1))
            out.append(sub)
        else:
            out.append(c)
    out += list(props.values())
    return out


class Sym:
    """A library symbol ready to embed, with pin geometry."""

    def __init__(self, libid, node, power=False):
        self.libid = libid
        self.node = node
        self.power = power
        self.pins = {}          # number -> (x, y, angle, length, name) in symbol coords (y up)
        for sub in find(node, "symbol"):
            for p in find(sub, "pin"):
                at = first(p, "at")
                x, y, a = float(at[1]), float(at[2]), float(at[3]) if len(at) > 3 else 0.0
                ln = float(first(p, "length")[1])
                num = unq(first(p, "number")[1])
                name = unq(first(p, "name")[1])
                self.pins.setdefault(num, (x, y, a, ln, name))

    def lib_text(self):
        n = to_v7(self.node)
        n = pins_as_text(list(n))
        n[1] = q(self.libid)
        return emit(n)


FONT = "Arial"


def _txt(s, x, y, ang, size, just=None):
    eff = ["effects", ["font", ["face", q(FONT)], ["size", f"{size:g}", f"{size:g}"]]]
    if just:
        eff.append(["justify"] + just.split())
    return ["text", q(s), ["at", f"{x:.3f}", f"{y:.3f}", str(ang)], eff]


def pins_as_text(node):
    """Draw visible pin names and numbers as symbol text in FONT, then hide KiCad's own pin text.

    KiCad 7 always draws pin text in its stroke font; symbol text can use a TrueType face.
    Placement follows KiCad: names inside the body (pin_names offset > 0) or above the
    line (offset 0, numbers then go below); numbers centred above the pin line.
    """
    pn = first(node, "pin_names")
    names_hidden = bool(pn) and "hide" in pn
    off = 0.508
    if pn and first(pn, "offset"):
        off = float(first(pn, "offset")[1])
    pnum = first(node, "pin_numbers")
    nums_hidden = bool(pnum) and "hide" in pnum
    if names_hidden and nums_hidden:
        return node
    out = []
    for c in node:
        if head(c) == "symbol":
            c = list(c)
            extra = []
            for p in find(c, "pin"):
                if "hide" in p:
                    continue
                at = first(p, "at")
                x, y, a = float(at[1]), float(at[2]), int(float(at[3])) if len(at) > 3 else 0
                ln = float(first(p, "length")[1])
                name, num = unq(first(p, "name")[1]), unq(first(p, "number")[1])
                # TrueType text in KiCad 7 drops overbars: write active-low as NAME#
                name = re.sub(r"~\{([^}]*)\}", r"\1#", name)
                nsz = float(first(first(first(p, "name"), "effects"), "font")[1][1]) if first(first(p, "name"), "effects") else 1.27
                usz = float(first(first(first(p, "number"), "effects"), "font")[1][1]) if first(first(p, "number"), "effects") else 1.27
                dx, dy = round(math.cos(math.radians(a))), round(math.sin(math.radians(a)))
                rx, ry = x + dx * ln, y + dy * ln            # body end of the pin
                mx, my = x + dx * ln / 2, y + dy * ln / 2
                horiz = dy == 0
                show_name = not names_hidden and name not in ("~", "") and nsz > 0
                show_num = not nums_hidden and num != "" and usz > 0
                above = usz / 2 + 0.35
                if show_name and off > 0:
                    if horiz:
                        extra.append(_txt(name, rx + dx * off, y, 0, nsz, "left" if dx > 0 else "right"))
                    else:
                        extra.append(_txt(name, x, ry + dy * off, 900, nsz, "left" if dy > 0 else "right"))
                elif show_name:
                    if horiz:
                        extra.append(_txt(name, mx, y + nsz / 2 + 0.35, 0, nsz))
                    else:
                        extra.append(_txt(name, x - nsz / 2 - 0.35, my, 900, nsz))
                if show_num:
                    side = -1 if (show_name and off == 0) else 1
                    if horiz:
                        extra.append(_txt(num, mx, y + side * above, 0, usz))
                    else:
                        extra.append(_txt(num, x - side * above, my, 900, usz))
            c += extra
        out.append(c)
    out = [c for c in out if head(c) not in ("pin_names", "pin_numbers")]
    out.insert(2, ["pin_numbers", "hide"])
    out.insert(3, ["pin_names", ["offset", f"{off:g}"], "hide"])
    return out


def from_lib(libname, sym, libid=None):
    return Sym(libid or f"{libname}:{sym}", resolved(libname, sym))


def renamed_power(libname, sym, net, libid):
    """A copy of a power symbol (for example power:VCC) for another rail name."""
    node = [list(c) if isinstance(c, list) else c for c in resolved(libname, sym)]
    node[1] = q(net)
    out = []
    for c in node:
        if head(c) == "property" and unq(c[1]) == "Value":
            c = list(c)
            c[2] = q(net)
        if head(c) == "symbol":
            c = rename_pins(c, net, unq(c[1]).replace(sym, net, 1))
        out.append(c)
    return Sym(libid, out, power=True)


def rename_pins(sub, net, newname):
    out = ["symbol", q(newname)]
    for c in sub[2:]:
        if head(c) == "pin":
            c = [list(x) if head(x) == "name" else x for x in c]
            for x in c:
                if head(x) == "name":
                    x[1] = q(net)
        out.append(c)
    return out


# ------------------------------------------------------------ custom IC boxes
def box(libid, ref, value, sides, width=0, pin_len=2.54, desc=""):
    """Rectangular IC symbol. sides = {"L": [(num, name, type), ...], "R": [...], "T": [...], "B": [...]}.
    None entries leave a one-row gap. Pins sit on a 2.54 mm grid; the width fits the pin names."""
    def nlen(it):
        return len(re.sub(r"~\{([^}]*)\}", r"\1", it[1])) if it else 0
    wl = max([nlen(i) for i in sides.get("L", [])] or [0])
    wr = max([nlen(i) for i in sides.get("R", [])] or [0])
    n_tb = max(len(sides.get("T", [])), len(sides.get("B", [])))
    need = max(width, (wl + wr) * 1.2 + 5.08, (n_tb + 1) * 2.54, 10.16)
    hw = math.ceil(need / 2 / 2.54) * 2.54
    n_lr = max(len(sides.get("L", [])), len(sides.get("R", [])))
    tb_room = 2.54 if (sides.get("T") or sides.get("B")) else 0
    hh = math.ceil(((n_lr + 1) * 2.54 / 2) / 2.54) * 2.54
    # room for the vertical names of top and bottom pins, below/above the side pins
    def vroom(side):
        its = [i for i in sides.get(side, []) if i]
        if not its or not (sides.get("L") or sides.get("R")):
            return 0
        return math.ceil((max(nlen(i) for i in its) * 0.95 + 0.6) / 2.54) * 2.54
    top, bot = hh + vroom("T"), -hh - vroom("B")
    pins = []

    def pin(num, name, typ, x, y, ang):
        pins.append(["pin", typ, "line", ["at", f"{x:.2f}", f"{y:.2f}", str(ang)], ["length", str(pin_len)],
                     ["name", q(name), ["effects", ["font", ["size", "1.27", "1.27"]]]],
                     ["number", q(num), ["effects", ["font", ["size", "1.27", "1.27"]]]]])

    for side, items in sides.items():
        n = len(items)
        for i, it in enumerate(items):
            if it is None:
                continue
            num, name, typ = it
            if side in "LR":
                y = hh - 2.54 - i * 2.54
                x = -hw - pin_len if side == "L" else hw + pin_len
                pin(num, name, typ, x, y, 0 if side == "L" else 180)
            else:
                x = -(n - 1) / 2 * 2.54 + i * 2.54
                x = round(x / 2.54) * 2.54 if n % 2 else round((x - 1.27) / 2.54) * 2.54 + 1.27
                y = top + pin_len if side == "T" else bot - pin_len
                pin(num, name, typ, x, y, 270 if side == "T" else 90)
    name = libid.split(":")[1]

    def prop(k, v, x, y, hide=False, just="left"):
        eff = ["effects", ["font", ["size", "1.27", "1.27"]]]
        if just:
            eff.append(["justify", just])
        if hide:
            eff.append("hide")
        return ["property", q(k), q(v), ["at", f"{x:.2f}", f"{y:.2f}", "0"], eff]

    if sides.get("T"):
        rp, vp = (-hw - 1.27, top + 2.54, "right"), (-hw - 1.27, top + 0.4, "right")
    else:
        rp, vp = (-hw, top + 3.3, "left"), (-hw, top + 1.0, "left")
    node = ["symbol", q(name), ["pin_names", ["offset", "1.016"]], ["in_bom", "yes"], ["on_board", "yes"],
            prop("Reference", ref, rp[0], rp[1], just=rp[2]), prop("Value", value, vp[0], vp[1], just=vp[2]),
            prop("Footprint", "", 0, 0, True, None), prop("Datasheet", "", 0, 0, True, None),
            prop("Description", desc, 0, 0, True, None),
            ["symbol", q(name + "_0_1"),
             ["rectangle", ["start", f"{-hw:.2f}", f"{top:.2f}"], ["end", f"{hw:.2f}", f"{bot:.2f}"],
              ["stroke", ["width", "0.254"], ["type", "default"]], ["fill", ["type", "background"]]]],
            ["symbol", q(name + "_1_1")] + pins]
    return Sym(libid, node)


# ------------------------------------------------------------ geometry
def pin_end(sym, num, at, rot=0, mirror=None):
    """Schematic coordinates (y down) of a pin's connection point."""
    x, y, a, ln, _ = sym.pins[num]
    return transform(x, y, at, rot, mirror)


def transform(x, y, at, rot=0, mirror=None):
    if mirror == "y":
        x = -x
    if mirror == "x":
        y = -y
    yy = -y
    t = math.radians(rot)
    c, s = round(math.cos(t)), round(math.sin(t))
    xr = x * c + yy * s
    yr = -x * s + yy * c
    return (round(at[0] + xr, 2), round(at[1] + yr, 2))


def pin_dir(sym, num, rot=0, mirror=None):
    """Unit vector (schematic coords) pointing from the pin's connection point away from the body."""
    x, y, a, ln, _ = sym.pins[num]
    # Pin angle a: direction from the connection point toward the body.
    dx, dy = round(math.cos(math.radians(a))), round(math.sin(math.radians(a)))
    # away from body = -(dx, dy), in symbol coords (y up)
    ox, oy = transform(-dx, -dy, (0, 0), rot, mirror)
    return (ox, oy)
