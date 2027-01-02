# Notes for Claude

- **Enclosure CAD:** follow `hardware/cad/QA.md`. No CAD output (STEP, STL,
  3MF, zips, renders) goes to the user, a commit, or a printer until
  `hardware/cad/qa_check.py` passes with zero failures. Take every dimension
  from `hardware/cad/components.py`; add missing ones there first.
- **Changing the checker:** run `hardware/cad/qa_selftest.py` after any edit to
  `qa_check.py` or `components.py`.
