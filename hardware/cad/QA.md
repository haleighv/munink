# Enclosure CAD QA

Rules for making or changing any munink enclosure design: `munink_bus.py`, a
design from another tool (a zip of STLs, a 3MF), or mesh edits to one.

## The rule

**A design that hasn't passed `qa_check.py` with zero failures isn't an output.**
Don't print it, share it, commit it, or hand it over, renders included. This
holds for small edits too. Every regression so far came from a "small" change.

`munink_bus.py` enforces this itself: it exports to a staging folder, runs the
check, and only moves files into place on a pass.

## Before designing

1. **Get every dimension from `components.py`** (rendered as `COMPONENTS.md`).
   If a part or measurement isn't there, add it first, with its status
   (`verified`, `assumed` or `unknown`) and source. Then regenerate:
   `python3 components.py > COMPONENTS.md`.
2. **Read the open questions** at the top of `COMPONENTS.md`. A design that
   depends on an `assumed` or `unknown` value must say so when it's delivered.
3. **Work in the bus frame:** X along the bus from the front bumper face, Y
   depth from the display face, Z height from the bottom of the wheels. A tool
   that exports a print layout instead needs its layout added to `FRAMES` in
   `qa_check.py` first. The check refuses layouts it doesn't know.

## Running the check

From `hardware/cad`:

```bash
# munink_bus.py (runs the check itself)
python3 munink_bus.py .

# any shell and cover in the bus frame (STEP or STL)
python3 qa_check.py --shell shell.step --cover cover.step

# a print layout with both parts on one plate, plus color inlays
python3 qa_check.py --plate 1-shell.stl --inlay 2-glass.stl --inlay 3-livery.stl
```

It prints PASS or FAIL per test with the measured value and the requirement, and
exits non-zero on any failure. Paste the summary line into the delivery note.

## What it tests

| ID | Checks | Why (what it caught or would catch) |
|---|---|---|
| S0 | `COMPONENTS.md` matches `components.py` | Spec sheet and checks drifting apart |
| S1, S2 | Shell and cover are each one closed solid | Broken booleans, loose bodies, unprintable meshes |
| D1 | Window uncovers the whole active area (+0.2), through the full wall | The first window sat 0.6 mm off (guessed active-area offset) |
| D2 | Window hides the panel's 0.8 mm border | Panel edge showing |
| D3 | Panel fits its pocket (+0.1) | Ribs or posts in the panel's way |
| D4 | Ribbon has a path past the rib to the board slot | Rib gap narrower than the ribbon neck |
| B1 | Board and parts envelope clear of shell and cover | Board hitting posts, the roof or the cover |
| B2.n | Each standoff: solid ring, Ø1.5 to 1.8 pilot, top at the board face | Standoffs not matching `design.py` holes |
| P1.n | Four M3 insert holes at the split, 8 mm deep, with wall | Inserts with nothing to bite |
| P2.n | Cover has a through hole and counterbore over each post | Posts moved without the cover |
| U1 | USB-C plate recess at least plate + 0.2 | Faceplate not sitting flush |
| U2 | USB-C board and port clear behind the plate | Port blocked |
| U3a/b | M2 × 6 pilots open 4.5 mm past the recess | Pilots stopped 0.4 mm short, so the screws bottomed out |
| BT1 | Exactly one rear hole of at least 12.3 (12 mm thread + sideways allowance) | A 3.8 mm tact-switch hole where the 12 mm button goes |
| BT2 | Button bezel sits on flat wall (85% of the ring) | Bezel over grille grooves or a recess |
| BT3 | Nut, body and wires clear of posts, cover, board | Button body into a screw post |
| L1 | Two headlight holes through the front wall, Ø3.3 up to just under the flange | Holes lost in the Muni-style design; 3.1 mm holes printing too small |
| L2.n | Each LED flange has room to seat inside | Flange blocked by a rib or post |
| BA1 | Battery (spec size + 1 mm swell) fits on the cover | No room for the pack |
| W1 | Room between the board and the battery for a mated JST plug plus its wires' bend | Battery pressing on the J3/J2 plugs |
| W2 | Battery lead reaches J3 from the nearer end of the battery, with slack | Lead too short for where the pack sits |
| W3.n | A Ø3 wire bundle routes from each headlight, the button and the USB-C board to its connector (J6, J7, J2), clear of walls and posts; each lead may turn anywhere within its bend allowance | A post or rib across a wire path |
| W4 | Button leads (150 mm) reach J7 with slack | Moving the button too far from J7 |
| In | Color inlays don't overlap the shell or cover | Two materials in one spot (slicer errors) |

Sideways holes (axis flat in the print, like everything in the rear and front
walls) get `sideways_hole_allowance` (0.3 mm) on top of the part size. That's
built into BT1 and L1.

## Not automated: check by hand before the first print

- LED leads: bend room between each headlight and the front screw post.
- Wire runs: headlights to J6, button to J7, USB-C to J1 or J2. Nothing pinched
  by the cover.
- A look at renders of every face, against the previous version, for anything
  lost or moved that no test covers.
- First print: test-fit the real parts. Push a 12 mm bolt or the button through
  its hole, an LED into each headlight, the USB-C plate into its recess, and the
  board onto its standoffs.

When something gets through that a test should have caught, add the test (and a
mutation for it in `qa_selftest.py`) before fixing the design.

## Changing the checker

After editing `qa_check.py` or `components.py`, run:

```bash
python3 qa_selftest.py
```

It breaks `munink_bus.py` one way at a time (headlight holes too small or gone,
a tact-switch button hole, short USB pilots, the old window offset, a post into
the button, a wrong standoff pilot, a small USB recess) and confirms the right
test fails each time, and that the unbroken model passes. A new test needs a
mutation here, or it isn't proven to catch anything.

## Delivery note

With every design handed over, include:

- the `qa_check.py` summary line (for example `68/68 passed`)
- which open questions from `COMPONENTS.md` it depends on
- what changed from the last version, as a list
