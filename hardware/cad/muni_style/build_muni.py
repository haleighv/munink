"""Build the munink-fit Muni-style design from the original zip (original/), in one pass.
Usage: python3 build_muni.py [original_dir] [out_dir]   (defaults: original/, this folder)
Then run ../qa_check.py on the output (see README.md); it is not an output until QA passes.
Every change is in the bus frame (qa_check.py FRAMES['plate_v1'])."""
import os, sys, shutil, numpy as np, trimesh
from shapely.geometry import Polygon
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')); import qa_check as Q
E = 'manifold'
U = lambda a, b: trimesh.boolean.union([a, b], engine=E)
D = lambda a, b: trimesh.boolean.difference([a, b], engine=E)
I = lambda a, b: trimesh.boolean.intersection([a, b], engine=E)
HERE = os.path.dirname(os.path.abspath(__file__))
src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "original")
out = sys.argv[2] if len(sys.argv) > 2 else HERE
F = Q.FRAMES['plate_v1']; TS, TC = F['shell'], F['cover']
shell, cover = Q.split_plate(trimesh.load(f'{src}/1-shell-street-side-plate-1.stl'))
shell.apply_transform(TS); cover.apply_transform(TC)
inl = {}
for f in ('2-glass-and-tires-street-side-plate-1.stl', '3-red-livery-street-side-plate-1.stl'):
    lst = []
    for b in trimesh.load(f'{src}/{f}').split(only_watertight=False):
        c = F['is_cover'](b); b.apply_transform(TC if c else TS); lst.append([c, b])
    inl[f] = lst

# 1. Mirrors off: everything ahead of the side pillars' face (which leans back with the windshield)
def pillar_face(z): return 0.83 + (z - 38.5) * 0.1413
zs = np.linspace(39.2, 56.3, 30)
poly = [(-14.0, zs[0])] + [(pillar_face(z) - 0.02, z) for z in zs] + [(-14.0, zs[-1])]
def prism(y0, y1):
    p = trimesh.creation.extrude_polygon(Polygon(poly), y1 - y0)       # XY sketch, extruded along Z
    p.apply_transform(np.array([[1, 0, 0, 0], [0, 0, 1, y0], [0, 1, 0, 0], [0, 0, 0, 1]], float))  # sketch Y->Z, extrude->Y
    return p
mirror_s, mirror_c = prism(-0.1, 3.05), prism(36.95, 40.1)
shell = D(shell, mirror_s); cover = D(cover, mirror_c)
for lst in inl.values():
    for it in lst:
        m = mirror_c if it[0] else mirror_s
        if I(it[1], m).volume > 1e-6: it[1] = D(it[1], m)

# 2. Rear button: old tact-switch pocket out and hole filled; grille flat under the bezel; 12.4 teardrop hole
shell = D(shell, Q.bx(135.35, 137.95, 17.26, 25.96, 14.0, 23.0))
shell = U(shell, Q.cyl(0, 18.5, 21.5, 2.2, 137.9, 139.999))
BY, BZ = 18.5, 34.25
shell = U(shell, Q.cyl(0, BY, BZ, 7.4, 138.35, 139.999))
r = 6.2; k = r * 0.7071
prism_t = trimesh.creation.extrude_polygon(Polygon([(k, k), (r * 1.4142, 0), (k, -k)]), 4.0)
prism_t.apply_transform(np.array([[0, 0, 1, 0], [1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 0, 1]], float))
prism_t.apply_translation([136.9, BY, BZ])          # sketch X -> bus Y (print up), tip toward +Y
drop = I(U(Q.cyl(0, BY, BZ, r, 136.9, 140.9), prism_t), Q.bx(136.8, 141.0, BY - r - 1, BY + 6.6, BZ - r - 1, BZ + r + 1))
shell = D(shell, drop)

# 3. USB-C pilots right through the boss
for y in (18.5 - 8.39, 18.5 + 8.39):
    shell = D(shell, Q.cyl(0, y, 11.4, 0.85, 133.65, 136.85, 48))

# 4. Headlights: decorative lamps filled flat, then 5 mm LED holders at Y 8.7 / 31.3 (symmetric about
#    the face's centre, Y 20): flat seat at X -1.2, 6.65 hole, wall thinned to 1.4 from inside
for y, rr in ((6.8, 2.3), (33.2, 2.3), (11.605, 1.8), (28.405, 1.8)):
    shell = U(shell, Q.cyl(0, y, 19.0, rr, -1.5, -0.3))
for y in (8.7, 31.3):
    shell = D(shell, Q.cyl(0, y, 19.0, 4.2, -4.0, -1.2))
    shell = D(shell, Q.cyl(0, y, 19.0, 6.65 / 2, -4.0, 3.0))
    shell = D(shell, Q.cyl(0, y, 19.0, 9.5 / 2, 0.2, 2.5))

# 5. Posts: lower rear (128, 26) -> (128, 22) for the button; front bottom (10, 16) -> (10, 10) for the holders
moves = [((128, 26), (128, 22)), ((10, 16), (10, 10))]
for (ox, oz), (nx, nz) in moves:
    shell = D(shell, Q.cyl(1, ox, oz, 4.3, 2.25, 37.5))
    shell = U(shell, Q.cyl(1, nx, nz, 4.0, 1.9, 37.0))
    shell = D(shell, Q.cyl(1, nx, nz, 2.1, 28.0, 37.5))

# 6. Cover: old screw holes filled (inlays over them made whole), new ones cut, lip cleared
cy1 = float(cover.bounds[1][1])
for (ox, oz), (nx, nz) in moves:
    old = Q.cyl(1, ox, oz, 3.35, 37.0, cy1)
    new = U(Q.cyl(1, nx, nz, 3.2, cy1 - 1.5, cy1 + 0.2), Q.cyl(1, nx, nz, 1.7, 36.8, cy1 + 0.2))
    for lst in inl.values():
        for it in lst:
            if not it[0]: continue
            bb = it[1].bounds
            fill = I(old, Q.bx(bb[0][0], bb[1][0], bb[0][1], bb[1][1], bb[0][2], bb[1][2]))
            if not fill.is_empty and fill.volume > 1e-6: it[1] = U(it[1], fill)
            if I(it[1], new).volume > 1e-6: it[1] = D(it[1], new)
    cover = U(cover, old)
    for lst in inl.values():
        for c, b in lst:
            if c: cover = D(cover, b)
    cover = D(cover, new)
    cover = D(cover, Q.cyl(1, nx, nz, 4.6, 34.0, 36.98))

# back to the print layout
os.makedirs(out, exist_ok=True)
iv = np.linalg.inv
shell.apply_transform(iv(TS)); cover.apply_transform(iv(TC))
trimesh.util.concatenate([shell, cover]).export(f'{out}/1-shell-street-side-plate-1.stl')
for f, lst in inl.items():
    bs = []
    for c, b in lst:
        b.apply_transform(iv(TC if c else TS)); bs.append(b)
    trimesh.util.concatenate(bs).export(f'{out}/{f}')
for f in ('2-windshield-plate-2.stl', '4-destination-sign-plate-2.stl'):
    shutil.copy(f'{src}/{f}', f'{out}/{f}')
print('shell watertight', shell.is_watertight, 'cover watertight', cover.is_watertight)
