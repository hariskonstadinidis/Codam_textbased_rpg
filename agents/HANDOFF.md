# Handoff (23 Dec 2026)

Start here in a new session, then read `PLAN.md` and `program.md`.

## State
- Phase 0 done: evaluator (`eval.sh fast|full`), tests, `codam-play`, CI file.
- Phase 1, round 1 in progress. Merged into `dev`: Verifier, Engine, Content.
  `eval.sh fast` passes there (862,488 setups cleared, balance in band).
- Interface merged too: green screen inside the terminal machine, OS desktop,
  phone layout, mouse and touch, synthesised sounds.
- NOT done: `eval.sh full` on the merged result. The browser suite last ran on
  an older build (98541ef): 13 of 15, the 2 failures being mouse tests that
  click the old layout.

## Next steps
1. Verifier: update `tests/web/run.mjs` for the new layout using
   `window.codamState.targets`, drop the old 104x36 grid assumptions, default
   Chrome to `--use-angle=swiftshader` (it hangs otherwise on this machine),
   speed up `fast` (about 49s, target 20s), and add unit tests for `apply`
   range checks, `loadSave` reset, `applyRun` outcome, `freshSeed` and
   `lastEvaluation`.
2. Native `--script` replays do not exit, even with `--frames`; cause unknown.
   They open a real window, so always run them with a timeout.
3. Look at settings, readme and blackhole in the green build at both sizes;
   check phone login typing, landscape phones, and listen to the sounds.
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
