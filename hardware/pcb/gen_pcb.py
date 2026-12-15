"""Build munink.kicad_pcb from design.py: outline, parts, nets, silk, zones.

Routing is done afterwards by route.py (Freerouting), then zones are refilled.
"""
import json
import os
import re

import pcbnew

import design as D

MM = pcbnew.FromMM
SYS = os.environ.get("KICAD_FOOTPRINTS", "/usr/share/kicad/footprints") + "/"
LIBS = {"munink": os.path.abspath("munink.pretty"), "Espressif": os.path.abspath("lib/Espressif.pretty")}
SILK_H, SILK_T = 0.8, 0.15


def V(x, y):
    return pcbnew.VECTOR2I(MM(x), MM(y))


def kpos(x, z):
    kx, ky = D.k(x, z)
    return V(kx, ky)


def load_fp(libfp):
    lib, name = libfp.split(":")
    path = LIBS.get(lib, SYS + lib + ".pretty")
    fp = pcbnew.FootprintLoad(path, name)
    if fp is None:
        raise SystemExit("missing footprint " + libfp)
    fp.SetFPID(pcbnew.LIB_ID(lib, name))
    return fp


def text(board, s, x, z, layer=pcbnew.F_SilkS, h=SILK_H, t=SILK_T, angle=0, mirror=False, just=None):
    tx = pcbnew.PCB_TEXT(board)
    tx.SetText(s)
    tx.SetPosition(kpos(x, z))
    tx.SetLayer(layer)
    tx.SetTextSize(V(h, h))
    tx.SetTextThickness(MM(t))
    tx.SetTextAngleDegrees(angle)
    if mirror:
        tx.SetMirrored(True)
    if just == "left":
        tx.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_LEFT)
    board.Add(tx)
    return tx


def seg(board, a, b, layer=pcbnew.Edge_Cuts, w=0.1):
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(pcbnew.SHAPE_T_SEGMENT)
    s.SetStart(kpos(*a))
    s.SetEnd(kpos(*b))
    s.SetLayer(layer)
    s.SetWidth(MM(w))
    board.Add(s)


def arc(board, c, start, mid, end, layer=pcbnew.Edge_Cuts, w=0.1):
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(pcbnew.SHAPE_T_ARC)
    s.SetArcGeometry(kpos(*start), kpos(*mid), kpos(*end))
    s.SetLayer(layer)
    s.SetWidth(MM(w))
    board.Add(s)


def rounded_rect(board, x0, z0, x1, z1, r, layer=pcbnew.Edge_Cuts, w=0.1):
    import math
    seg(board, (x0 + r, z0), (x1 - r, z0), layer, w)
    seg(board, (x1, z0 + r), (x1, z1 - r), layer, w)
    seg(board, (x1 - r, z1), (x0 + r, z1), layer, w)
    seg(board, (x0, z1 - r), (x0, z0 + r), layer, w)
    c = r * (1 - math.sqrt(0.5))
    arc(board, None, (x1 - r, z0), (x1 - c, z0 + c), (x1, z0 + r), layer, w)
    arc(board, None, (x1, z1 - r), (x1 - c, z1 - c), (x1 - r, z1), layer, w)
    arc(board, None, (x0 + r, z1), (x0 + c, z1 - c), (x0, z1 - r), layer, w)
    arc(board, None, (x0, z0 + r), (x0 + c, z0 + c), (x0 + r, z0), layer, w)


def zone(board, net, layer, pts, prio=0, name=None):
    z = pcbnew.ZONE(board)
    z.SetLayer(layer)
    z.SetNet(net)
    z.SetAssignedPriority(prio)
    z.SetLocalClearance(MM(0.25))
    z.SetMinThickness(MM(0.2))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
    z.SetThermalReliefGap(MM(0.25))
    z.SetThermalReliefSpokeWidth(MM(0.3))
    ol = z.Outline()
    ol.NewOutline()
    for x, zz in pts:
        p = kpos(x, zz)
        ol.Append(p.x, p.y)
    if name:
        z.SetZoneName(name)
    board.Add(z)
    return z


def build(out="munink.kicad_pcb"):
    uu = json.load(open("sym_uuids.json"))
    board = pcbnew.NewBoard(out) if hasattr(pcbnew, "NewBoard") else pcbnew.BOARD()
    board.SetCopperLayerCount(4)
    board.SetLayerName(pcbnew.In1_Cu, "In1.Cu")
    board.SetLayerName(pcbnew.In2_Cu, "In2.Cu")
    board.SetLayerType(pcbnew.In1_Cu, pcbnew.LT_POWER)
    board.SetLayerType(pcbnew.In2_Cu, pcbnew.LT_POWER)
    ds = board.GetDesignSettings()
    ds.SetCopperLayerCount(4)
    ds.m_TrackMinWidth = MM(0.15)
    ds.m_MinClearance = MM(0.15)
    ds.m_ViasMinSize = MM(0.45)
    ds.m_MinThroughDrill = MM(0.2)
    ds.m_CopperEdgeClearance = MM(0.3)
    ds.m_SilkClearance = MM(0.0)

    nets = {}

    def net(name):
        if name not in nets:
            ni = pcbnew.NETINFO_ITEM(board, name)
            board.Add(ni)
            nets[name] = ni
        return nets[name]

    for n in sorted(D.nets()):
        net(n)

    # ---- parts
    for p in D.PARTS:
        fp = load_fp(p["fp"])
        fp.SetReference(p["ref"])
        fp.SetValue(p["value"])
        x, z, rot = p["at"]
        fp.SetPosition(kpos(x, z))
        fp.SetOrientationDegrees(rot)
        path = pcbnew.KIID_PATH("/" + uu["sheet_of"][p["ref"]] + "/" + uu["syms"][p["ref"]])
        fp.SetPath(path)
        if p["mpn"]:
            fp.SetField("MPN", p["mpn"]) if hasattr(fp, "SetField") else None
        for pad in fp.Pads():
            n = p["pins"].get(pad.GetNumber())
            if n:
                pad.SetNet(net(n))
        r = fp.Reference()
        r.SetTextSize(V(SILK_H, SILK_H))
        r.SetTextThickness(MM(SILK_T))
        r.SetKeepUpright(True)
        fp.Value().SetVisible(False)
        if p["ref"] == "U6":
            for pad in fp.Pads():
                pad.SetLocalClearance(MM(0.1))
        if p["ref"] in ("U6", "U2", "U5", "J1"):
            for pad in fp.Pads():
                if p["pins"].get(pad.GetNumber()) == "GND":
                    pad.SetZoneConnection(pcbnew.ZONE_CONNECTION_FULL)
        if p["ref"].startswith(("TP", "FID", "H")):
            r.SetVisible(False)
        board.Add(fp)
        p["_fp"] = fp

    # ---- outline with the ribbon slot
    rounded_rect(board, D.BOARD_X0, D.BOARD_Z0, D.BOARD_X1, D.BOARD_Z1, 1.5)
    rounded_rect(board, D.SLOT_X0, D.SLOT_Z0, D.SLOT_X1, D.SLOT_Z1, 0.69)

    # ---- planes: In1 GND, In2 3V3 (GND where 3V3 isn't needed), pours on F/B
    full = [(D.BOARD_X0, D.BOARD_Z0), (D.BOARD_X1, D.BOARD_Z0), (D.BOARD_X1, D.BOARD_Z1),
            (D.BOARD_X0, D.BOARD_Z1)]
    zone(board, net("GND"), pcbnew.In1_Cu, full, name="GND_plane")
    zone(board, net("3V3"), pcbnew.In2_Cu, full, name="3V3_plane")
    for z in board.Zones():
        z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    # keep copper 0.4 mm clear of the ribbon slot on every layer
    ka = pcbnew.ZONE(board)
    ka.SetIsRuleArea(True)
    ka.SetDoNotAllowTracks(True); ka.SetDoNotAllowVias(True); ka.SetDoNotAllowCopperPour(True)
    ka.SetDoNotAllowPads(False); ka.SetDoNotAllowFootprints(False)
    ls = pcbnew.LSET(); [ls.AddLayer(l) for l in (pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu)]
    ka.SetLayerSet(ls)
    o = ka.Outline(); o.NewOutline()
    for x, zz in [(D.SLOT_X0 - .45, D.SLOT_Z0 - .45), (D.SLOT_X1 + .45, D.SLOT_Z0 - .45),
                  (D.SLOT_X1 + .45, D.SLOT_Z1 + .45), (D.SLOT_X0 - .45, D.SLOT_Z1 + .45)]:
        p = kpos(x, zz); o.Append(p.x, p.y)
    ka.SetZoneName("slot_keepout")
    board.Add(ka)

    def keepout(name, x0, z0, x1, z1, vias=True, layers=None):
        k = pcbnew.ZONE(board)
        k.SetIsRuleArea(True)
        k.SetDoNotAllowTracks(True); k.SetDoNotAllowVias(vias); k.SetDoNotAllowCopperPour(False)
        k.SetDoNotAllowPads(False); k.SetDoNotAllowFootprints(False)
        k.SetLayerSet(layers or ls)
        o = k.Outline(); o.NewOutline()
        for x, zz in [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]:
            p = kpos(x, zz); o.Append(p.x, p.y)
        k.SetZoneName(name)
        board.Add(k)

    # 0.35 mm copper-free band inside the outline (tracks and vias only)
    e = 0.4
    keepout("edge_b", D.BOARD_X0, D.BOARD_Z0, D.BOARD_X1, D.BOARD_Z0 + e)
    keepout("edge_t", D.BOARD_X0, D.BOARD_Z1 - e, D.BOARD_X1, D.BOARD_Z1)
    keepout("edge_l", D.BOARD_X0, D.BOARD_Z0, D.BOARD_X0 + e, D.BOARD_Z1)
    keepout("edge_r", D.BOARD_X1 - e, D.BOARD_Z0, D.BOARD_X1, D.BOARD_Z1)
    # no top-layer tracks under the ESP32 module (inside its pad ring); vias for its GND pads are fine
    fcu = pcbnew.LSET(); fcu.AddLayer(pcbnew.F_Cu)
    mx, mz, _ = [p["at"] for p in D.PARTS if p["ref"] == "U5"][0]
    keepout("under_module", mx - 6.0, mz - 4.2, mx + 3.7, mz + 4.2, vias=False, layers=fcu)
    for p in D.PARTS:
        x, z, _ = p["at"]
        if p["ref"].startswith("FID"):
            keepout("fid_" + p["ref"], x - 1.3, z - 1.3, x + 1.3, z + 1.3)
        if p["ref"].startswith("H"):
            keepout("hole_" + p["ref"], x - 2.3, z - 2.3, x + 2.3, z + 2.3)

    # ---- silk: labels, board title, orientation
    fps = {p["ref"]: p["_fp"] for p in D.PARTS}
    for p in D.PARTS:
        x, z, rot = p["at"]
        if p["ref"].startswith("TP"):
            text(board, p["label"], x, z - 1.6, h=0.7, t=0.12)
        elif p["ref"].startswith("JP"):
            text(board, p["label"], x + 2.2, z, h=0.7, t=0.12, angle=90)
    small = dict(h=0.7, t=0.12)
    # Connectors and buttons: ref plus function, placed by hand
    for ref in ("J1", "J2", "J3", "J5", "J6", "J7", "J8", "SW1", "SW2"):
        fps[ref].Reference().SetVisible(False)
    text(board, "J1 USB (wires)", 75.2, 16.3, **small)
    for lab, px in zip(("V", "D-", "D+", "G"), (79.0, 76.46, 73.92, 71.38)):
        text(board, lab, px, 14.6, **small)
    text(board, "J2 USB (JST)", 81.6, 14.6, angle=90, **small)
    for lab, px in zip(("V", "D-", "D+", "G"), (94.0, 92.0, 90.0, 88.0)):
        text(board, lab, px, 19.6, **small)
    text(board, "J3 BATT", 49.9, 14.6, angle=90, **small)
    text(board, "+", 57.0, 19.6, h=1.0, t=0.15)
    text(board, "-", 55.0, 19.6, h=1.0, t=0.15)
    text(board, "J5 PANEL FPC", 118.6, 35.9, angle=90, **small)
    text(board, "1", 122.05, 30.15, **small)
    text(board, "SW1 BOOT", 47.5, 41.2)
    text(board, "SW2 BTN", 47.5, 32.7)
    # J6 headlights: pin names beside the pads, title below
    # front: one letter per pin (TP labels leave no room for more); back: full names
    for i, lab in enumerate(("A1", "R1", "G1", "B1", "A2", "R2", "G2", "B2")):
        text(board, lab[0], 28.85, 35.0 - 2.54 * i, **small)
        text(board, lab, 29.2, 35.0 - 2.54 * i, layer=pcbnew.B_SilkS, mirror=True, **small)
    text(board, "J6", 27.0, 36.9, **small)
    text(board, "J6 HEADLIGHTS", 31.0, 37.5, layer=pcbnew.B_SilkS, mirror=True, **small)
    # J7 rear button, J8 spare button
    text(board, "J7 BTN", 105.87, 53.45, **small)
    text(board, "J8 BTN2", 99.27, 53.45, **small)
    for lab, px in (("B", 104.6), ("G", 107.14), ("B2", 98.0), ("G", 100.54)):
        text(board, lab, px, 49.75, **small)
    text(board, "TEST POINTS", 36.5, 53.2)
    text(board, "munink  rev A  2026-12", 60, 52.2, h=1.2, t=0.2)
    text(board, "PARTS SIDE FACES COVER", 60, 50.0)
    text(board, "munink rev A", 60, 30, layer=pcbnew.B_SilkS, h=1.5, t=0.2, mirror=True)
    text(board, "PANEL SIDE: foam only, no parts", 60, 27, layer=pcbnew.B_SilkS, h=1.0, t=0.15, mirror=True)

    board.Save(out)
    return board


def write_project():
    pro = {
        "board": {
            "design_settings": {
                "defaults": {"board_outline_line_width": 0.1, "copper_line_width": 0.2, "copper_text_size_h": 1.0,
                             "copper_text_size_v": 1.0, "copper_text_thickness": 0.15, "silk_line_width": 0.15,
                             "silk_text_size_h": 0.8, "silk_text_size_v": 0.8, "silk_text_thickness": 0.15},
                "rules": {"min_clearance": 0.15, "min_copper_edge_clearance": 0.3, "min_hole_clearance": 0.25,
                          "min_hole_to_hole": 0.25, "min_through_hole_diameter": 0.2, "min_track_width": 0.15,
                          "min_via_annular_width": 0.1, "min_via_diameter": 0.45, "min_silk_clearance": 0.0,
                          "min_text_height": 0.7, "min_text_thickness": 0.12, "solder_mask_to_copper_clearance": 0.0},
                "track_widths": [0.0, 0.2, 0.3, 0.4, 0.6],
                "via_dimensions": [{"diameter": 0.0, "drill": 0.0}, {"diameter": 0.5, "drill": 0.3}, {"diameter": 0.6, "drill": 0.3}],
            }
        },
        "meta": {"filename": "munink.kicad_pro", "version": 1},
        "net_settings": {
            "classes": [
                {"name": "Default", "clearance": 0.15, "track_width": 0.2, "via_diameter": 0.5, "via_drill": 0.3,
                 "microvia_diameter": 0.3, "microvia_drill": 0.1, "diff_pair_width": 0.2, "diff_pair_gap": 0.25,
                 "diff_pair_via_gap": 0.25, "wire_width": 6, "bus_width": 12, "line_style": 0,
                 "pcb_color": "rgba(0, 0, 0, 0.000)", "schematic_color": "rgba(0, 0, 0, 0.000)"},
                {"name": "Power", "clearance": 0.15, "track_width": 0.25, "via_diameter": 0.6, "via_drill": 0.3,
                 "microvia_diameter": 0.3, "microvia_drill": 0.1, "diff_pair_width": 0.2, "diff_pair_gap": 0.25,
                 "diff_pair_via_gap": 0.25, "wire_width": 6, "bus_width": 12, "line_style": 0,
                 "pcb_color": "rgba(0, 0, 0, 0.000)", "schematic_color": "rgba(0, 0, 0, 0.000)"},
                {"name": "USB", "clearance": 0.15, "track_width": 0.25, "via_diameter": 0.5, "via_drill": 0.3,
                 "microvia_diameter": 0.3, "microvia_drill": 0.1, "diff_pair_width": 0.3, "diff_pair_gap": 0.15,
                 "diff_pair_via_gap": 0.25, "wire_width": 6, "bus_width": 12, "line_style": 0,
                 "pcb_color": "rgba(0, 0, 0, 0.000)", "schematic_color": "rgba(0, 0, 0, 0.000)"},
            ],
            "meta": {"version": 3},
            "netclass_patterns": [{"netclass": "Power", "pattern": n} for n in sorted(D.POWER_NETS)]
                                 + [{"netclass": "USB", "pattern": "USB_D*"}],
        },
        "pcbnew": {"page_layout_descr_file": ""},
        "schematic": {"legacy_lib_dir": "", "legacy_lib_list": []},
        "sheets": [],
        "text_variables": {},
    }
    json.dump(pro, open("munink.kicad_pro", "w"), indent=2)


if __name__ == "__main__":
    write_project()
    build()
    b = pcbnew.LoadBoard("munink.kicad_pcb")
    print("footprints", len(b.GetFootprints()), "nets", b.GetNetCount())
