# Verifier agent
Owns: `sim/`, `tests/`, `eval.sh`, `.github/`, `results.tsv` header.
Never fixes game code: report failures with steps to reproduce.
Build first, before anyone else starts:
- `eval.sh fast`: build, unit tests, sim n=2000. Under 20s.
- `eval.sh full`: every M1 gate row, one PASS/FAIL line each, non-zero exit on
  any failure, independent parts in parallel. About a minute.
- `codam-sim --jobs N` with output identical to `--jobs 1`.
- `codam-play`: text client showing only what a player can see, one action per
  invocation or from stdin, replayable by seed. No hidden bug categories.
- `tests/web/`: headless Chrome via Node's built-in WebSocket, no npm packages.
Rows that cannot be automated (blind playtest, stability) print as MANUAL.
