"""Write munink.kicad_sch (and munink.kicad_sym) from design.py.

Every pin gets a short wire and a net label, so the sheet reads like a netlist:
pins with the same label are connected.
"""
import re
import uuid

from design import PARTS

U = lambda: str(uuid.uuid4())
G = 2.54
import json as _json, os as _os
# Keep symbol UUIDs stable across runs so the board's footprint links stay valid.
_OLD = _json.load(open("sym_uuids.json")) if _os.path.exists("sym_uuids.json") else {"root": None, "syms": {}}
ROOT = _OLD["root"] or U()


def q(s):
    return '"' + str(s).replace('\\', '\\\\').replace('"', '\\"') + '"'


def sym_key(p):
    r = re.match(r"[A-Z]+", p["ref"]).group(0)
    if len(p["pins"]) == 2 and r in ("R", "C", "L", "JP", "RT"):
        return {"R": "R", "C": "C", "L": "L", "JP": "Jumper_0R", "RT": "Thermistor_NTC"}[r]
    if r == "D" and p["names"].get("1") == "K":
        return "D_Schottky"
    if r == "TP":
        return "TestPoint"
    if r == "SW":
        return "SW_Push"
    if r == "H":
        return "MountingHole"
    if r == "FID":
        return "Fiducial"
    return re.sub(r"[^A-Za-z0-9_]", "_", p["value"])


def pin_list(p):
    """Unique pins in pad order, with names."""
    seen, out = set(), []
    for pad in p["pins"]:
        if pad in seen or pad == "":
            continue
        seen.add(pad)
        out.append((pad, p["names"].get(pad, pad)))
    return out


def symbol_geom(p):
    pins = pin_list(p)
    if not pins:
        return dict(pins=[], w=5 * G / 2, h=G, place={})
    two_pin = len(pins) == 2 and sym_key(p) in ("R", "C", "L", "Jumper_0R", "Thermistor_NTC",
                                                  "D_Schottky", "SW_Push")
    if two_pin or len(pins) == 1:
        left, right = pins[:1], pins[1:]
    else:
        n = (len(pins) + 1) // 2
        left, right = pins[:n], pins[n:]
    rows = max(len(left), len(right))
    maxl = max([len(nm) for _, nm in left] + [0])
    maxr = max([len(nm) for _, nm in right] + [0])
    if two_pin or len(pins) == 1:
        w = 2 * G
    else:
        w = max(4 * G, round((maxl + maxr) * 1.0 / G + 2) * G)
    h = rows * G
    place = {}
    top = (rows - 1) * G / 2
    for i, (pad, nm) in enumerate(left):
        place[pad] = (-w / 2 - G, round(top - i * G, 2), 0)
    for i, (pad, nm) in enumerate(right):
        place[pad] = (w / 2 + G, round(top - i * G, 2), 180)
    return dict(pins=pins, w=w, h=h, place=place, hide_names=two_pin or len(pins) == 1)


def lib_symbol(name, p, geom, prefix="munink:"):
    w, h = geom["w"], geom["h"]
    out = [f'(symbol {q(prefix + name)}' + (' (pin_names (offset 1.016) hide)' if geom.get("hide_names") else ' (pin_names (offset 1.016))')
           + ' (in_bom yes) (on_board yes)']
    ref = re.match(r"[A-Z]+", p["ref"]).group(0)
    out.append(f'  (property "Reference" {q(ref)} (at 0 {h / 2 + 2.0:.2f} 0) (effects (font (size 1.27 1.27))))')
    out.append(f'  (property "Value" {q(name)} (at 0 {-h / 2 - 2.0:.2f} 0) (effects (font (size 1.27 1.27))))')
    out.append('  (property "Footprint" "" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))')
    out.append('  (property "Datasheet" "" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))')
    out.append(f'  (symbol {q(name + "_0_1")} (rectangle (start {-w / 2:.2f} {h / 2 + G / 2:.2f}) (end {w / 2:.2f} {-h / 2 - G / 2:.2f})'
               ' (stroke (width 0.254) (type default)) (fill (type background))))')
    pins = []
    for pad, nm in geom["pins"]:
        x, y, a = geom["place"][pad]
        pins.append(f'    (pin passive line (at {x:.2f} {y:.2f} {a}) (length {G}) '
                    f'(name {q(nm)} (effects (font (size 1.27 1.27)))) '
                    f'(number {q(pad)} (effects (font (size 1.27 1.27)))))')
    out.append(f'  (symbol {q(name + "_1_1")}\n' + "\n".join(pins) + ')')
    out.append(')')
    return "\n".join(out)


def build():
    libs, geoms = {}, {}
    for p in PARTS:
        key = sym_key(p)
        g = symbol_geom(p)
        # Two parts may share a key only if their pins match; otherwise make the key unique
        if key in libs and [x for x, _ in libs[key][1]["pins"]] != [x for x, _ in g["pins"]]:
            key = key + "_" + p["ref"]
        if key not in libs:
            libs[key] = (p, g)
        geoms[p["ref"]] = (key, libs[key][1])

    items = []
    # Flow layout by group, in columns
    x0, y0, colw, ymax = 30.0, 40.0, 95.0, 400.0
    x, y = x0, y0
    group = None
    for p in PARTS:
        key, g = geoms[p["ref"]]
        blk = g["h"] + 12.7
        if p["group"] != group:
            group = p["group"]
            if y + 30 > ymax:
                x, y = x + colw, y0
            y += 7.62
            items.append(f'(text {q(group)} (at {x - 20:.2f} {y:.2f} 0) (effects (font (size 2.54 2.54) bold) (justify left bottom)) (uuid {U()}))')
            y += 7.62
        if y + blk > ymax:
            x, y = x + colw, y0 + 7.62
        sx = round((x + 20) / G) * G
        sy = round((y + g["h"] / 2 + 2.54) / G) * G
        sid = _OLD["syms"].get(p["ref"]) or U()
        props = [
            f'(property "Reference" {q(p["ref"])} (at {sx:.2f} {sy - g["h"] / 2 - 3.2:.2f} 0) (effects (font (size 1.27 1.27))))',
            f'(property "Value" {q(p["value"])} (at {sx:.2f} {sy + g["h"] / 2 + 3.2:.2f} 0) (effects (font (size 1.27 1.27))))',
            f'(property "Footprint" {q(p["fp"])} (at {sx:.2f} {sy:.2f} 0) (effects (font (size 1.27 1.27)) hide))',
            f'(property "Datasheet" "" (at {sx:.2f} {sy:.2f} 0) (effects (font (size 1.27 1.27)) hide))',
            f'(property "MPN" {q(p["mpn"])} (at {sx:.2f} {sy:.2f} 0) (effects (font (size 1.27 1.27)) hide))',
        ]
        if p["label"]:
            props.append(f'(property "Function" {q(p["label"])} (at {sx:.2f} {sy + g["h"] / 2 + 5.7:.2f} 0) (effects (font (size 1.27 1.27))))')
        pins = " ".join(f'(pin {q(pad)} (uuid {U()}))' for pad, _ in g["pins"])
        bom = "no" if p["ref"].startswith(("TP", "H", "FID")) else "yes"
        items.append(f'(symbol (lib_id {q("munink:" + key)}) (at {sx:.2f} {sy:.2f} 0) (unit 1) (in_bom {bom}) (on_board yes) (dnp no) (uuid {sid})\n  '
                     + "\n  ".join(props) + f"\n  {pins}\n"
                     f'  (instances (project "munink" (path {q("/" + ROOT)} (reference {q(p["ref"])}) (unit 1)))))')
        p["sym_uuid"] = sid
        # wires + labels
        for pad, _ in g["pins"]:
            px, py, a = g["place"][pad]
            ax, ay = sx + px, sy - py
            net = p["pins"].get(pad)
            if not net:
                items.append(f'(no_connect (at {ax:.2f} {ay:.2f}) (uuid {U()}))')
                continue
            dx = -G if a == 0 else G
            bx = ax + dx
            items.append(f'(wire (pts (xy {ax:.2f} {ay:.2f}) (xy {bx:.2f} {ay:.2f})) (stroke (width 0) (type default)) (uuid {U()}))')
            if a == 0:
                items.append(f'(label {q(net)} (at {bx:.2f} {ay:.2f} 180) (fields_autoplaced) (effects (font (size 1.27 1.27)) (justify right bottom)) (uuid {U()}))')
            else:
                items.append(f'(label {q(net)} (at {bx:.2f} {ay:.2f} 0) (fields_autoplaced) (effects (font (size 1.27 1.27)) (justify left bottom)) (uuid {U()}))')
        y += blk

    lib_syms = [lib_symbol(k, p, g) for k, (p, g) in libs.items()]
    sch = (f'(kicad_sch (version 20230121) (generator eeschema)\n(uuid {ROOT})\n(paper "A2")\n'
           '(title_block (title "munink main board") (date "2026-12-04") (rev "A") (company "munink")\n'
           '  (comment 1 "Netlist-style sheet: pins with the same label are connected.")\n'
           '  (comment 2 "Generated from hardware/pcb/design.py; edit there and regenerate."))\n'
           '(lib_symbols\n' + "\n".join(lib_syms) + "\n)\n" + "\n".join(items) +
           '\n(sheet_instances (path "/" (page "1")))\n)\n')
    open("munink.kicad_sch", "w").write(sch)

    # Stand-alone symbol library with the same symbols
    lib = ['(kicad_symbol_lib (version 20220914) (generator kicad_symbol_editor)']
    for k, (p, g) in libs.items():
        lib.append(lib_symbol(k, p, g, prefix=""))
    lib.append(")")
    open("munink.kicad_sym", "w").write("\n".join(lib) + "\n")
    return {p["ref"]: p["sym_uuid"] for p in PARTS}, ROOT


if __name__ == "__main__":
    m, root = build()
    import json
    json.dump({"root": root, "syms": m}, open("sym_uuids.json", "w"), indent=1)
    print("symbols:", len(m))
