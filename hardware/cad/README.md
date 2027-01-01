# munink enclosure

A single-color city bus, front on the left when you face the display.
Two printed parts plus the USB-C panel breakout from the CAN enclosure.

| File | What |
|---|---|
| `munink_bus_shell.step` | Display side, roof, ends, floor. Open on the far side. |
| `munink_bus_cover.step` | Far-side panel, screws on. |
| `munink_bus_assembly.step` | Both, in place. |
| `munink_bus.py` | CadQuery source. Every size is a named constant at the top. |

Size: 140 x 40 x 61 mm (61 with the roof fairing, 57 without).
Axes: X from the front bumper, Y from the display face, Z from the bottom of the wheels.

## Hardware

- 4 x M3 heat-set inserts (M3 x D5 x L4) in the shell posts (4.2 mm holes, 9 mm deep)
- 4 x M3 x 6 or 8 mm button-head screws (ISO 7380) through the cover. The 1.5 mm counterbores take a button head nearly flush; a socket head stands 1.5 mm proud.
- 2 x M2 x 6 mm screws for the USB-C faceplate (1.7 mm pilot holes)
- 4 x M2 x 4 mm self-tapping screws for the main board (1.6 mm pilot holes in the standoffs)
- 2 x 3 mm diffused common-anode RGB LEDs for the headlights (3.3 mm holes in the front face)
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
   - Headlights: push each LED through its hole from inside until the flange stops on the wall, and glue it. Wire each one's anode and R, G, B legs to J6 (A1 R1 G1 B1, A2 R2 G2 B2).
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
