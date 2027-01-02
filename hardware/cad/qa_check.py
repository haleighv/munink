#!/usr/bin/env python3
"""
QA check for munink enclosure exports. Run it on every design before it is
printed, shared or committed; a design that fails is not an output.

Usage:
    qa_check.py --shell shell.step --cover cover.step
    qa_check.py --plate plate.stl [--inlay glass.stl --inlay livery.stl ...]
    qa_check.py --docs-only            (only check COMPONENTS.md is current)

--shell/--cover take STEP or STL, in the bus frame of munink_bus.py
(X along the bus from the front bumper face, Y depth from the display face,
Z height from the bottom of the wheels). --plate takes one STL holding the
shell and the cover laid out for printing; known layouts are in FRAMES and
the right one is found from the board standoffs. A layout not in FRAMES
fails: export in the bus frame, or add the layout.

Every number comes from components.py. Exit status 0 only when every test
passes. See QA.md for what each test protects.

Needs: trimesh, manifold3d, shapely, numpy; cadquery for STEP input.
"""
import argparse
import math
import os
import subprocess
import sys

import numpy as np
import trimesh
from shapely.geometry import Point, Polygon, box as sbox
from shapely.ops import unary_union
import shapely

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import components as C  # noqa: E402

E = "manifold"
val = lambda sec, k: sec[k]["value"]


# ---------------------------------------------------------------- loading

def load(path):
    if path.lower().endswith((".step", ".stp")):
        import cadquery as cq
        shape = cq.importers.importStep(path).val()
        verts, tris = shape.tessellate(0.02, 0.2)
        return trimesh.Trimesh([(v.x, v.y, v.z) for v in verts], tris, process=True)
    return trimesh.load(path, force="mesh")


# Print layouts: 4x4 transforms from the layout's coordinates into the bus frame
FRAMES = {
    # Muni-style design (Dec 2026 zip): shell display face down, cover outer face down
    "plate_v1": {
        "shell": np.array([[1, 0, 0, -62.65], [0, 0, 1, 0], [0, -1, 0, 193.46], [0, 0, 0, 1]], float),
        "cover": np.array([[1, 0, 0, -62.65], [0, 0, -1, 40.0], [0, 1, 0, -62.54], [0, 0, 0, 1]], float),
        # which plate bodies (inlays included) belong to the cover
        "is_cover": lambda m: m.bounds[1][1] < 125.0,
    },
}


def split_plate(mesh):
    bodies = sorted(mesh.split(only_watertight=False), key=lambda m: -abs(m.volume))
    shell, cover = bodies[0], bodies[1]
    return shell, cover


# ---------------------------------------------------------------- geometry helpers

def section2d(mesh, axis, c):
    """Solid cross-section of mesh at plane axis=c, as shapely geometry in the
    other two axes (in order: X->(Y,Z), Y->(X,Z), Z->(X,Y))."""
    n = [0, 0, 0]
    n[axis] = 1
    o = [0, 0, 0]
    o[axis] = c
    sec = mesh.section(plane_origin=o, plane_normal=n)
    if sec is None:
        return Polygon()
    keep = [i for i in range(3) if i != axis]
    g = Polygon()
    for loop in sec.discrete:
        pts = np.asarray(loop)[:, keep]
        if len(pts) < 3:
            continue
        p = Polygon(pts).buffer(0)
        g = g.symmetric_difference(p)
    return g


def holes_of(g):
    polys = [g] if g.geom_type == "Polygon" else list(getattr(g, "geoms", []))
    return [Polygon(h) for p in polys for h in p.interiors]


def inscribed(poly):
    """(center, diameter) of the largest circle inside poly"""
    c = shapely.maximum_inscribed_circle(poly, tolerance=0.02)
    p0 = Point(c.coords[0])
    return p0, 2 * p0.distance(Point(c.coords[1]))


def cyl(axis, a, b, r, lo, hi, sec=64):
    """Cylinder along axis (0=X,1=Y,2=Z) at (a, b) in the other two axes"""
    m = trimesh.creation.cylinder(radius=r, height=hi - lo, sections=sec)
    if axis == 0:
        m.apply_transform(trimesh.transformations.rotation_matrix(math.pi / 2, [0, 1, 0]))
        m.apply_translation([(lo + hi) / 2, a, b])
    elif axis == 1:
        m.apply_transform(trimesh.transformations.rotation_matrix(math.pi / 2, [1, 0, 0]))
        m.apply_translation([a, (lo + hi) / 2, b])
    else:
        m.apply_translation([a, b, (lo + hi) / 2])
    return m


def bx(x0, x1, y0, y1, z0, z1):
    m = trimesh.creation.box(extents=[x1 - x0, y1 - y0, z1 - z0])
    m.apply_translation([(x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2])
    return m


def overlap(a, parts):
    tot = 0.0
    for p in parts:
        r = trimesh.boolean.intersection([a, p], engine=E)
        tot += 0.0 if r.is_empty else abs(r.volume)
    return tot


# ---------------------------------------------------------------- results

class Report:
    def __init__(self):
        self.rows = []

    def add(self, tid, name, ok, measured, needed):
        self.rows.append((tid, name, bool(ok), measured, needed))

    def print(self):
        w = max(len(r[1]) for r in self.rows)
        for tid, name, ok, m, n in self.rows:
            print(f"{'PASS' if ok else 'FAIL'}  {tid:<5} {name:<{w}}  {m}  (need {n})")
        bad = [r for r in self.rows if not r[2]]
        print(f"\n{len(self.rows) - len(bad)}/{len(self.rows)} passed")
        return not bad


# ---------------------------------------------------------------- tests

def check_docs(rep):
    md = os.path.join(HERE, "COMPONENTS.md")
    want = C.markdown() + "\n"
    have = open(md).read() if os.path.exists(md) else ""
    rep.add("S0", "COMPONENTS.md matches components.py", have == want,
            "current" if have == want else "stale or missing", "python3 components.py > COMPONENTS.md")


def detect(shell_raw, cover_raw):
    """Which frame puts the board standoffs where the board's holes are"""
    holes = val(C.BOARD, "mount_holes")
    cands = [("bus", np.eye(4), np.eye(4))] + [(k, f["shell"], f["cover"]) for k, f in FRAMES.items()]
    for name, ts, tc in cands:
        s = shell_raw.copy()
        s.apply_transform(ts)
        g = section2d(s, 1, 3.5)
        hits = 0
        for x, z in holes:
            ring_solid = g.contains(Point(x + 1.6, z)) and g.contains(Point(x - 1.6, z))
            center_open = not g.contains(Point(x, z))
            hits += ring_solid and center_open
        if hits == len(holes):
            c = cover_raw.copy()
            c.apply_transform(tc)
            return name, s, c
    return None, None, None


def run(shell, cover, inlays, rep):
    P, R, B, U, BT, L, BA, F, PR = C.PANEL, C.RIBBON, C.BOARD, C.USB, C.BUTTON, C.LEDS, C.BATTERY, C.FASTENERS, C.PRINTING
    side = val(PR, "sideways_hole_allowance")

    rep.add("S1", "shell is one closed solid", shell.is_watertight and len(shell.split(only_watertight=False)) == 1,
            f"watertight={shell.is_watertight}", "watertight, 1 body")
    rep.add("S2", "cover is one closed solid", cover.is_watertight and len(cover.split(only_watertight=False)) == 1,
            f"watertight={cover.is_watertight}", "watertight, 1 body")
    split_y = float(shell.bounds[1][1])
    L_out = float(shell.bounds[1][0])                  # rear face X

    # ---- display
    x0, z0 = val(P, "position_x0"), val(P, "position_z0")
    ax0, az0 = x0 + val(P, "active_from_non_ribbon_edge"), z0 + val(P, "active_from_long_edges")
    ax1, az1 = ax0 + val(P, "active_length"), az0 + val(P, "active_height")
    # An opening counts only if it goes through the whole display wall, so the
    # wall is sampled at three depths: solid at any of them blocks the view.
    wall = unary_union([section2d(shell, 1, y) for y in (0.3, 1.0, 1.9)])
    aa = sbox(ax0 - 0.2, az0 - 0.2, ax1 + 0.2, az1 + 0.2)
    blocked = wall.intersection(aa).area
    rep.add("D1", "window uncovers the whole active area (+0.2)", blocked < 0.05, f"{blocked:.2f} mm² blocked", "0")
    px1, pz1 = x0 + val(P, "outline_length"), z0 + val(P, "outline_height")
    edge = sbox(x0, z0, px1, pz1).difference(sbox(x0 + 0.8, z0 + 0.8, px1 - 0.8, pz1 - 0.8))
    shown = edge.difference(wall).area
    rep.add("D2", "window hides the panel edge (0.8 border)", shown < 0.05, f"{shown:.2f} mm² of edge visible", "0")
    back = val(P, "back_face_y")
    pocket = bx(x0 - 0.1, px1 + 0.1, 2.05, back - 0.05, z0 - 0.1, pz1 + 0.1)
    v = overlap(pocket, [shell])
    rep.add("D3", "panel fits its pocket (+0.1)", v < 0.01, f"{v:.2f} mm³ in the way", "0")
    nz0, nz1 = val(R, "neck_z")
    rib = bx(px1 - 0.2, px1 + 2.0, 2.1, val(B, "front_face_y") - 0.05, nz0 - 0.3, nz1 + 0.3)
    v = overlap(rib, [shell])
    rep.add("D4", "ribbon has a path past the rib to the board", v < 0.01, f"{v:.2f} mm³ in the way", "0")

    # ---- board
    bx0, bx1 = val(B, "x")
    bz0, bz1 = val(B, "z")
    fy, t, hp = val(B, "front_face_y"), val(B, "thickness"), val(B, "parts_height")
    board = bx(bx0, bx1, fy + 0.01, fy + t, bz0, bz1)
    parts = bx(bx0 + 1, bx1 - 1, fy + t, fy + t + hp, bz0 + 1, bz1 - 1)
    v = overlap(board, [shell, cover]) + overlap(parts, [shell, cover])
    rep.add("B1", "board and parts envelope clear", v < 0.01, f"{v:.2f} mm³ overlap", "0")
    top = section2d(shell, 1, fy - 0.15)
    above = section2d(shell, 1, fy + 0.15)
    for i, (x, z) in enumerate(val(B, "mount_holes")):
        ring = top.contains(Point(x + 1.6, z)) and top.contains(Point(x - 1.6, z))
        h = sorted([hh for hh in holes_of(top) if hh.contains(Point(x, z))], key=lambda q: q.area)
        d = inscribed(h[0])[1] if h else 0.0
        flat = not above.intersects(Point(x, z).buffer(2.0))
        ok = ring and 1.45 <= d <= 1.85 and flat
        rep.add(f"B2.{i + 1}", f"standoff at ({x:g}, {z:g}): pilot, top at Y {fy:g}", ok,
                f"ring={ring} pilot Ø{d:.2f} top-flat={flat}", "solid ring, Ø1.5-1.8 pilot, top at board face")

    # ---- screw posts and the cover
    g = section2d(shell, 1, split_y - 1.0)
    posts = []
    for hh in holes_of(g):
        c, d = inscribed(hh)
        if 3.9 <= d <= 4.6:
            posts.append((c.x, c.y, d))
    rep.add("P1", "four M3 insert holes at the split", len(posts) == 4, f"{len(posts)} found", "4 of Ø4.0-4.6")
    for i, (x, z, d) in enumerate(posts):
        deep = section2d(shell, 1, split_y - 8.0)
        hole_deep = any(hh.contains(Point(x, z)) for hh in holes_of(deep))
        wallt = section2d(shell, 1, split_y - 4.0).contains(Point(x + 3.5, z))
        rep.add(f"P1.{i + 1}", f"insert hole at ({x:.1f}, {z:.1f})", hole_deep and wallt,
                f"Ø{d:.2f}, 8 mm deep={hole_deep}, wall={wallt}", "≥8 mm deep, wall around it")
        cy1 = float(cover.bounds[1][1])
        mid = section2d(cover, 1, split_y + 0.5)          # cover plate, past the lip
        outer = section2d(cover, 1, cy1 - 0.3)            # counterbore
        th = sorted([hh for hh in holes_of(mid) if hh.contains(Point(x, z))], key=lambda q: q.area)
        cb = sorted([hh for hh in holes_of(outer) if hh.contains(Point(x, z))], key=lambda q: q.area)
        dth = inscribed(th[0])[1] if th else 0
        dcb = inscribed(cb[0])[1] if cb else 0
        rep.add(f"P2.{i + 1}", f"cover screw hole over post ({x:.1f}, {z:.1f})", 3.3 <= dth <= 3.7 and dcb >= 6.0,
                f"through Ø{dth:.2f}, counterbore Ø{dcb:.2f}", "Ø3.3-3.7 through, Ø≥6.0 counterbore")

    # ---- rear wall: through-holes
    rear = [h1.intersection(h2) for h1 in holes_of(section2d(shell, 0, L_out - 0.6))
            for h2 in holes_of(section2d(shell, 0, L_out - 1.9)) if h1.intersects(h2)]
    rear = [r for r in rear if r.area > 0.5]
    # USB
    pl, ph, pt = val(U, "plate")
    usb_y, usb_z0 = 18.5, 8.0
    rec = [hh for hh in holes_of(section2d(shell, 0, L_out - pt + 0.05)) if hh.contains(Point(usb_y, usb_z0 + ph / 2))]
    if rec:
        rb = rec[0].bounds
        ok = rb[2] - rb[0] >= pl + 0.2 and rb[3] - rb[1] >= ph + 0.2
        rep.add("U1", "USB-C plate recess (plate + 0.2, 1.58 deep)", ok,
                f"{rb[2] - rb[0]:.2f} x {rb[3] - rb[1]:.2f}", f"≥ {pl + 0.2:.2f} x {ph + 0.2:.2f}")
    else:
        rep.add("U1", "USB-C plate recess (plate + 0.2, 1.58 deep)", False, "no recess at the plate position", "recess")
    bw, blen, bh = val(U, "board")
    ub = bx(L_out - blen + 0.1, L_out - pt - 0.05, usb_y - bw / 2 - 0.1, usb_y + bw / 2 + 0.1, usb_z0 + 0.05, usb_z0 + bh + 0.1)
    v = overlap(ub, [shell, cover])
    rep.add("U2", "USB-C board and port clear behind the plate", v < 0.01, f"{v:.2f} mm³ in the way", "0")
    dx = val(U, "plate")[0] / 2 - val(U, "hole_from_end")
    need = 6.0 - pt + 0.1
    for s in (-1, 1):
        pil = cyl(0, usb_y + s * dx, usb_z0 + ph / 2, 0.6, L_out - pt - need, L_out - pt + 0.01)
        v = overlap(pil, [shell])
        rep.add(f"U3{'ab'[s > 0]}", f"M2 x 6 pilot at Y {usb_y + s * dx:.2f} deep enough", v < 0.01,
                f"{v:.3f} mm³ blocks the screw", f"open {need:.2f} mm past the recess")

    # Button
    bh_need = val(BT, "mounting_hole") + side
    cands = [(r,) + inscribed(r) for r in rear if not r.intersects(Point(usb_y, usb_z0 + 2.5).buffer(3))]
    big = [c for c in cands if c[2] >= 8]
    rep.add("BT1", "rear button hole (12 mm + sideways allowance)", len(big) == 1 and big[0][2] >= bh_need - 0.05,
            f"{len(big)} large hole(s), Ø{big[0][2]:.2f}" if big else "no button-size hole", f"one, Ø≥{bh_need:.2f}")
    if big:
        c = big[0][1]
        by, bz = c.x, c.y
        rod = cyl(0, by, bz, bh_need / 2 - 0.05, L_out - 3, L_out + 1)
        v = overlap(rod, [shell])
        rep.add("BT1b", f"Ø{bh_need - 0.1:.1f} rod passes at (Y {by:.1f}, Z {bz:.1f})", v < 0.01, f"{v:.2f} mm³", "0")
        face = section2d(shell, 0, L_out - 0.15)
        seat = Point(by, bz).buffer(val(BT, "bezel_diameter") / 2).difference(big[0][0].buffer(0.05))
        frac = face.intersection(seat).area / seat.area if seat.area else 0
        rep.add("BT2", "bezel seats on flat wall", frac >= 0.85, f"{frac:.0%} of the bezel ring on wall", "≥85%")
        depth = val(BT, "depth_behind_panel") + val(BT, "wire_exit_allowance")
        inner_face = L_out - 2.0
        nut = cyl(0, by, bz, val(BT, "nut_across_corners") / 2 + 0.2, inner_face - val(BT, "nut_thickness") - 0.5, inner_face - 0.05)
        body = cyl(0, by, bz, val(BT, "mounting_hole") / 2 + 0.2, L_out - depth, inner_face - 0.05)
        v = overlap(nut, [shell, cover]) + overlap(body, [shell, cover]) + overlap(nut, [board, parts]) + overlap(body, [board, parts])
        rep.add("BT3", "nut, body and wires clear inside", v < 0.01, f"{v:.2f} mm³ in the way", "0")

    # ---- front: headlight holders (snap-in, from outside)
    fi = 2.0   # inside face of the front wall (munink_bus.py WALL)
    planes = [section2d(shell, 0, float(x)) for x in np.arange(-6.0, fi - 0.05, 0.2)]
    seeds = [inscribed(h)[0] for h in holes_of(section2d(shell, 0, fi - 0.3)) if h.area > 0.5]
    found = []
    for c in seeds:
        ds, blocked = [], False
        for g in planes:
            if g.contains(c):
                blocked = True
                break
            hs = sorted([h for h in holes_of(g) if h.contains(c)], key=lambda q: q.area)
            if hs:
                ds.append((inscribed(hs[0])[1], hs[0]))
        if not blocked and ds:
            d, h = min(ds, key=lambda t: t[0])       # the narrowest section is the real hole
            found.append((h, c, d))
    hole = val(L, "holder_panel_hole")
    od = val(L, "holder_outside_diameter")
    gmin, gmax = val(L, "holder_grip")
    # the hole can't be smaller than the holder's, and the holder's flange must still cover it
    good = [x for x in found if hole + side - 0.05 <= x[2] <= od - 0.6]
    rep.add("L1", f"{val(L, 'count')} holder holes through the front wall", len(good) >= val(L, "count"),
            ", ".join(f"Ø{x[2]:.2f} at (Y {x[1].x:.1f}, Z {x[1].y:.1f})" for x in found) or "none",
            f"{val(L, 'count')} of Ø{hole + side:.2f} to {od - 0.6:.1f}")
    depth = val(L, "holder_length_behind_panel") + val(L, "lead_bend_allowance")
    for i, (r, c, d) in enumerate(good):
        # wall thickness at the hole edge, where the fingers catch: solid span along X just outside the hole
        y, z = c.x, c.y
        probe = cyl(0, y, z, d / 2 + 0.4, -8.0, fi + 0.01)
        ring = trimesh.boolean.difference([probe, cyl(0, y, z, d / 2 + 0.2, -9.0, fi + 1.0)], engine=E)
        solid = trimesh.boolean.intersection([ring, shell], engine=E)
        t = 0.0 if solid.is_empty else float(solid.bounds[1][0] - solid.bounds[0][0])
        rep.add(f"L2.{i + 1}", f"wall at holder {i + 1} within its grip", gmin - 0.05 <= t <= gmax + 0.05,
                f"{t:.2f} mm", f"{gmin:g} to {gmax:g} mm")
        inner = float(solid.bounds[1][0]) if not solid.is_empty else fi
        env = cyl(0, y, z, od / 2 + 0.2, inner + 0.02, inner + depth)
        v = overlap(env, [shell, cover])
        rep.add(f"L3.{i + 1}", f"holder, LED and leads clear inside at holder {i + 1}", v < 0.01,
                f"{v:.2f} mm³ in the way", "0")

    # ---- battery
    bl, bw2, bt = val(BA, "size")
    cy0 = float(cover.bounds[0][1])
    inner_cover = min(split_y, cy0 + 1.6)       # lip bottom or split
    best = None
    for x in np.arange(5, 140 - bl, 2.5):
        for z in np.arange(8.5, 55 - bw2, 1.5):
            env = bx(x, x + bl, split_y - bt - 1.0 - 0.0, split_y - 0.05, z, z + bw2)
            if overlap(env, [shell, cover, parts, board]) < 0.01:
                best = (x, z)
                break
        if best:
            break
    rep.add("BA1", f"battery {bl:g} x {bw2:g} x {bt:g} (+1 mm swell) fits on the cover",
            best is not None, f"fits at X {best[0]:.1f}, Z {best[1]:.1f}" if best else "no free spot", "a free spot")

    # ---- wiring: is there room to plug in and route every lead?
    W = C.WIRING
    pads = val(B, "wire_pads")
    pcb_top = fy + t
    if best:
        room = split_y - bt - 1.0 - pcb_top
        need = val(W, "mated_jst_clearance")
        under = [k for k in ("J3 battery JST", "J2 USB JST")
                 if best[0] <= pads[k][0] <= best[0] + bl and best[1] <= pads[k][1] <= best[1] + bw2]
        rep.add("W1", "room between the board and the battery for the JST plugs", room >= need,
                f"{room:.1f} mm (over {', '.join(under) or 'no JST'})", f"≥ {need:g} mm")
        # battery lead: from the nearer short end of the battery to J3
        jx, jz = pads["J3 battery JST"]
        ends = [(best[0], best[1] + bw2 / 2), (best[0] + bl, best[1] + bw2 / 2)]
        run_len = min(abs(ex - jx) + abs(ez - jz) for ex, ez in ends) + (split_y - bt / 2 - pcb_top)
        lead = val(W, "battery_lead") - val(W, "slack")
        rep.add("W2", "battery lead reaches J3 (lead toward the nearer end)", run_len <= lead,
                f"{run_len:.1f} mm run", f"≤ {lead:g} mm")
    r_b = val(W, "bundle_diameter") / 2
    yw = pcb_top + hp + val(W, "route_gap") + r_b
    # each lead leaves its part at a point, heading along X (+1 from the front, -1 from the rear),
    # and may turn anywhere within its bend allowance
    starts = {}
    if good:
        for i, (r, c, d) in enumerate(good[:2]):
            starts[f"headlight {i + 1}"] = (fi + val(L, "holder_length_behind_panel"), c.x, c.y, +1, val(L, "lead_bend_allowance"))
    if big:
        starts["button"] = (L_out - val(BT, "depth_behind_panel"), by, bz, -1, val(BT, "wire_exit_allowance"))
    starts["USB-C"] = (L_out - blen, usb_y, usb_z0 + bh / 2, -1, 6.0)

    def tube(a, b):
        a, b = np.array(a, float), np.array(b, float)
        n = np.linalg.norm(b - a)
        if n < 1e-6:
            return None
        m = trimesh.creation.cylinder(radius=r_b, segment=[a, b], sections=24)
        return trimesh.boolean.union([m, trimesh.creation.icosphere(1, r_b).apply_translation(b)], engine=E)

    def path_clear(pts):
        tot = 0.0
        for a, b in zip(pts, pts[1:]):
            m = tube(a, b)
            if m is not None:
                tot += overlap(m, [shell, cover])
        return tot

    names = val(W, "routes")
    for i, (name, pad) in enumerate(names.items()):
        if name not in starts:
            rep.add(f"W3.{i + 1}", f"{name} lead route to {pad}", False, "part not found", "a clear route")
            continue
        x0, sy, sz, sgn, allow = starts[name]
        px, pz = pads[pad]
        tries = {}
        for dx in (allow, allow * 2 / 3, allow / 3):
            sx = x0 + sgn * dx
            base = [(x0, sy, sz), (sx, sy, sz), (sx, yw, sz)]
            tries[f"direct, turning {dx:.0f} mm out"] = base + [(px, yw, pz)]
            tries[f"along X first, turning {dx:.0f} mm out"] = base + [(px, yw, sz), (px, yw, pz)]
            tries[f"along Z first, turning {dx:.0f} mm out"] = base + [(sx, yw, pz), (px, yw, pz)]
        res = {k: path_clear(v) for k, v in tries.items()}
        k = min(res, key=res.get)
        length = sum(np.linalg.norm(np.subtract(b, a)) for a, b in zip(tries[k], tries[k][1:])) + (yw - pcb_top)
        rep.add(f"W3.{i + 1}", f"{name} lead route to {pad}", res[k] < 0.01,
                f"{k}, {length:.0f} mm" if res[k] < 0.01 else f"every route blocked (best {res[k]:.1f} mm³)",
                f"Ø{2 * r_b:g} tube clear of walls and posts")
        if name == "button":
            lead = val(W, "button_lead") - val(W, "slack")
            rep.add("W4", "button leads reach J7", length <= lead, f"{length:.0f} mm", f"≤ {lead:g} mm")

    # ---- inlays
    for i, inl in enumerate(inlays):
        v = overlap(inl, [shell, cover])
        rep.add(f"I{i + 1}", f"inlay {i + 1} doesn't overlap the shell or cover", v < 0.01, f"{v:.3f} mm³", "0")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--shell")
    ap.add_argument("--cover")
    ap.add_argument("--plate")
    ap.add_argument("--inlay", action="append", default=[])
    ap.add_argument("--docs-only", action="store_true")
    a = ap.parse_args()
    rep = Report()
    check_docs(rep)
    if not a.docs_only:
        if a.plate:
            shell_raw, cover_raw = split_plate(load(a.plate))
        elif a.shell and a.cover:
            shell_raw, cover_raw = load(a.shell), load(a.cover)
        else:
            ap.error("--shell and --cover, or --plate")
        frame, shell, cover = detect(shell_raw, cover_raw)
        if frame is None:
            rep.add("F0", "layout recognized (board standoffs found)", False, "no known frame fits",
                    "bus frame, or a layout in FRAMES")
        else:
            print(f"frame: {frame}")
            inl = []
            for p in a.inlay:
                m = load(p)
                for body in m.split(only_watertight=False):
                    if frame != "bus":
                        f = FRAMES[frame]
                        body.apply_transform(f["cover"] if f["is_cover"](body) else f["shell"])
                    inl.append(body)
            run(shell, cover, inl, rep)
    ok = rep.print()
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
