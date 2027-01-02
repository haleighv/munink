"""
munink component spec: every measurement an enclosure has to respect.

One source of truth. COMPONENTS.md is generated from this file
(python3 components.py > COMPONENTS.md) and qa_check.py reads it, so the
document and the checks can't drift apart.

Each entry: value, unit, status, source, note.
  status  verified  - from a datasheet drawing, the PCB design, or measured
          assumed   - a typical value, used until someone measures the part
          unknown   - no value yet; the QA check uses the stated fallback
Coordinates are in the bus frame of hardware/cad/munink_bus.py:
  X along the bus, 0 at the front bumper face; Y depth, 0 at the display
  face; Z height, 0 at the bottom of the wheels.
"""

V, A, U = "verified", "assumed", "unknown"


def e(value, unit, status, source, note=""):
    return dict(value=value, unit=unit, status=status, source=source, note=note)


AMBIGUITIES = [
    ("Rear button: drawing labels",
     "The listing drawing for the 12 mm button gives 22.01, 16.84, 7.99, 0.5, "
     "Ø10.29, Ø13.8, Ø9.1 and 15.93 without saying which is which. Read here as: "
     "13.8 bezel and nut across flats, 15.93 nut across corners, about 22 mm behind "
     "the panel. Measure: bezel diameter and thickness, nut thickness, depth behind "
     "the panel to where the wires leave, and the thickest panel the thread allows."),
    ("Rear button: gasket",
     "It's sold as IP65, which usually means an O-ring under the bezel. If it has "
     "one, the bezel stands proud by the O-ring and the usable thread shrinks."),
    ("Headlight holders: grip and length",
     "Lumex SSH-LX5091 snap-in holders for the 5 mm LEDs. Known: 6.35 mm panel hole, "
     "7.8 mm outside diameter. Not found in any reachable datasheet: the wall "
     "thickness the fingers grip, and the length behind the panel. Measure one: flange "
     "thickness, gap from the flange's underside to the finger tips, overall length."),
    ("USB-C breakout: listing vs. measured plate",
     "The listing says 20 x 6.6 mm; the plate measured 20.12 x 6.8 x 1.58. The "
     "measured values are used. The board behind it is 'bottom-justified': taken to "
     "mean its bottom edge is flush with the plate's bottom edge."),
    ("Main board: tallest part",
     "The vertical JST PH connectors (J2, J3) set the parts height. Taken as 6.5 mm "
     "above the board without checking the JST drawing."),
    ("Panel ribbon vs. board slot (board, not enclosure)",
     "From the GDEY029T94 drawing the ribbon's neck is 15.31 mm wide, offset 0.27 mm "
     "toward pin 24. The board slot is 16.0 mm, which leaves about 0.07 mm on one "
     "side at nominal. Board 1 assembled and worked, so it fits in practice."),
    ("Wiring: connector height and bundle size",
     "The battery (J3) and USB (J2) plugs go into vertical JST PH headers. The height "
     "of a mated plug plus the bend of its wires is taken as 13 mm above the board; "
     "the JST drawing wasn't checked. Wire bundles are taken as 3 mm across (the "
     "4-wire RGB lead is the fattest). The battery lead length isn't on the Adafruit "
     "2011 page; the same PKCell battery is sold elsewhere with about 100 mm, and the "
     "check uses 80 mm. Measure one, tip of the plug to the battery's edge."),
    ("Panel tape and foam",
     "Double-sided tape under the panel border and 0.8 mm foam behind it: tape "
     "thickness and foam compression aren't measured. The board position assumes "
     "the foam at full 0.8 mm."),
]

PANEL = {  # Good Display GDEY029T94, datasheet section 4 (2021-03-15)
    "outline_length": e(79.0, "mm", V, "GDEY029T94 drawing", "±0.2"),
    "outline_height": e(36.7, "mm", V, "GDEY029T94 drawing", "±0.2"),
    "thickness": e(1.2, "mm", V, "GDEY029T94 drawing", "±0.1"),
    "active_length": e(66.896, "mm", V, "GDEY029T94 drawing"),
    "active_height": e(29.056, "mm", V, "GDEY029T94 drawing"),
    "active_from_non_ribbon_edge": e(3.00, "mm", V, "GDEY029T94 drawing"),
    "active_from_long_edges": e(3.82, "mm", V, "GDEY029T94 drawing", "centered top to bottom"),
    "visible_area_length": e(67.696, "mm", V, "GDEY029T94 drawing", "V.A, 2.60 from the non-ribbon edge"),
    "position_x0": e(30.0, "mm", V, "munink_bus.py PANEL_X0", "non-ribbon edge toward the front; ribbon at the rear"),
    "position_z0": e(17.0, "mm", V, "munink_bus.py PANEL_Z0", "bottom edge"),
    "back_face_y": e(3.2, "mm", V, "2.0 wall + 1.2 panel"),
}

RIBBON = {  # GDEY029T94 FPC, drawing; bus-frame Z after the 180° rotation (pin 1 at the bottom)
    "pins": e(24, "", V, "GDEY029T94 drawing", "0.5 mm pitch, 11.50 pin span"),
    "tail_beyond_panel": e(14.40, "mm", V, "GDEY029T94 drawing"),
    "neck_width": e(15.31, "mm", V, "GDEY029T94 drawing", "36.7 - 10.42 - 10.97"),
    "neck_z": e((27.42, 42.73), "mm", V, "drawing, rotated into the bus"),
    "tab_width": e(12.50, "mm", V, "GDEY029T94 drawing", "±0.1"),
    "tab_z": e((29.7, 42.2), "mm", V, "drawing, rotated into the bus", "11.50 from the drawing's bottom edge"),
    "stiffener_length": e(6.2, "mm", V, "GDEY029T94 drawing", "±0.3"),
    "thickness_at_contacts": e(0.3, "mm", V, "GDEY029T94 drawing", "±0.03"),
    "contact_side": e("display side", "", V, "GDEY029T94 drawing; design.py J5 note", "needs a bottom-contact connector after the S-bend"),
}

BOARD = {  # hardware/pcb/design.py and docs/08-board-and-fab.md
    "x": e((25.0, 122.6), "mm", V, "design.py BOARD_X0/X1", "97.6 long"),
    "z": e((9.0, 54.5), "mm", V, "design.py BOARD_Z0/Z1", "45.5 tall"),
    "thickness": e(1.6, "mm", V, "docs/08-board-and-fab.md"),
    "front_face_y": e(4.0, "mm", V, "munink_bus.py PCB_Y", "panel back 3.2 + 0.8 foam"),
    "parts_side": e("toward the cover", "", V, "hardware/cad/README.md"),
    "parts_height": e(6.5, "mm", A, "munink_bus.py PCB_PARTS_H", "vertical JST PH (J2, J3); see ambiguities"),
    "mount_holes": e([(27.4, 12.3), (66.0, 12.3), (102.0, 12.3), (117.0, 51.0)], "mm", V, "design.py MOUNT_HOLES", "M2, 2.2 mm holes"),
    "slot": e((109.5, 110.9, 27.35, 43.35), "mm", V, "design.py SLOT_*", "X0 X1 Z0 Z1, 1.4 x 16.0, panel ribbon"),
    "wire_pads": e({"J1 USB": (79.0, 12.3), "J2 USB JST": (91.0, 14.6), "J3 battery JST": (31.0, 5.6 + 9.0),
                    "J6 headlights": (27.0, 35.0), "J7 button": (104.6, 51.5), "J8 spare button": (98.0, 51.5)},
                   "mm", V, "design.py part positions", "board-relative J3 (31, 5.6) converted"),
}

USB = {  # Amabro USB-C panel-mount breakout, measured by B (CAN enclosure, Nov 2026)
    "plate": e((20.12, 6.8, 1.58), "mm", V, "measured", "length, height, thickness"),
    "hole_diameter": e(2.36, "mm", V, "measured"),
    "hole_from_end": e(1.67, "mm", V, "measured", "to hole center, each end; 16.78 apart"),
    "board": e((11.84, 16.47, 4.74), "mm", V, "measured", "width, length including the plate, height with the port"),
    "board_position": e("centered in width, bottom edge flush with the plate's bottom", "", A, "B's description ('bottom-justified')"),
    "screws": e("M2 x 6", "", V, "hardware/cad/README.md"),
    "location": e("rear wall, plate centered at Y 18.5, bottom edge on the floor (Z 8.0)", "", V, "munink_bus.py USB_*"),
}

BUTTON = {  # STARELO 12 mm momentary, aluminum, pre-wired (Amazon listing drawing)
    "thread": e("M12 x 0.75", "", V, "listing drawing"),
    "mounting_hole": e(12.0, "mm", V, "listing"),
    "bezel_diameter": e(13.8, "mm", A, "listing drawing (see ambiguities)"),
    "nut_across_flats": e(13.8, "mm", A, "listing drawing (see ambiguities)"),
    "nut_across_corners": e(15.93, "mm", V, "listing drawing"),
    "nut_thickness": e(3.0, "mm", U, "not given", "fallback used by the check"),
    "depth_behind_panel": e(22.0, "mm", A, "listing drawing 22.01 (see ambiguities)"),
    "wire_exit_allowance": e(6.0, "mm", A, "bend room for the 150 mm leads"),
    "max_panel_thickness": e(None, "mm", U, "not given", "2.0 mm walls assumed fine"),
}

LEDS = {  # bought Dec 2026 (DigiKey): Kingbright LEDs in Lumex holders
    "count": e(2, "", V, "design.py J6"),
    "led_part": e("Kingbright WP154A4SEJ3VBDZGW/CA", "", V, "DigiKey order 754-2029-ND", "5 mm (T-1 3/4) RGB, diffused, common anode"),
    "body_diameter": e(5.0, "mm", V, "DigiKey listing"),
    "flange_diameter": e(5.9, "mm", V, "Kingbright drawing (Arrow listing)"),
    "height": e(8.6, "mm", V, "Kingbright drawing (Arrow listing)", "9.6 max per DigiKey"),
    "holder_part": e("Lumex SSH-LX5091", "", V, "DigiKey order 67-1332-ND", "one-piece black snap-in holder"),
    "holder_panel_hole": e(6.35, "mm", V, "DigiKey listing (.250\")"),
    "holder_outside_diameter": e(7.8, "mm", V, "distributor listing"),
    "holder_grip": e((1.0, 1.8), "mm", U, "not found", "typical snap-holder range; the check uses it until measured"),
    "holder_length_behind_panel": e(8.0, "mm", U, "not found", "fallback used by the check"),
    "lead_bend_allowance": e(6.0, "mm", A, "room to bend the leads and solder wires"),
    "mounting": e("holder snapped into the wall from outside, LED pressed into it from inside", "", V, "earlier parts thread"),
}

BATTERY = {
    "capacity": e(2000, "mAh", V, "B"),
    "connector": e("JST PH 2-pin, + on pad 1", "", V, "docs/03-battery.md"),
    "part": e("Adafruit 2011", "", V, "DigiKey order 1528-1857-ND"),
    "size": e((60.0, 36.0, 7.0), "mm", V, "Adafruit 2011 listing", "the check adds 1 mm for swelling"),
    "mounting": e("foam tape on the inside of the cover", "", V, "hardware/cad/README.md"),
}

WIRING = {  # routes from each part to its board connector (pads in BOARD wire_pads)
    "mated_jst_clearance": e(13.0, "mm", A, "JST PH vertical, not checked (see ambiguities)",
                             "above the board: header, plug and the wires' bend"),
    "bundle_diameter": e(3.0, "mm", A, "4-wire RGB lead, 26-28 AWG", "the check routes a tube this wide"),
    "route_gap": e(0.5, "mm", A, "", "tube runs this far above the parts envelope"),
    "battery_lead": e(80.0, "mm", A, "not on the Adafruit 2011 page; PKCell 2000 mAh (same cell) is sold with ~100 mm",
                      "JST PH plug on the end; see ambiguities"),
    "button_lead": e(150.0, "mm", V, "STARELO listing", "pre-wired"),
    "slack": e(10.0, "mm", A, "", "spare length a lead needs to plug in comfortably"),
    "routes": e({"headlight 1": "J6 headlights", "headlight 2": "J6 headlights",
                 "button": "J7 button", "USB-C": "J2 USB JST"}, "", V, "design.py"),
}

FASTENERS = {
    "insert": e("M3 x D5 x L4 heat-set", "", V, "hardware/cad/README.md", "4.2 mm hole, 9 mm deep"),
    "cover_screw": e("M3 x 6 or 8, ISO 7380 button head (head Ø5.7 x 1.65)", "", V, "hardware/cad/README.md", "3.4 clearance, Ø6.4 counterbore"),
    "board_screw": e("M2 x 4 self-tapping", "", V, "hardware/cad/README.md", "1.6 mm pilot, 3 mm deep"),
    "usb_screw": e("M2 x 6", "", V, "hardware/cad/README.md", "1.7 mm pilot, through the boss"),
    "foam": e(0.8, "mm", V, "hardware/cad/README.md", "behind the panel"),
}

PRINTING = {  # Bambu A1, 0.4 mm nozzle, PLA/PETG, 0.2 mm layers
    "sideways_hole_allowance": e(0.3, "mm", V, "prints of the munink shell",
                                 "holes whose axis lies flat in the print come out this much small and droop; add it to the diameter"),
    "upright_hole_allowance": e(0.2, "mm", A, "typical FDM"),
    "min_wall": e(1.2, "mm", V, "3 perimeters at 0.4"),
    "print_up": e("+Y (display face down on the plate)", "", V, "hardware/cad/README.md"),
}

SECTIONS = [
    ("Display panel (GDEY029T94)", PANEL), ("Panel ribbon (FPC)", RIBBON),
    ("Main board, rev A", BOARD), ("USB-C panel breakout", USB),
    ("Rear button (12 mm panel mount)", BUTTON), ("Headlight LEDs", LEDS),
    ("Battery", BATTERY), ("Wiring", WIRING), ("Fasteners and foam", FASTENERS), ("Printing (Bambu A1)", PRINTING),
]


def fmt(v):
    if isinstance(v, dict):
        return "; ".join(f"{k} {fmt(x)}" for k, x in v.items())
    if isinstance(v, (list, tuple)):
        return ", ".join(fmt(x) for x in v) if not all(isinstance(x, (int, float)) for x in v) else " x ".join(f"{x:g}" for x in v) if len(v) == 3 and not isinstance(v, list) else "(" + ", ".join(f"{x:g}" for x in v) + ")"
    if v is None:
        return "—"
    if isinstance(v, float):
        return f"{v:g}"
    return str(v)


def markdown():
    out = ["# munink components", "",
           "<!-- Generated by hardware/cad/components.py. Edit that file, then run",
           "     python3 components.py > COMPONENTS.md. qa_check.py fails if this is stale. -->", "",
           "Every measurement an enclosure has to respect. Positions are in the bus frame of",
           "`munink_bus.py`: X along the bus from the front bumper face, Y depth from the",
           "display face, Z height from the bottom of the wheels.", "",
           "Status: **verified** (datasheet drawing, PCB design, or measured), **assumed** (typical",
           "value, not measured on our part), **unknown** (no value; the check uses the fallback shown).", "",
           "## Open questions (resolve before trusting a design)", ""]
    for title, text in AMBIGUITIES:
        out.append(f"- **{title}:** {text}")
    out.append("")
    for title, sec in SECTIONS:
        out += [f"## {title}", "", "| Item | Value | Status | Source | Note |", "|---|---|---|---|---|"]
        for k, d in sec.items():
            val = fmt(d["value"]) + (f" {d['unit']}" if d["unit"] and d["value"] is not None and not isinstance(d["value"], dict) else "")
            st = d["status"] if d["status"] == V else f"**{d['status']}**"
            out.append(f"| {k.replace('_', ' ')} | {val} | {st} | {d['source']} | {d['note']} |")
        out.append("")
    return "\n".join(out)


if __name__ == "__main__":
    print(markdown())
