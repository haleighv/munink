"""Drop a via next to every SMD pad on a plane net (GND -> In1, 3V3 -> In2),
plus GND stitching vias, before autorouting the signal nets."""
import math

import pcbnew

MM = pcbnew.FromMM
PLANE_NETS = ("GND", "3V3")
VIA_D, VIA_DRILL, CLR = 0.6, 0.3, 0.2


def V(x, y):
    return pcbnew.VECTOR2I(int(x), int(y))


def collides(board, shape, net, clr, skip=None, check_same_vias=True):
    for fp in board.GetFootprints():
        for pad in fp.Pads():
            if pad is skip:
                continue
            if not pad.IsOnLayer(pcbnew.F_Cu) and not pad.IsOnLayer(pcbnew.B_Cu) and pad.GetAttribute() != pcbnew.PAD_ATTRIB_NPTH:
                continue
            same = pad.GetNetname() == net and net != ""
            c = MM(0.05) if same else clr
            if pad.GetAttribute() in (pcbnew.PAD_ATTRIB_PTH, pcbnew.PAD_ATTRIB_NPTH) or pad.IsOnLayer(pcbnew.F_Cu):
                if pad.GetEffectiveShape(pcbnew.F_Cu).Collide(shape, c):
                    if not same:
                        return True
        # keepouts in footprints (antenna)
        for z in fp.Zones():
            if z.GetIsRuleArea() and z.GetDoNotAllowVias():
                if z.Outline().Collide(shape.Centre() if hasattr(shape, "Centre") else shape.GetCenter(), MM(0.5)):
                    return True
    for t in board.GetTracks():
        if t.GetNetname() == net:
            if check_same_vias and t.Type() == pcbnew.PCB_VIA_T and t.GetEffectiveShape(pcbnew.F_Cu).Collide(shape, MM(0.25)):
                return True
            continue
        if t.GetEffectiveShape(t.GetLayer() if t.Type() != pcbnew.PCB_VIA_T else pcbnew.F_Cu).Collide(shape, clr):
            return True
    for z in board.Zones():
        if z.GetIsRuleArea() and z.GetDoNotAllowVias():
            if z.Outline().Collide(shape.Centre(), MM(VIA_D / 2 + 0.05)):
                return True
    # board edge
    edge = board.GetBoardEdgesBoundingBox()
    c = shape.Centre()
    m = MM(VIA_D / 2 + 0.35)
    if c.x < edge.GetLeft() + m or c.x > edge.GetRight() - m or c.y < edge.GetTop() + m or c.y > edge.GetBottom() - m:
        return True
    return False


def add_via(board, pos, net):
    v = pcbnew.PCB_VIA(board)
    v.SetPosition(pos)
    v.SetWidth(MM(VIA_D))
    v.SetDrill(MM(VIA_DRILL))
    v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
    v.SetNet(net)
    v.SetLocked(True)
    board.Add(v)
    return v


def try_via(board, pos, netinfo, clr=MM(CLR)):
    probe = pcbnew.SHAPE_CIRCLE(pos, MM(VIA_D / 2))
    if collides(board, probe, netinfo.GetNetname(), clr):
        return None
    return add_via(board, pos, netinfo)


def fanout(board):
    done, failed = 0, []
    for fp in board.GetFootprints():
        if fp.GetReference().startswith(("J1",)):
            continue
        for pad in fp.Pads():
            net = pad.GetNetname()
            if any(t.GetNetname() == net and (t.GetStart() == pad.GetPosition() or t.GetEnd() == pad.GetPosition())
                   for t in board.GetTracks() if t.Type() == pcbnew.PCB_TRACE_T):
                continue                                 # already hand-routed (preroute.py)
            if net not in PLANE_NETS or pad.GetAttribute() != pcbnew.PAD_ATTRIB_SMD:
                continue
            # the module's big centre pad: put vias right in it
            c = pad.GetPosition()
            sz = pad.GetSize()
            under = any(z.GetIsRuleArea() and z.GetDoNotAllowTracks() and z.IsOnLayer(pcbnew.F_Cu)
                        and z.Outline().Collide(c) for z in board.Zones())
            if fp.GetReference() == "U5" and (min(sz.x, sz.y) > MM(1.0) or under):
                add_via(board, c, pad.GetNet()); done += 1
                continue
            ok = False
            rad = max(sz.x, sz.y) / 2
            for d in (rad + MM(VIA_D / 2 + 0.25), rad + MM(VIA_D / 2 + 0.6), rad + MM(1.3), rad + MM(2.0)):
                for ang in range(0, 360, 15):
                    a = math.radians(ang)
                    pos = V(c.x + d * math.cos(a), c.y + d * math.sin(a))
                    v = try_via(board, pos, pad.GetNet())
                    if v:
                        t = pcbnew.PCB_TRACK(board)
                        t.SetStart(c); t.SetEnd(pos)
                        t.SetWidth(MM(0.2) if min(sz.x, sz.y) < MM(0.4) else MM(0.3))
                        t.SetLayer(pcbnew.F_Cu); t.SetNet(pad.GetNet())
                        # the stub must not hit other copper either
                        in_keepout = any(z.GetIsRuleArea() and z.GetDoNotAllowTracks() and z.IsOnLayer(pcbnew.F_Cu)
                                         and (z.Outline().Collide(c) or z.Outline().Collide(pos))
                                         for z in board.Zones())
                        if in_keepout or collides(board, t.GetEffectiveShape(pcbnew.F_Cu), net, MM(0.15), skip=pad, check_same_vias=False):
                            board.Remove(v)
                            continue
                        t.SetLocked(True)
                        board.Add(t)
                        ok = True; done += 1
                        break
                if ok:
                    break
            if not ok:
                failed.append(f"{fp.GetReference()}.{pad.GetNumber()}")
    return done, failed


if __name__ == "__main__":
    b = pcbnew.LoadBoard("munink.kicad_pcb")
    d, f = fanout(b)
    print("fanout vias", d, "failed", f)
    b.Save("munink.kicad_pcb")
