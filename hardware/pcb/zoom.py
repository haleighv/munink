import sys, subprocess, cairosvg, re
# zoom.py board out.png X Z halfwidth layers
b, out, X, Z, hw = sys.argv[1], sys.argv[2], float(sys.argv[3]), float(sys.argv[4]), float(sys.argv[5])
layers = sys.argv[6] if len(sys.argv) > 6 else "F.Cu,B.Cu,F.SilkS,Edge.Cuts,F.Fab"
subprocess.run(["kicad-cli","pcb","export","svg","--exclude-drawing-sheet","--page-size-mode","0","-l",layers,"-o","/tmp/z.svg",b],capture_output=True)
s=open('/tmp/z.svg').read()
kx, ky = 140-X, 70-Z
s=re.sub(r'viewBox="[^"]*"', f'viewBox="{kx-hw:.3f} {ky-hw*0.6:.3f} {2*hw:.3f} {1.2*hw:.3f}"', s, count=1)
s=re.sub(r'(<svg[^>]*?) width="[^"]*"', r'\1 width="1600"', s, count=1)
s=re.sub(r'(<svg[^>]*?) height="[^"]*"', r'\1 height="960"', s, count=1)
open('/tmp/z2.svg','w').write(s)
cairosvg.svg2png(url='/tmp/z2.svg', write_to=out, background_color='white')
