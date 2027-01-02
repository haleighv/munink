#!/usr/bin/env python3
"""
Self-test for qa_check.py: break munink_bus.py one way at a time and make
sure the matching test fails. Run it after changing qa_check.py or
components.py; a check that can't fail protects nothing.

Usage: qa_selftest.py [path/to/munink_bus.py] [--only "name substring"]
"""
import os
import re
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qa_check as Q  # noqa: E402

# (name, regex on munink_bus.py, replacement, test IDs that must fail)
MUTATIONS = [
    ("baseline", None, None, []),
    ("headlight holes too small", r"^HEADLIGHT_D = .*$", "HEADLIGHT_D = 3.1", ["L1"]),
    ("headlight holes missing", r"^HEADLIGHTS = .*$", "HEADLIGHTS = []", ["L1"]),
    ("button hole tact-switch size", r"^BTN_HOLE_D = .*$", "BTN_HOLE_D = 3.8", ["BT1"]),
    ("USB pilots stop short", r"^USB_HOLE_DEPTH = .*$", "USB_HOLE_DEPTH = 4.0", ["U3a", "U3b"]),
    ("window shifted (old AA offset)", r"^AA_OFF_X = .*$", "AA_OFF_X = 3.6", ["D1"]),
    ("post moved into the button", r"^POSTS = .*$", "POSTS = [(10, 16), (20, 47), (128, 30), (128, 49)]", ["BT3"]),
    ("standoff pilot too big", r"^STANDOFF_D, STANDOFF_PILOT, STANDOFF_PILOT_DEPTH = .*$",
     "STANDOFF_D, STANDOFF_PILOT, STANDOFF_PILOT_DEPTH = 4.5, 2.2, 3.0", ["B2.1"]),
    ("USB recess too small", r"^USB_RECESS = .*$", "USB_RECESS = (20.0, 7.2, 1.6)", ["U1"]),
    ("headlight wall too thick for the holder", r"^HEADLIGHT_WALL, HEADLIGHT_CBORE_D = .*$",
     "HEADLIGHT_WALL, HEADLIGHT_CBORE_D = 2.0, 9.5", ["L2.1", "L2.2"]),
    ("front post into the headlight holders", r"^POSTS = .*$",
     "POSTS = [(10, 16), (20, 47), (128, 24), (128, 49)]", ["L3.1", "L3.2"]),
    ("post over the button's connector", r"^POSTS = .*$",
     "POSTS = [(20, 16), (20, 47), (128, 24), (104.6, 47)]", ["W3.3"]),
]


def build(src, pat, rep):
    text = open(src).read()
    if pat:
        text, n = re.subn(pat, rep, text, count=1, flags=re.M)
        assert n == 1, f"pattern not found: {pat}"
    text = text.replace('if __name__ == "__main__":', "if False:")
    ns = {"__file__": src}
    exec(compile(text, src, "exec"), ns)
    d = tempfile.mkdtemp()
    import cadquery as cq
    paths = []
    for part in ("shell", "cover"):
        p = os.path.join(d, f"{part}.step")
        cq.exporters.export(ns[part], p)
        paths.append(p)
    return paths


def main():
    args = sys.argv[1:]
    only = None
    if "--only" in args:
        i = args.index("--only")
        only = args[i + 1]
        del args[i:i + 2]
    src = args[0] if args else os.path.join(HERE, "munink_bus.py")
    bad = 0
    for name, pat, rep, must_fail in MUTATIONS:
        if only and only not in name:
            continue
        s, c = build(src, pat, rep)
        r = Q.Report()
        frame, shell, cover = Q.detect(Q.load(s), Q.load(c))
        if frame is None:
            failed = {"F0"}
        else:
            Q.run(shell, cover, [], r)
            failed = {row[0] for row in r.rows if not row[2]}
        if not must_fail:
            ok = not failed
        else:
            ok = all(t in failed for t in must_fail)
        bad += not ok
        print(f"{'ok  ' if ok else 'MISS'}  {name:<32} failed: {', '.join(sorted(failed)) or 'none'}"
              f"  (expected: {', '.join(must_fail) or 'none'})")
    print("\nself-test", "passed" if not bad else f"FAILED ({bad})")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
