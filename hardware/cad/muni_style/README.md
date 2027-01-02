# Muni-style bus enclosure

`build_muni.py` makes these files from the original design in `original/` in one pass
(`python3 build_muni.py`). Change the script, not the meshes, then run the QA command at the
bottom before using the output.

The Muni-style design, with the changes below so the munink parts fit. Printed as two plates with color inlays (AMS). The shell and its cover are both in the first file.

## Changes for the munink hardware

The shell (with its cover) changed, and the glass and livery inlays changed only where the
front-bottom screw hole moved. The windshield and destination sign files are untouched.

**Windshield and banner:** the shell's windshield is a plain 1.6 mm deep recess, 34.0 wide and
28.9 along the slope, the same as the original design. The banner (the stepped band behind
"19 POLK") is on the separate windshield insert, `2-windshield-plate-2.stl`, with the sign
letters in `4-destination-sign-plate-2.stl`. It only shows once the insert is printed and set in
the recess, so a slicer view of the shell plate alone shows a flat window. Note: the insert is
30.1 along the slope against the recess's 28.9 (in the original design too). Test-fit it before
printing ten; if it won't drop in, scale the insert and the sign together to 28.6 long.

Positions below use the munink CAD axes (hardware/cad): X from the front bumper, Y from the
display face, Z from the bottom of the wheels.

### Shell

- **Rear button:** 12.4 mm hole for the 12 mm panel-mount button (M12 x 0.75), in the middle
  of the rear grille, centered on the USB-C (Z 34.25). The grille grooves under the 13.8 mm
  bezel are filled so it sits flat. The hole has a small flat-topped point toward the open side
  so its top prints cleanly; the bezel covers it. The old 3.8 mm tact-switch hole is filled and
  its pocket removed.
- **Lower rear screw post:** moved down 4 mm (Z 26 to 22) so the button body clears it
  (2.15 mm below, 2.65 mm to the upper post). Same M3 heat-set insert hole, 4.2 x 9 mm.
- **Headlights:** two 6.65 mm holes for the Lumex SSH-LX5091 holders (5 mm LEDs), at
  Y 8.7 and 31.3, Z 19: symmetric about the middle of the front (Y 20, counting the
  cover) and 22.6 mm apart. The one nearer the cover can't go further out without its
  holder hitting the cover's locating lip. Each has a flat seat cut into the face for the
  holder's 7.8 mm flange (the face there is only 6 mm tall between the bumper and the
  slope), and the wall is thinned from inside to 1.4 mm where the fingers catch. The four
  small decorative front lamps are filled flat, so only the headlights show.
- **Mirrors:** both side mirrors (the arms ahead of the windshield pillars, on the shell
  and on the cover) are removed, flush with the pillar faces.
- **Front-bottom screw post:** moved from X 10, Z 16 to X 10, Z 10, out of the holders' and
  leads' way. Its cover screw hole moved with it (clear of the door glass), and the cover's
  locating lip is cut back around it.
- **USB-C faceplate:** the M2 pilot holes go right through the boss, so M2 x 6 screws can't
  bottom out before the plate is tight.

### Cover

- The screw holes for both moved posts moved with them. The old holes are filled, and the
  glass and red stripe inlays over them are made whole again.

### Unchanged, and checked

- Board standoffs (M2), the display window and panel ribs, the USB-C recess and cutout, the
  other three posts, and the inside size all match the munink board and panel.

Old covers won't line up with new shells.

QA: `python3 ../qa_check.py --plate 1-shell-street-side-plate-1.stl --inlay 2-glass-and-tires-street-side-plate-1.stl --inlay 3-red-livery-street-side-plate-1.stl` passes 78/78.
