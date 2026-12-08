"""Autoroute munink.kicad_pcb with Freerouting, then add the outer GND pours.

usage: route.py [passes]      (each KiCad step runs in its own process; pcbnew
                               segfaults if two boards are juggled in one)
"""
import os
import shutil
import subprocess
import sys

STEP_EXPORT = '''
import pcbnew
b = pcbnew.LoadBoard("munink.kicad_pcb")
pcbnew.ExportSpecctraDSN(b, "munink.dsn")
'''

STEP_IMPORT = '''
import pcbnew
import design as D
from ses_import import import_ses
from gen_pcb import zone
b = pcbnew.LoadBoard("munink.kicad_pcb")
print("imported", import_ses(b, "munink.ses"))
full = [(D.BOARD_X0, D.BOARD_Z0), (D.BOARD_X1, D.BOARD_Z0), (D.BOARD_X1, D.BOARD_Z1), (D.BOARD_X0, D.BOARD_Z1)]
gnd = b.FindNet("GND")
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
b.Save("munink.kicad_pcb")
print("tracks", len(b.GetTracks()))
'''

STEP_POUR = '''
import pcbnew
b = pcbnew.LoadBoard("munink.kicad_pcb")
src = [z for z in b.Zones() if z.GetZoneName() == "GND_plane"][0]
for lay in (pcbnew.F_Cu, pcbnew.B_Cu):
    z = src.Duplicate().Cast()
    z.SetLayer(lay)
    z.SetZoneName("GND_pour")
    z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    b.Add(z)
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
b.Save("munink.kicad_pcb")
'''


def py(code):
    open("_step.py", "w").write(code)
    r = subprocess.run([sys.executable, "_step.py"], capture_output=True, text=True)
    out = "\n".join(l for l in (r.stdout + r.stderr).splitlines() if "swig/python" not in l)
    if r.returncode:
        raise SystemExit(out)
    return out


if __name__ == "__main__":
    passes = sys.argv[1] if len(sys.argv) > 1 else "30"
    shutil.copy("munink.kicad_pcb", "munink_placed.kicad_pcb")
    py(STEP_EXPORT)
    r = subprocess.run(["java", "-jar", os.environ.get("FREEROUTING_JAR", "freerouting-2.0.1.jar"), "--gui.enabled=false",
                        "-de", "munink.dsn", "-do", "munink.ses", "-mp", passes],
                       capture_output=True, text=True, timeout=1500)
    log = (r.stdout + r.stderr).splitlines()
    print("\n".join(l for l in log if "pass #" in l)[-300:])
    print(py(STEP_IMPORT))
