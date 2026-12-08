"""Move each reference designator (and jumper label) to a spot where it clears
other silk, exposed copper and the board edge. Greedy, biggest parts first."""
import pcbnew

MM = pcbnew.FromMM
B = pcbnew.LoadBoard("munink.kicad_pcb")


class R:
    def __init__(s, x0, y0, x1, y1):
        s.x0, s.y0, s.x1, s.y1 = min(x0, x1), min(y0, y1), max(x0, x1), max(y0, y1)

    def hit(s, o, m=0):
        return not (s.x1 + m <= o.x0 or o.x1 + m <= s.x0 or s.y1 + m <= o.y0 or o.y1 + m <= s.y0)


def bb(item):
    b = item.GetBoundingBox()
    return R(b.GetLeft(), b.GetTop(), b.GetRight(), b.GetBottom())


edge = B.GetBoardEdgesBoundingBox()
inner = R(edge.GetLeft() + MM(0.4), edge.GetTop() + MM(0.4), edge.GetRight() - MM(0.4), edge.GetBottom() - MM(0.4))
holes = []      # slot and other cutouts
for d in B.GetDrawings():
    if d.GetLayer() == pcbnew.Edge_Cuts:
        r = bb(d)
        if r.x1 - r.x0 < MM(5) and r.y1 - r.y0 > MM(5):     # the ribbon slot's long sides
            holes.append(R(r.x0 - MM(0.5), r.y0 - MM(0.5), r.x1 + MM(0.5), r.y1 + MM(0.5)))

fixed = []      # obstacles that never move
for fp in B.GetFootprints():
    for pad in fp.Pads():
        if pad.IsOnLayer(pcbnew.F_Cu) or pad.IsOnLayer(pcbnew.F_Mask):
            fixed.append(bb(pad))
    for g in fp.GraphicalItems():
        if g.GetLayer() == pcbnew.F_SilkS and g.GetClass() != "FP_TEXT" and g.GetClass() != "PCB_TEXT":
            fixed.append(bb(g))
movable = {}
for d in B.GetDrawings():
    if d.GetLayer() == pcbnew.F_SilkS and d.GetClass() == "PCB_TEXT":
        t = d.GetText()
        if t.startswith("I_"):
            movable[t] = d
        else:
            fixed.append(bb(d))
# vias are tented (covered by mask), so silk may cross them

placed = []


def free(r):
    if not (r.x0 >= inner.x0 and r.x1 <= inner.x1 and r.y0 >= inner.y0 and r.y1 <= inner.y1):
        return False
    if any(r.hit(h) for h in holes):
        return False
    return not any(r.hit(o, MM(0.12)) for o in fixed + placed)


def place(text, around, label_for=None):
    """Try positions around rect `around`; return True on success."""
    cx, cy = (around.x0 + around.x1) / 2, (around.y0 + around.y1) / 2
    for ang in (0, 90):
        text.SetTextAngleDegrees(ang)
        for gap in (0.25, 0.6, 1.0, 1.5, 2.2, 3.0):
            g = MM(gap)
            cands = []
            text.SetPosition(pcbnew.VECTOR2I(int(cx), int(cy)))
            tb = bb(text)
            w, h = tb.x1 - tb.x0, tb.y1 - tb.y0
            cands += [(cx, around.y0 - g - h / 2), (cx, around.y1 + g + h / 2),
                      (around.x0 - g - w / 2, cy), (around.x1 + g + w / 2, cy)]
            for dx in (-1, 1):
                cands += [(cx + dx * w / 2, around.y0 - g - h / 2), (cx + dx * w / 2, around.y1 + g + h / 2)]
            for x, y in cands:
                text.SetPosition(pcbnew.VECTOR2I(int(x), int(y)))
                r = bb(text)
                if free(r):
                    placed.append(r)
                    return True
    return False


import design as D
MANUAL = {}
MANUAL["C22"] = (119.9, 48.75, 0, 0.7)
for fp in B.GetFootprints():
    m = MANUAL.get(fp.GetReference())
    if m:
        x, z, a, h = m
        r = fp.Reference()
        r.SetTextSize(pcbnew.VECTOR2I(MM(h), MM(h))); r.SetTextThickness(MM(0.12))
        r.SetPosition(pcbnew.VECTOR2I(MM(D.KX0 - x), MM(D.KY0 - z))); r.SetTextAngleDegrees((a - fp.GetOrientationDegrees()) % 360)
        placed.append(bb(r))

fps = sorted([f for f in B.GetFootprints() if f.GetReference() not in MANUAL], key=lambda f: -f.GetBoundingBox(False, False).GetArea())
failed = []
for fp in fps:
    ref = fp.Reference()
    if not ref.IsVisible():
        continue
    crt = fp.GetBoundingBox(False, False)
    around = R(crt.GetLeft(), crt.GetTop(), crt.GetRight(), crt.GetBottom())
    ref.SetKeepUpright(True)
    if not place(ref, around):
        failed.append(fp.GetReference())
        ref.SetTextSize(pcbnew.VECTOR2I(MM(0.7), MM(0.7)))
        ref.SetTextThickness(MM(0.12))
        if not place(ref, around):
            ref.SetPosition(fp.GetPosition())   # last resort: on the body (hidden after assembly)
    lab = {"JP1": "I_BAT", "JP2": "I_MCU", "JP3": "I_SENS"}.get(fp.GetReference())
    if lab and lab in movable:
        rb = bb(ref)
        both = R(min(around.x0, rb.x0), min(around.y0, rb.y0), max(around.x1, rb.x1), max(around.y1, rb.y1))
        if not place(movable[lab], both):
            failed.append(lab)
B.Save("munink.kicad_pcb")
print("could not place cleanly:", failed)
