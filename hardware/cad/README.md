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
- 4 x M3 x 6 or 8 mm screws through the cover (counterbored)
- 2 x M2 x 6 mm screws for the USB-C faceplate (1.7 mm pilot holes)
- 4 x M2 x 4 mm self-tapping screws for the main board (1.6 mm pilot holes in the standoffs)
- 2 x 3 mm diffused common-anode RGB LEDs for the headlights (3.1 mm holes in the front face)
- 1 x 6 x 6 mm tact switch, 9.5 mm tall (3.5 mm round plunger), for the rear button (3.8 mm hole above the USB-C)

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
   - Rear button: glue the tact switch into the square pocket inside the rear wall, plunger through the hole. Wire it to J7.
5. LiPo: tape it to the inside of the cover with foam tape. Plug it into J3.
6. Screw on the cover.

Protoboard build (before the main board): wire V to the XIAO's 5V pin and G to GND, leave D+ and D- unconnected, and tape the protoboard, the DESPI-C02 and the LiPo to the floor.

## Known issues

- The panel moves inward when the front is pressed: only tape and the ribs hold it. Fix planned: a printed backer pressing it forward through thin foam (see `docs/ROADMAP.md`).
- Protoboard build only: the reset button and the XIAO's USB-C are inside, so flashing means removing the cover.

## Check before printing

- `AA_OFF_X` (3.0 mm, from the GDEY029T94 drawing): where the panel's active area starts, measured from the panel's edge opposite the ribbon. It sets where the window sits over the pixels. (Was 3.6, a guess; prints made before this fix show the window 0.6 mm toward the rear.)
