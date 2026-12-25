# Handoff (23 Dec 2026)

Start here in a new session, then read `PLAN.md` and `program.md`.

## State
- Phase 0 done: evaluator (`eval.sh fast|full`), tests, `codam-play`.
- Phase 1, round 1 in progress. Merged into `dev`: Verifier, Engine, Content.
  `eval.sh fast` passes there (862,488 setups cleared, balance in band).
- Interface merged too: green screen inside the terminal machine, OS desktop,
  phone layout, mouse and touch, synthesised sounds.
- Visual pass done: the machine is a render (`tools/machine.py`, `make machine`)
  matched to the user's reference images, the desk grid is 93x25, and the
  drawn keyboard follows real keys and clicks.
- `eval.sh full` passes on this build except the manual rows; the browser suite
  is 16 of 16, mouse runs included (a lost-click bug was behind the 2 failures).

- Gameplay round (TUNING.md, iterations 13-14): need and spread are dealt per
  run, valgrind hints at the other bug, 11 days, lost runs can be ended with X,
  and the blackhole screen shows the bugs. The game runs full screen.

- Iteration 16: linked bugs, an optional bonus part (125/125, earns make -j) and
  symptoms that match the project's advertised mix.
- Iteration 17: the dirty hack (`D`). The overhaul plan's combat was modelled and
  not built as written: it misses its own pass mark. With three numbers changed it
  passes in the model (TUNING.md).
- Iteration 18: that combat is built, as a separate version (`make web-new`,
  `--new-combat` on the game, the sim and codam-play). It passes the plan's M1
  gate. Today's game is unchanged and stays the default until the user picks one.

- Iteration 19: Eval Points and six pieces of permanent gear (`G`, `--gear MASK`
  on the game and the sim), in today's game only. Runs are dealt without the
  gear. `play/` holds both pages; `make pages` rebuilds them.
- Iteration 20: the daily rules (`dailyConfig()`, settings row 7, `--daily` on the
  game, the sim, codam-play and solve): one command does 1 more each day, and a bug
  can be called with `C`. Off by default, own record (`daily-` prefix), own planner
  (`daily.*`) and proof (`tests/daily.cpp`). The user still has to choose.

## Next steps
1. Verifier: update `tests/web/run.mjs` for the new layout using
   `window.codamState.targets`, drop the old 104x36 grid assumptions, default
   Chrome to `--use-angle=swiftshader` (it hangs otherwise on this machine),
   speed up `fast` (about 49s, target 20s), and add unit tests for `apply`
   range checks, `loadSave` reset, `applyRun` outcome, `freshSeed` and
   `lastEvaluation`.
2. Native `--script --frames` replays exit under Xvfb (30 and 200 frames); the
   old hang has not come back.
3. Look at settings, readme and blackhole in the green build at both sizes;
   check phone login typing, landscape phones, and listen to the sounds.
4. Run `eval.sh full`, then audit rounds until 3 in a row are clean.
5. User plays Milestone 1. No other milestones before they say go.

## User decisions
Look: as close as possible to the second reference image, keycaps included.
Pressed keys move on the drawn keyboard. Green screen, not blue. Everything inside the screen of a retro terminal.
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
