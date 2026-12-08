"""Remove short dangling track pieces the router leaves on top of hand-routed copper."""
import re, pcbnew
b = pcbnew.LoadBoard("munink.kicad_pcb")
rpt = open("/tmp/drc.rpt").read()
gone = 0
for m in re.finditer(r"\[track_dangling\].*?\n.*?\n\s+@\(([\d.]+) mm, ([\d.]+) mm\): Track \[(\S+)\] on (\S+), length ([\d.]+) mm", rpt):
    x, y, net, layer, length = float(m.group(1)), float(m.group(2)), m.group(3), m.group(4), float(m.group(5))
    if length > 1.0:
        continue
    for t in b.GetTracks():
        if t.Type() == pcbnew.PCB_TRACE_T and t.GetNetname() == net and abs(t.GetLength() / 1e6 - length) < 0.002:
            mid = (t.GetStart() + t.GetEnd()) / 2 if hasattr(t.GetStart(), "__add__") else None
            b.Remove(t); gone += 1
            break
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
b.Save("munink.kicad_pcb")
print("removed", gone)
