#!/bin/bash
# render.sh board.kicad_pcb out.png layers
kicad-cli pcb export svg --exclude-drawing-sheet --page-size-mode 2 -l "$3" -o /tmp/r.svg "$1" >/dev/null 2>&1
python3 -c "
import cairosvg,sys; cairosvg.svg2png(url='/tmp/r.svg', write_to='$2', output_width=int(sys.argv[1]), background_color='white')" ${4:-1800}
