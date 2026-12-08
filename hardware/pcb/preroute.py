"""Hand routes that Freerouting gets wrong, laid down (locked) before autorouting.

TPS62840 (U2, 0.5 mm pins): STOP (6) and MODE (3) to GND (1) under the chip, one GND via below
pin 1, VSYS pins 2 and 4 joined outside the chip and run to C6, the switch node pin 7 to L1, VSET
to R4, and 3V3 pin 8 through L1 to C7. Coordinates are KiCad mm, worked out from the pad
positions; DRC checks them after routing."""
import pcbnew
MM = pcbnew.FromMM
b = pcbnew.LoadBoard("munink.kicad_pcb")


def P(x, y):
    return pcbnew.VECTOR2I(MM(x), MM(y))


def path(net, w, *pts):
    n = b.FindNet(net)
    for a, c in zip(pts, pts[1:]):
        t = pcbnew.PCB_TRACK(b); t.SetStart(P(*a)); t.SetEnd(P(*c)); t.SetWidth(MM(w))
        t.SetLayer(pcbnew.F_Cu); t.SetNet(n); t.SetLocked(True); b.Add(t)


def via(net, x, y):
    v = pcbnew.PCB_VIA(b); v.SetPosition(P(x, y)); v.SetWidth(MM(0.6)); v.SetDrill(MM(0.3))
    v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetNet(b.FindNet(net)); v.SetLocked(True); b.Add(v)


u = {p.GetNumber(): (p.GetPosition().x / 1e6, p.GetPosition().y / 1e6) for p in b.FindFootprintByReference("U2").Pads()}
l1 = {p.GetNumber(): (p.GetPosition().x / 1e6, p.GetPosition().y / 1e6) for p in b.FindFootprintByReference("L1").Pads()}
c6 = {p.GetNumber(): (p.GetPosition().x / 1e6, p.GetPosition().y / 1e6) for p in b.FindFootprintByReference("C6").Pads()}
c7 = {p.GetNumber(): (p.GetPosition().x / 1e6, p.GetPosition().y / 1e6) for p in b.FindFootprintByReference("C7").Pads()}
r4 = {p.GetNumber(): (p.GetPosition().x / 1e6, p.GetPosition().y / 1e6) for p in b.FindFootprintByReference("R4").Pads()}
xm = (u["1"][0] + u["8"][0]) / 2                         # centre line between the pin columns
# GND: 6 -> 3 under the chip, down the centre line to 1, via below 1
path("GND", 0.2, u["6"], u["3"])
path("GND", 0.2, (xm, u["3"][1]), (xm, u["1"][1]), u["1"])
via("GND", u["1"][0], u["1"][1] + 0.95)
path("GND", 0.25, u["1"], (u["1"][0], u["1"][1] + 0.95))
# VSYS: 4 and 2 joined just outside the chip, then to C6
jx = u["2"][0] + 0.875
path("VSYS", 0.25, u["4"], (jx, u["4"][1]), (jx, u["2"][1]), u["2"])
path("VSYS", 0.25, (jx, u["2"][1]), c6["1"])
# switch node: 7 -> L1.1
path("BUCK_SW", 0.25, u["7"], (u["7"][0] - 1.075, u["7"][1]), (l1["1"][0] + 0.6, l1["1"][1] + 0.075))
# VSET: 5 -> R4.1
path("BUCK_VSET", 0.2, u["5"], (u["5"][0], r4["1"][1] + 0.7), r4["1"])
# 3V3: 8 -> L1.2 -> C7.1
path("3V3", 0.25, u["8"], l1["2"])
path("3V3", 0.3, l1["2"], c7["1"])
path("3V3", 0.3, c7["1"], (c7["1"][0], c7["1"][1] + 1.05))
via("3V3", c7["1"][0], c7["1"][1] + 1.05)
b.Save("munink.kicad_pcb")
print("prerouted U2")
