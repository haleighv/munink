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

## Print

- Shell: display face down on the plate. Every face detail is recessed, so that face is flat.
- Cover: outer face down.
- PLA or PETG (PETG if it will sit in a sunny window), 0.2 mm layers, 3 walls, 15% gyroid, no supports.
- Elephant foot compensation 0.15 mm, so the 0.8 mm grooves and the window chamfer on the first layer stay open.

## Assembly

1. Press the inserts into the four posts.
2. Lay the panel face down into the rib pocket on the inside of the display wall, ribbon toward the rear. Hold it with thin double-sided tape on the glass border.
3. Screw the USB-C faceplate into the rear recess. Wire V to the XIAO's 5V pin and G to GND. Leave D+ and D- unconnected.
4. Tape the protoboard (XIAO and accelerometer), the DESPI-C02 and the LiPo to the floor with VHB or foam tape. The protoboard must be stuck down firmly so taps on the case reach the accelerometer.
5. Screw on the cover.

## Known issues

- The panel moves inward when the front is pressed: only tape and the ribs hold it. Fix planned: a printed backer pressing it forward through thin foam (see `docs/ROADMAP.md`).
- The reset button and the XIAO's USB-C are inside, so flashing means removing the cover.

## Check before printing

- `AA_OFF_X` (3.6 mm): where the panel's active area starts, measured from the panel's edge opposite the ribbon. It sets where the window sits over the pixels.
