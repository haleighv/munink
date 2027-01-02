# munink enclosure

Two designs, both checked against the same part spec (`COMPONENTS.md`) and QA
tests (`QA.md`):

- **Current: `muni_style/`.** The Muni-style bus arrival display, with the
  changes that make the munink parts fit (see `muni_style/README.md`). Print
  this one. QA: 78/78.
- **Original: `munink_bus.*`.** The single-color bus below. It stays as the
  CadQuery reference: its axes are the bus frame every dimension in
  `COMPONENTS.md` uses, and `qa_selftest.py` breaks it to prove the checks
  work. QA: 42/42. The `render_*.png` files show this design as it was before
  the 12 mm button and the 5 mm headlights.

Both designs share the board position, standoffs, display window, USB-C
recess and interior. They differ at the rear button (Muni-style: centered in
the rear grille, 34.25 mm up; original: 36.5 mm up), the lower rear screw post
(22 vs. 24 mm up), the front-bottom screw post (Muni-style X 10, Z 10;
original X 20, Z 16) and where the headlights sit (Muni-style Y 8.7 and 31.3
at Z 19, in flat seats; original Y 7.5 and 29.5 at Z 12.5). The Muni-style
side mirrors are removed.

## Original design

A single-color city bus, front on the left when you face the display.
Two printed parts plus the USB-C panel breakout from the CAN enclosure.

| File | What |
|---|---|
| `munink_bus_shell.step` | Display side, roof, ends, floor. Open on the far side. |
| `munink_bus_cover.step` | Far-side panel, screws on. |
| `munink_bus_assembly.step` | Both, in place. |
| `munink_bus.py` | CadQuery source. Every size is a named constant at the top. `python3 munink_bus.py .` exports only if QA passes. |
| `COMPONENTS.md` | Spec sheet: every part measurement, with status and source (generated from `components.py`). |
| `QA.md` | Rules and tests every design has to pass before it's an output. |
| `qa_check.py`, `qa_selftest.py` | The check, and a self-test proving each test can fail. |
| `muni_style/` | The current design: Muni-style bus, modified to fit the munink parts. Print files, its build script (`build_muni.py`, from `original/`) and its own README. |

Size: 140 x 40 x 61 mm (61 with the roof fairing, 57 without).
Axes: X from the front bumper, Y from the display face, Z from the bottom of the wheels.

## Hardware

- 4 x M3 heat-set inserts (M3 x D5 x L4) in the shell posts (4.2 mm holes, 9 mm deep)
- 4 x M3 x 6 or 8 mm button-head screws (ISO 7380) through the cover. The 1.5 mm counterbores take a button head nearly flush; a socket head stands 1.5 mm proud.
- 2 x M2 x 6 mm screws for the USB-C faceplate (1.7 mm pilot holes)
- 4 x M2 x 4 mm self-tapping screws for the main board (1.6 mm pilot holes in the standoffs)
- 2 x Kingbright WP154A4SEJ3VBDZGW/CA 5 mm RGB LEDs in 2 x Lumex SSH-LX5091 snap-in holders for the headlights (6.65 mm holes; the wall is thinned to 1.4 mm from inside where the holder's fingers catch)
- 1 x 12 mm panel-mount momentary button, pre-wired (STARELO aluminum, M12 x 0.75 thread, 13.8 mm bezel, 13.8 mm hex nut), for the rear button (12.4 mm hole between the rear screw posts)

## Print

- Shell: display face down on the plate. Every face detail is recessed, so that face is flat.
- Cover: outer face down.
- PLA or PETG (PETG if it will sit in a sunny window), 0.2 mm layers, 3 walls, 15% gyroid, no supports.
- Elephant foot compensation 0.15 mm, so the 0.8 mm grooves and the window chamfer on the first layer stay open.

## Assembly

1. Press the inserts into the four posts.
2. Lay the panel face down into the rib pocket on the inside of the display wall, ribbon toward the rear. Hold it with thin double-sided tape on the glass border.
3. Screw the USB-C faceplate into the rear recess.
4. Main board (`hardware/pcb`):
   - Put 0.8 mm foam on the back of the panel.
   - Feed the panel ribbon through the board's slot and plug it into J5.
   - Screw the board, parts side out, to the four standoffs with M2 x 4 self-tapping screws.
   - Wire the faceplate's V, D-, D+ and G to J1 (solder) or J2 (JST PH4).
   - Headlights: snap each holder into its hole from outside, then press the LED into it from inside. Wire each LED's anode and R, G, B legs to J6 (A1 R1 G1 B1, A2 R2 G2 B2).
   - Rear button: take the nut off, push the button through the rear hole from outside, and tighten the nut from inside (reach in from the open side). Point the flat top of the teardrop hole at the open side; the bezel covers it. Solder its two leads to J7 (BTN, GND).
5. LiPo: tape it to the inside of the cover with foam tape. Plug it into J3.
6. Screw on the cover.

Protoboard build (before the main board): wire V to the XIAO's 5V pin and G to GND, leave D+ and D- unconnected, and tape the protoboard, the DESPI-C02 and the LiPo to the floor.

## Known issues

- The panel moves inward when the front is pressed: only tape and the ribs hold it. Fix planned: a printed backer pressing it forward through thin foam (see `docs/ROADMAP.md`).
- Protoboard build only: the reset button and the XIAO's USB-C are inside, so flashing means removing the cover.

## Sideways holes

The shell prints display face down, so every hole through the ends lies sideways in the print and comes out slightly undersized with a drooping top. The headlight and button holes are sized up for that. The button hole also has a flat-topped teardrop so its top prints cleanly. If a hole is still tight, ream it with a drill bit by hand rather than scaling the part.

## Check before printing

- `AA_OFF_X` (3.0 mm, checked against the GDEY029T94 drawing): where the panel's active area starts, measured from the panel's edge opposite the ribbon. It sets where the window sits over the pixels. (Was 3.6, a guess; prints made before this fix show the window 0.6 mm toward the rear.)
- The rear screw posts moved to Z 24 and 49 (from 26 and 47) to make room for the 12 mm button. Old covers won't line up with new shells.
