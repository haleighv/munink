"""Minimal Specctra SES importer (KiCad 7's ImportSpecctraSES needs the GUI)."""
import re
import pcbnew


def tokenize(s):
    return re.findall(r'\(|\)|"[^"]*"|[^\s()]+', s)


def parse(tokens):
    stack, cur = [], []
    for t in tokens:
        if t == "(":
            stack.append(cur); cur = []
        elif t == ")":
            done = cur; cur = stack.pop(); cur.append(done)
        else:
            cur.append(t.strip('"'))
    return cur[0]


def find(node, key):
    for c in node:
        if isinstance(c, list) and c and c[0] == key:
            yield c


def import_ses(board, path):
    tree = parse(tokenize(open(path).read()))
    routes = next(find(tree, "routes"))
    res = next(find(routes, "resolution"))
    scale = {"um": 1000, "mil": 25400, "mm": 1000000}[res[1]] / int(res[2])   # nm per unit
    layers = {"F.Cu": pcbnew.F_Cu, "B.Cu": pcbnew.B_Cu, "In1.Cu": pcbnew.In1_Cu, "In2.Cu": pcbnew.In2_Cu}
    nout = next(find(routes, "network_out"))
    have = {(t.GetPosition().x, t.GetPosition().y) for t in board.GetTracks() if t.Type() == pcbnew.PCB_VIA_T}
    r = lambda v: (round(v.x / 1000), round(v.y / 1000))
    segs = set()
    for t in board.GetTracks():
        if t.Type() == pcbnew.PCB_TRACE_T:
            a, c = r(t.GetStart()), r(t.GetEnd())
            segs.add((t.GetLayer(), a, c)); segs.add((t.GetLayer(), c, a))
    nt = nv = 0
    for net in find(nout, "net"):
        ni = board.FindNet(net[1])
        for w in find(net, "wire"):
            if any(isinstance(c, list) and c[:2] == ["type", "protect"] for c in w):
                continue
            p = next(find(w, "path"))
            lay, width = layers[p[1]], int(float(p[2]) * scale)
            xy = [int(float(v) * scale) for v in p[3:]]
            pts = [(xy[i], -xy[i + 1]) for i in range(0, len(xy), 2)]
            for a, b in zip(pts, pts[1:]):
                key = (lay, (round(a[0] / 1000), round(a[1] / 1000)), (round(b[0] / 1000), round(b[1] / 1000)))
                if key in segs:
                    continue
                t = pcbnew.PCB_TRACK(board)
                t.SetStart(pcbnew.VECTOR2I(*a)); t.SetEnd(pcbnew.VECTOR2I(*b))
                t.SetWidth(width); t.SetLayer(lay); t.SetNet(ni)
                board.Add(t); nt += 1
        for v in find(net, "via"):
            pos = (int(float(v[2]) * scale), -int(float(v[3]) * scale))
            if pos in have or any(isinstance(c, list) and c[:2] == ["type", "protect"] for c in v):
                continue
            m = re.search(r"_(\d+):(\d+)_um", v[1])
            dia, drill = (int(m.group(1)), int(m.group(2))) if m else (600, 300)
            via = pcbnew.PCB_VIA(board)
            via.SetPosition(pcbnew.VECTOR2I(int(float(v[2]) * scale), -int(float(v[3]) * scale)))
            via.SetWidth(dia * 1000); via.SetDrill(drill * 1000)
            via.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); via.SetNet(ni)
            board.Add(via); nv += 1
    return nt, nv
