# Handoff (23 Dec 2026)

Start here in a new session, then read `PLAN.md` and `program.md`.

## State
- Phase 0 done: evaluator (`eval.sh fast|full`), tests, `codam-play`, CI file.
- Phase 1, round 1 in progress. Merged into `dev`: Verifier, Engine, Content.
  `eval.sh fast` passes there (862,488 setups cleared, balance in band).
- `agent/interface` is NOT merged or gate-tested. It has the phone, mouse and
  touch fixes, the OS desktop, phone layout and sounds. The green screen and
  terminal machine were in progress; look for a `wip:` commit.
- `eval.sh full` has not been run since the content, engine or interface work.

## Next steps
1. Finish the green phosphor screen and the terminal machine (see
   `interface.md`). Ask the user for the reference photo again; it is not in
   the repo. Show them desktop and phone screenshots.
2. Merge `agent/interface` after `eval.sh fast` passes.
3. Verifier: update `tests/web/run.mjs` for the new layout using
   `window.codamState.targets`; default Chrome to `--use-angle=swiftshader`;
   speed up `fast` (about 49s, target 20s); add unit tests for `apply` range
   checks, `loadSave` reset, `applyRun` outcome, `freshSeed`, `lastEvaluation`.
4. Run `eval.sh full`, then audit rounds until 3 in a row are clean.
5. User plays Milestone 1. No other milestones before they say go.

## User decisions
Green screen, not blue. Everything inside the screen of a retro terminal.
Mechanical typing sounds. GitHub Pages, desktop and phone. Commit and push often.

## Open questions for the user
- Add the daily run with a share line, and the "what gave it away" reveal, to
  Milestone 1?
- Licence, and turning on GitHub Pages.

## Toolchain
raylib 5.5 and emsdk 3.1.74 live in `/goinfre/$USER/codam-toolchain`, which is
local to one machine. On another machine, reinstall them and set
`CODAM_TOOLCHAIN`: clone raylib tag 5.5 twice (native: `make
PLATFORM=PLATFORM_DESKTOP`; web: `emmake make PLATFORM=PLATFORM_WEB`), and
install emsdk 3.1.74.
