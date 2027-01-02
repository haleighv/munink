"""
munink bus enclosure, two printed parts:
  shell  - display side, roof, ends, floor; open on the far side
  cover  - far side panel, screws on with 4 x M3 into heat-set inserts

Axes (mm): X = length, 0 at the front bumper, 140 at the rear.
           Y = depth, 0 = display face, 40 = far-side face.
           Z = height, 0 = bottom of the wheels.
"""
import cadquery as cq

# --- Overall ---
L, D = 140.0, 40.0
Z_BOT, Z_ROOF = 6.0, 57.0          # body bottom / roof (wheels go below Z_BOT)
WALL = 2.0
COVER_T = 3.0
Y_SPLIT = D - COVER_T              # shell/cover joint (37)
Z_FLOOR = Z_BOT + WALL             # inside floor (8)

# Side profile (X, Z): front rake from (0,24) to (12,57)
PROFILE = [(0, Z_BOT), (L, Z_BOT), (L, Z_ROOF), (12, Z_ROOF), (0, 24)]
FILLETS = {(0, Z_BOT): 3, (L, Z_BOT): 3, (L, Z_ROOF): 5, (12, Z_ROOF): 6, (0, 24): 2}

# --- E-paper GDEY029T94: outline 79.0 x 36.7 x 1.2, active 66.896 x 29.056 ---
PANEL_X0, PANEL_Z0 = 30.0, 17.0    # panel outline bottom-front corner (ribbon at the rear end)
PANEL_W, PANEL_H, PANEL_T = 79.0, 36.7, 1.2
AA_OFF_X = 3.0                     # active area from the panel's non-ribbon edge (GDEY029T94 drawing)
AA_W, AA_H = 66.896, 29.056
AA_OFF_Z = (PANEL_H - AA_H) / 2    # active area is centered top/bottom
WIN_MARGIN = 0.5                   # window overlaps the active area's border by this
RIB_CLR, RIB_W, RIB_H = 0.25, 1.2, 1.6
FPC_GAP = 22.0                     # gap in the rear rib for the ribbon

# --- USB-C panel breakout (same part as the CAN enclosure) ---
USB_Y = D / 2 - 1.5                # centered on the shell's inside (2..37)
USB_RECESS = (20.5, 7.2, 1.6)      # Y width, Z height, depth
USB_CUT = (12.5, 5.3)
USB_BOSS_T = 4.0                   # extra rear-wall thickness behind the plate
# Plate 20.12 x 6.8 x 1.58, 2.36 mm holes 16.78 apart. Pilots go right through the 4.4 mm of boss
# behind the recess, so an M2 x 6 (4.42 mm past a 1.58 mm plate) can't bottom out and stop short.
USB_HOLE_D, USB_HOLE_DX = 1.7, 8.39
USB_HOLE_DEPTH = WALL + USB_BOSS_T - USB_RECESS[2] + 0.5

# --- Headlights and rear button (hardware/pcb J6, J7) ---
# 5 mm RGB LEDs in Lumex SSH-LX5091 snap-in holders (COMPONENTS.md): 6.35 mm panel hole plus
# 0.3 for a sideways hole in the print. The wall is thinned from inside to HEADLIGHT_WALL where the
# holder's fingers catch. Z 12.5 keeps the 7.8 mm flange off the bumper line and the holder off the floor.
HEADLIGHT_D = 6.65
HEADLIGHT_WALL, HEADLIGHT_CBORE_D = 1.4, 9.5
HEADLIGHTS = [(7.5, 12.5), (29.5, 12.5)]           # (Y, Z) on the front face
# Rear button: 12 mm panel-mount momentary (STARELO, aluminum, pre-wired): M12 x 0.75 thread,
# 13.8 mm bezel outside, hex nut 13.8 across flats / 15.93 across corners inside, about 22 mm of
# body behind the panel face. It sits between the two rear screw posts, centered on the USB-C.
BTN_Y, BTN_Z = D / 2 - 1.5, 36.5
BTN_HOLE_D = 12.4                  # 12.0 thread; the hole lies sideways in the print and sags
BTN_TEARDROP_R = 6.6               # flat-topped teardrop so the top prints; stays under the bezel
BTN_BEZEL_D, BTN_NUT_AC, BTN_DEPTH = 13.8, 15.93, 22.0   # for clearance checks

# --- Screw posts: M3 heat-set inserts (D5 x L4) ---
# The rear two are 25 mm apart (Z 24 and 49) to leave 2.4 mm each side of the rear button's body.
# The front-bottom post sits at X 20, clear of the headlight holders and their leads.
POSTS = [(20, 16), (20, 47), (128, 24), (128, 49)]   # (X, Z)
POST_D, INSERT_D, INSERT_DEPTH = 8.0, 4.2, 9.0   # deep enough for M3 x 8
SCREW_D, CBORE_D, CBORE_DEPTH = 3.4, 6.4, 1.5

# --- Main board (hardware/pcb): sits behind the panel on foam, parts facing the cover ---
PCB_X0, PCB_X1, PCB_Z0, PCB_Z1, PCB_T = 25.0, 122.6, 9.0, 54.5, 1.6
PCB_Y = WALL + PANEL_T + 0.8                       # board front face: panel back + 0.8 mm foam (4.0)
PCB_SLOT = (109.5, 110.9, 27.35, 43.35)            # ribbon slot, X0 X1 Z0 Z1
PCB_HOLES = [(27.4, 12.3), (66.0, 12.3), (102.0, 12.3), (117.0, 51.0)]   # M2, must match pcb/design.py
STANDOFF_D, STANDOFF_PILOT, STANDOFF_PILOT_DEPTH = 4.5, 1.6, 3.0         # M2 x 4 self-tapping
PCB_PARTS_H = 6.5                                  # tallest part on the board (vertical JST)

# --- Wheels and details ---
WHEELS_X, WHEEL_R, WHEEL_Z = (38.0, 114.0), 8.0, 8.0
ARCH_R, GROOVE = 10.0, 0.8         # groove = depth of recessed details
LIP_IN, LIP_W, LIP_H = 2.2, 1.2, 1.5


def profile_solid(y0, y1):
    """Body side profile extruded from y0 to y1, corners filleted."""
    s = (cq.Workplane("XZ").polyline(PROFILE).close()
         .extrude(-(y1 - y0)).translate((0, y0, 0)))
    for (x, z), r in FILLETS.items():
        s = s.edges(cq.selectors.BoxSelector((x - .1, y0 - 1, z - .1), (x + .1, y1 + 1, z + .1))).fillet(r)
    return s


def box(x0, x1, y0, y1, z0, z1):
    return cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=False).translate((x0, y0, z0))


def cyl_y(x, z, r, y0, y1):
    return cq.Workplane("XZ").circle(r).extrude(-(y1 - y0)).translate((x, y0, z))


def face_cut(x0, x1, z0, z1, face_y, depth=GROOVE):
    """Recess on a side face (face_y = 0 or D)."""
    y0 = 0 if face_y == 0 else D - depth
    return box(x0, x1, y0 - .01, y0 + depth + .01, z0, z1)


def groove_rect(x0, x1, z0, z1, face_y, w=GROOVE):
    """Outline groove (like a door or window frame)."""
    outer = face_cut(x0, x1, z0, z1, face_y)
    inner = face_cut(x0 + w, x1 - w, z0 + w, z1 - w, face_y)
    return outer.cut(inner)


def wheel_feet(y0, y1):
    """The part of each wheel below the body: the bus stands on these."""
    feet = None
    for x in WHEELS_X:
        w = cyl_y(x, WHEEL_Z, WHEEL_R, y0, y1).intersect(box(x - 10, x + 10, y0, y1, 0, Z_BOT + 0.5))
        feet = w if feet is None else feet.union(w)
    return feet


def wheel_details(face_y):
    """Arch groove (ring between wheel and arch, above the body bottom) and hub."""
    cuts = None
    y0 = 0 if face_y == 0 else D - 1.0
    for x in WHEELS_X:
        ring = cyl_y(x, WHEEL_Z, ARCH_R, y0 - .01, y0 + 1.01).cut(cyl_y(x, WHEEL_Z, WHEEL_R, y0 - 1, y0 + 2))
        ring = ring.intersect(box(x - 12, x + 12, y0 - 1, y0 + 2, Z_BOT, Z_BOT + 20))
        hub_y0 = 0 if face_y == 0 else D - 0.6
        hub = cyl_y(x, WHEEL_Z, 3.5, hub_y0 - .01, hub_y0 + 0.61)
        c = ring.union(hub)
        cuts = c if cuts is None else cuts.union(c)
    return cuts


def rake_cut(z0, z1, y0, y1, depth=GROOVE):
    """Recess on the raked windshield face between heights z0 and z1."""
    (xa, za), (xb, zb) = (0, 24), (12, Z_ROOF)
    import math
    ang = math.degrees(math.atan2(xb - xa, zb - za))       # lean back from vertical
    zc = (z0 + z1) / 2
    xc = xa + (xb - xa) * (zc - za) / (zb - za)
    slant = (z1 - z0) / math.cos(math.radians(ang))
    b = (cq.Workplane("XY").box(2 * depth, y1 - y0, slant)
         .rotate((0, 0, 0), (0, 1, 0), ang)
         .translate((xc, (y0 + y1) / 2, zc)))
    return b


# ---------------- Shell ----------------
cavity = (cq.Workplane("XZ").polyline(PROFILE).close().offset2D(-WALL, kind="intersection")
          .extrude(-(Y_SPLIT - WALL + 1)).translate((0, WALL, 0)))
shell = profile_solid(0, Y_SPLIT).cut(cavity)

# Roof fairing
# Trapezoid section: the display-side face slopes at 45 deg so it prints without support
fairing = (cq.Workplane("YZ").polyline([(0.8, Z_ROOF - 1), (36.0, Z_ROOF - 1), (36.0, Z_ROOF), (33.0, Z_ROOF + 4),
                                        (5.8, Z_ROOF + 4), (0.8, Z_ROOF - 1)]).close()
           .extrude(104).translate((22, 0, 0)))
fairing = fairing.edges(">Z").fillet(1.5)
shell = shell.union(fairing)

# Wheels
shell = shell.union(wheel_feet(0, Y_SPLIT)).cut(wheel_details(0))

# Display window, chamfered on the outside
win_x0 = PANEL_X0 + AA_OFF_X - WIN_MARGIN
win_x1 = PANEL_X0 + AA_OFF_X + AA_W + WIN_MARGIN
win_z0 = PANEL_Z0 + AA_OFF_Z - WIN_MARGIN
win_z1 = PANEL_Z0 + AA_OFF_Z + AA_H + WIN_MARGIN
window =(cq.Workplane("XZ").center(win_x0 - 0.8, win_z0 - 0.8)
          .rect(win_x1 - win_x0 + 1.6, win_z1 - win_z0 + 1.6, centered=False)
          .workplane(offset=-0.8).center(0.8, 0.8)
          .rect(win_x1 - win_x0, win_z1 - win_z0, centered=False)
          .loft().translate((0, -0.01, 0)))
window = window.union(box(win_x0, win_x1, 0.5, WALL + .1, win_z0, win_z1))
shell = shell.cut(window)

# Panel locating ribs on the inside of the display wall
px0, px1 = PANEL_X0 - RIB_CLR, PANEL_X0 + PANEL_W + RIB_CLR
pz0, pz1 = PANEL_Z0 - RIB_CLR, PANEL_Z0 + PANEL_H + RIB_CLR
ry0, ry1 = WALL - .01, WALL + RIB_H
zc = (pz0 + pz1) / 2
ribs = (box(px0 - RIB_W, px1 + RIB_W, ry0, ry1, pz0 - RIB_W, pz0)                      # bottom
        .union(box(px0 - RIB_W, px1 + RIB_W, ry0, ry1, pz1, min(pz1 + RIB_W, Z_ROOF - WALL)))  # top
        .union(box(px0 - RIB_W, px0, ry0, ry1, pz0, pz1))                              # front end
        .union(box(px1, px1 + RIB_W, ry0, ry1, pz0, zc - FPC_GAP / 2))                 # rear end, split
        .union(box(px1, px1 + RIB_W, ry0, ry1, zc + FPC_GAP / 2, pz1)))                 # for the ribbon
shell = shell.union(ribs)

# Screw posts with insert holes (open toward the cover)
for x, z in POSTS:
    post = cyl_y(x, z, POST_D / 2, WALL - .5, Y_SPLIT)
    shell = shell.union(post)
for x, z in POSTS:
    shell = shell.cut(cyl_y(x, z, INSERT_D / 2, Y_SPLIT - INSERT_DEPTH, Y_SPLIT + .1))

# Standoffs for the main board, from the display wall to the board's front face
for x, z in PCB_HOLES:
    shell = shell.union(cyl_y(x, z, STANDOFF_D / 2, WALL - .5, PCB_Y))
    shell = shell.cut(cyl_y(x, z, STANDOFF_PILOT / 2, PCB_Y - STANDOFF_PILOT_DEPTH, PCB_Y + .1))

# USB-C faceplate in the rear bumper
rw, rh, rd = USB_RECESS
# Runs from the display wall so it has no underside when the shell prints display face down
boss = box(L - WALL - USB_BOSS_T, L - WALL + .01, WALL - .01, USB_Y + rw / 2 + 2, Z_FLOOR - .01, Z_FLOOR + rh + 2)
shell = shell.union(boss)
shell = shell.cut(box(L - rd, L + .1, USB_Y - rw / 2, USB_Y + rw / 2, Z_FLOOR, Z_FLOOR + rh))
cw, ch = USB_CUT
shell = shell.cut(box(L - WALL - USB_BOSS_T - .1, L, USB_Y - cw / 2, USB_Y + cw / 2, Z_FLOOR, Z_FLOOR + ch))
for s in (-1, 1):
    hole = (cq.Workplane("YZ").circle(USB_HOLE_D / 2).extrude(USB_HOLE_DEPTH + .1)
            .translate((L - rd - USB_HOLE_DEPTH, USB_Y + s * USB_HOLE_DX, Z_FLOOR + 3.4)))
    shell = shell.cut(hole)

# Display-side details (all recessed, so the face prints flat)
shell = shell.cut(groove_rect(12, 27, 7.5, 49, 0))                  # two-leaf front door
shell = shell.cut(face_cut(19.1, 19.9, 8.3, 48.2, 0))               # door split
shell = shell.cut(groove_rect(112, 132, 33, 50, 0))                 # rear window
for z in (21.5, 24.5, 27.5):
    shell = shell.cut(face_cut(112, 132, z, z + 0.8, 0))            # engine louvers

# Front: windshield, sign, headlights
shell = shell.cut(rake_cut(30, 48.5, 4, 33))
shell = shell.cut(rake_cut(50.5, 54, 7, 30))
shell = shell.cut(box(-.1, GROOVE, 3, 34, 16.5, 17.3))              # bumper line

for y, z in HEADLIGHTS:
    shell = shell.cut(cq.Workplane("YZ").circle(HEADLIGHT_D / 2).extrude(WALL + 1).translate((-0.5, y, z)))
    shell = shell.cut(cq.Workplane("YZ").circle(HEADLIGHT_CBORE_D / 2).extrude(WALL).translate((HEADLIGHT_WALL, y, z)))

# Rear button: M12 hole through the wall. Print "up" is +Y, so the teardrop points +Y, clipped
# flat at BTN_TEARDROP_R (a short bridge) so the bezel still covers it. On a "YZ" workplane the
# sketch's first axis is the part's Y and its second is Z.
_r = BTN_HOLE_D / 2
_k = _r * 0.7071                   # where the 45 deg tangents leave the circle
_drop = (cq.Workplane("YZ").circle(_r).extrude(WALL + 1)
         .union(cq.Workplane("YZ").polyline([(_k, _k), (_r * 1.4142, 0), (_k, -_k)]).close().extrude(WALL + 1))
         .intersect(cq.Workplane("YZ").center((BTN_TEARDROP_R - _r - 1) / 2, 0)    # keeps Y <= BTN_TEARDROP_R
                    .rect(BTN_TEARDROP_R + _r + 1, 2 * _r + 1).extrude(WALL + 1)))
shell = shell.cut(_drop.translate((L - WALL - 0.5, BTN_Y, BTN_Z)))

# Rear: back window (above the button's 13.8 mm bezel) and tail lights
shell = shell.cut(box(L - GROOVE, L + .1, 6, 31, 45, 52))
for y0, y1 in ((3, 6), (31, 34)):
    shell = shell.cut(box(L - GROOVE, L + .1, y0, y1, 26, 35))

# ---------------- Cover ----------------
cover = profile_solid(Y_SPLIT, D).union(wheel_feet(Y_SPLIT, D))

# Locating lip that sits just inside the shell walls
inner = cq.Workplane("XZ").polyline(PROFILE).close().offset2D(-LIP_IN)
inner2 = cq.Workplane("XZ").polyline(PROFILE).close().offset2D(-(LIP_IN + LIP_W))
lip = (inner.extrude(LIP_H).translate((0, Y_SPLIT, 0))
       .cut(inner2.extrude(LIP_H + 1).translate((0, Y_SPLIT + .5, 0))))
lip = lip.cut(box(L - WALL - USB_BOSS_T - 1, L, 0, D, Z_FLOOR - 1, Z_FLOOR + rh + 3))   # clear the USB boss
for x, z in POSTS:
    lip = lip.cut(cyl_y(x, z, POST_D / 2 + 0.6, Y_SPLIT - 5, Y_SPLIT + 1))
cover = cover.union(lip)

for x, z in POSTS:
    cover = cover.cut(cyl_y(x, z, SCREW_D / 2, Y_SPLIT - 5, D + 1))
    cover = cover.cut(cyl_y(x, z, CBORE_D / 2, D - CBORE_DEPTH, D + 1))

cover = cover.cut(wheel_details(D))
for i in range(5):                                                  # window bays
    x0 = 24 + i * 20.5
    cover = cover.cut(groove_rect(x0, x0 + 18.5, 30, 50, D))

# Main board stand-in, for fit checks and the assembly only (not printed)
pcb = box(PCB_X0, PCB_X1, PCB_Y, PCB_Y + PCB_T, PCB_Z0, PCB_Z1)
pcb = pcb.cut(box(PCB_SLOT[0], PCB_SLOT[1], PCB_Y - 1, PCB_Y + PCB_T + 1, PCB_SLOT[2], PCB_SLOT[3]))
for x, z in PCB_HOLES:
    pcb = pcb.cut(cyl_y(x, z, 1.1, PCB_Y - 1, PCB_Y + PCB_T + 1))
parts_env = box(PCB_X0 + 1, PCB_X1 - 1, PCB_Y + PCB_T, PCB_Y + PCB_T + PCB_PARTS_H, PCB_Z0 + 1, PCB_Z1 - 1)

if __name__ == "__main__":
    # Export to a staging folder, run the QA check on it, and only then move
    # the files into place: a design that fails QA is never an output (QA.md).
    import os, shutil, subprocess, sys, tempfile
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    stage = tempfile.mkdtemp(prefix="munink_cad_")
    cq.exporters.export(shell, f"{stage}/munink_bus_shell.step")
    cq.exporters.export(cover, f"{stage}/munink_bus_cover.step")
    asm = (cq.Assembly(name="munink_bus")
           .add(shell, name="shell", color=cq.Color(0.88, 0.86, 0.82))
           .add(cover, name="cover", color=cq.Color(0.84, 0.82, 0.78))
           .add(pcb, name="pcb", color=cq.Color(0.1, 0.4, 0.2)))
    asm.save(f"{stage}/munink_bus_assembly.step")
    cq.exporters.export(shell, f"{stage}/munink_bus_shell.stl", tolerance=0.05, angularTolerance=0.2)
    cq.exporters.export(cover, f"{stage}/munink_bus_cover.stl", tolerance=0.05, angularTolerance=0.2)
    for n, s_ in (("shell", shell), ("cover", cover)):
        bb = s_.val().BoundingBox()
        print(n, "valid", s_.val().isValid(), "bbox", [round(v, 2) for v in (bb.xmin, bb.xmax, bb.ymin, bb.ymax, bb.zmin, bb.zmax)],
              "vol", round(s_.val().Volume() / 1000, 1), "cm3")
    here = os.path.dirname(os.path.abspath(__file__))
    qa = subprocess.run([sys.executable, os.path.join(here, "qa_check.py"),
                         "--shell", f"{stage}/munink_bus_shell.step", "--cover", f"{stage}/munink_bus_cover.step"])
    if qa.returncode != 0:
        print(f"\nQA FAILED: nothing exported. The failing files are in {stage} for inspection.", file=sys.stderr)
        sys.exit(1)
    os.makedirs(out, exist_ok=True)
    for f in os.listdir(stage):
        shutil.move(os.path.join(stage, f), os.path.join(out, f))
    print(f"QA passed: exported to {out}")
