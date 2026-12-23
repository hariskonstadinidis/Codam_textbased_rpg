# Codam RPG: prove Milestone 1, then build every milestone

## Context

The game is a deduction roguelite in a fake terminal. You pick a project, read two bug symptoms, and spend days running `valgrind`/`gdb`/`strace` until both bugs are fixed. Then you pass the evaluation and upgrade a skill. Clear all three projects within 12 days or you are BLACKHOLED.

The core is good: a pure C++ engine (`src/core`), a raylib UI (`src/ui/app.cpp`) and a simulation harness (`sim/`) all share one `Game` class. The shipping layer is not ready. There are no tests, CI, audio or web saves, and phones can't play it.

**Decided by the user**
- Deploy to GitHub Pages; desktop and phone must both work.
- Build all milestones, but only after Milestone 1 (M1) has been tested repeatedly and proven ready.
- Run as one session that launches 4 subagents.

**"Karpathy style" here means** his autoresearch loop: a short `program.md` per agent, a frozen evaluator, one change per experiment, keep or revert on the number, and a log of everything. Start simple, look at the real thing before theorising, and never trust an unmeasured claim. `TUNING.md` already works this way.

## What I found (M1 backlog)

Baseline re-run at n=20,000, matching the docs: lay 42.6, lay-expert 67.6, coder 76.9, coder-expert 95.3, perfect 100.0. It takes 50s on one core. "Seen" means observed in headless Chrome using the existing `build/web/codam.html`; "code" means read in the source.

| Pri | Problem | Where | Basis |
|---|---|---|---|
| P0 | Phone: canvas is cropped, symptoms are off-screen | `web/shell.html` (no viewport meta) | seen |
| P0 | Touch pad has no `3`, so the third upgrade can't be picked; no mouse input, though the README calls commands "buttons" | `shell.html` `PAD`, `app.cpp:831` | seen / code |
| P0 | Web records vanish on reload | `save.cpp` writes to in-memory files | seen |
| P0 | Every fresh session deals the same run | `app.cpp:104` `seed = 1` | seen |
| P1 | Page imitates a codam.nl login and asks for a password. Nothing is sent, but a public page must say it is a fan game and not to type a real one | `app.cpp:440` | seen |
| P1 | The evaluation, the climax of each project, is never shown when you pass: the phase changes at once and the next screens draw no log | `engine.cpp:449`, `drawUpgrade`, `drawSummary` | seen |
| P1 | "Personal best beaten" can never appear: the save updates before the summary draws | `app.cpp:714`, `1016` | code |
| P1 | A new login inherits the `student` record, because `loadSave` never resets it | `app.cpp:884`, `1102` | code |
| P1 | Short key taps are lost when frames are slow | `gatherKeys` | seen |
| P2 | Upgrade screen calls ft_printf "an even mix"; the select screen shows it leans Runtime (3 of 6) | `app.cpp:630` | seen |
| P2 | Bezel says "11 days" (it is 12); `Q` does nothing on web; the page loads Google Fonts despite the "no external requests" claim; a failed get_next_line evaluation names a bug you may not have | `shell.html`, `app.cpp:1105`, `content.cpp:441` | seen / code |
| Gap | No audio, tests, CI or LICENSE. Stacking to Lv3 loses by 4.4–5.9 points, so it is a trap option | `TUNING.md` iteration 10 | docs |

**Do not chase** the 0% `DECISION` metric. Iterations 6–8 showed it reflects honest uncertainty, not a flaw.

## The team

The main session orchestrates: it triages, merges, runs the full gate and keeps the log. It writes no features. Agents run in worktrees, each on a branch cut from `dev`, and **only edit files they own**.

| Agent | Owns | Job |
|---|---|---|
| 1. Engine | `src/core/` except `content.cpp` | Rules, saves, milestone plumbing |
| 2. Verifier | `sim/`, `tests/`, `eval.sh`, `.github/` | Tests, proofs, browser runs, CI. Never fixes game code; reports it |
| 3. Interface | `src/ui/`, `web/`, `tools/` | Mouse, touch, mobile, audio, evaluation scene |
| 4. Content | `content.cpp`, `README.md`, `TUNING.md` | Bugs, voices, copy, blind playtests |

A change to a shared interface (`types.h`, `engine.h`, `content.h`) goes through the orchestrator, who lands it on `dev` before anyone builds on it.

**Experiment loop (every agent):** write the prediction → make one change → run `./eval.sh fast` → keep or revert → add a row to `results.tsv` (`commit, agent, hypothesis, predicted, measured, kept?`). Failed experiments are logged too.

## Phase 0: foundation (orchestrator, before launching agents)

1. Create `dev` from the current branch. Install raylib 5.5 and a pinned emsdk in `/goinfre/$USER` (home has only 2.1 GB free).
2. Reproduce the web build from source and confirm it plays.
3. Write `agents/program.md` (shared rules, loop, gate) and one short program file per agent.
4. Have the Verifier build the evaluator first; the other three start once it is merged:
   - **`eval.sh fast`**: build, unit tests, sim at n=2,000. Target under 20s.
   - **`eval.sh full`**: everything in the M1 gate, independent parts run in parallel. Target about a minute, excluding the web build.
   - **Threaded sim** (`--jobs N`), with results identical to the single-thread run.
   - **`codam-play`**: text version showing only what a player can see, so agents can playtest blind.
   - **`tests/web/`**: headless Chrome driver using Node's built-in WebSocket, no npm packages.

The machine has 4 cores: agents use `--jobs 1`; only the orchestrator runs the full gate, while the agents are idle.

## Phase 1: Milestone 1, tested until proven

Repeat this round:

1. **Audit (4 in parallel, read-only, fresh agents each round).** Rules and fairness; browser on desktop and phone; first-time player using only `codam-play`; code and saves. Each finding needs steps to reproduce.
2. **Triage.** The orchestrator reproduces each finding, ranks it P0–P2 and assigns it to the owner.
3. **Fix (4 in parallel).** Every bug fix comes with a test that failed before it.
4. **Merge one branch at a time**, with `eval.sh fast` after each, then `eval.sh full`.

Round 1 starts from the backlog above. It also covers audio (generated in code, with mute), the evaluation scene, doubling the bug pool from 18 to about 36, and one measured Lv3 experiment.

### M1 gate (all required)

| Check | Pass |
|---|---|
| Fairness **proof** | Perfect play clears all 10,125 M1 setups (15³ boards × 3 starting skills), enumerated rather than sampled. The count grows with the bug pool; if it gets too large, prove each project's boards and sample the combinations |
| Balance, n=20,000 | lay-expert 60–75%, coder-expert 90–97%, stubborn and one-note ≤1%, every tool ≥20% of use |
| Holds on unseen seeds | Same bands on a seed range never used for tuning |
| Engine | Unit tests plus 100,000 random-action runs under ASan/UBSan: no crash, hang or illegal state |
| Browser | Full win and full loss played on 1366×768 desktop and 390×844 phone, by keyboard, mouse and touch. No cropping, console errors or external requests |
| Persistence | Record survives reload; two logins stay separate; fresh sessions differ |
| Blind playtest | 5 fresh agents finish a run without outside help and can explain why they won or lost |
| Stability | **3 rounds in a row** with every check green and no new P0 or P1 |

If the gate is not met after 8 rounds, stop and report what is blocking it. Never loosen the gate to pass.

**Human checkpoint:** deploy M1 to Pages and have the user play it. Agent playtests don't replace a person, and `TUNING.md` notes that no human has tested clarity. **Phase 2 starts only when the user says go.**

## Phase 2: all milestones, one at a time

**Structure.** Each milestone is its own run with its own deadline and skills. Clearing one unlocks the next. Unlocks give access, never power, which keeps the rule in `save.h` and lets each milestone be proven on its own.

**Plumbing first (Engine).** Add a `MilestoneDefinition` (projects, deadline, special rule) to replace `milestone1ProjectCount()`, which is used across the engine and the sim. `drawn_[8][4]` in `engine.h` is indexed by global project number, so it would overflow past 8 projects; index it by position in the milestone. M1 results must stay identical.

| Milestone | Projects (user confirms against the current Codam curriculum) | One new idea |
|---|---|---|
| 2 | Born2beroot, push_swap, pipex | Some tools don't work on some projects |
| 3 | philosophers, minishell, FdF | Bugs that only show up some of the time |
| 4 | cub3D, NetPractice, C++ 00–04 | Two bugs that affect each other |
| 5 | webserv, Inception, C++ 05–09 | An evaluator with a visible demand |
| 6 | ft_transcendence | Finale combining the earlier ideas |

- Born2beroot needs design work. All 3 of its bugs are Systems and only `strace` works on it, so it currently has no decision to make.
- New ideas are hypotheses: each is prototyped in the sim and dropped if it adds no measured value. None may add dice rolls after the player commits, because fairness is the game's best trait.
- Each milestone goes through the Phase 1 rounds and its own version of the gate before the next begins. Earlier milestones are re-run every time.

## Phase 3: deploy

- `ci.yml` runs the gate on every push, with independent jobs in parallel. `pages.yml` publishes only when CI is green.
- Before release: load size and time checked, fan-game disclaimer, LICENSE chosen by the user, README with link and screenshots, tagged version, and a tested rollback to the previous build.
- **Needs the user:** permission to push, turning on Pages in the repo settings, and choosing the default branch (currently `claude/loop-b8ykag`).

## Critical files

- `src/core/engine.cpp`, `engine.h`, `types.h`, `tunables.h`, `content.cpp`, `save.cpp`
- `src/ui/app.cpp`, `web/shell.html`, `tools/bundle_web.py`, `Makefile`
- `sim/main.cpp`, `sim/solver.h`
- New: `agents/*.md`, `eval.sh`, `results.tsv`, `tests/`, `.github/workflows/`

**Reuse:** `Game::bestLine` and `idealDaysFor` for the fairness proof; `EncounterSolver` and the existing strategies for balance; `--seed`, `--script` and `--report` for replays; `CellGrid` for all drawing.

## Verification

1. `./eval.sh full` prints one PASS/FAIL line per gate row and exits non-zero on any failure.
2. Break a rule on purpose (for example, deadline 9) and confirm the gate fails, so we know it can.
3. After deploying, run the browser tests against the live URL, then open it on a real phone.
4. `results.tsv` and `TUNING.md` show what was tried, kept and reverted.

## Addition (user request): the whole game is an old PC

Part of Milestone 1, so it is covered by the gate. Researched design decisions are in `agents/interface.md`.

- **The machine:** a chunky retro terminal inspired by the Severance computers, drawn around the screen. Original art, no Lumon names or logos.
- **The screen:** an OS desktop. Everything you can do is a program: intra (projects, deadline), terminal (encounters), mail (milestone briefing), evaluation, skills, records, settings, readme (controls and fan-project disclaimer).
- **Sound:** mechanical keyboard clicks while text types, varied so they don't grate, with mute and volume. Reduced motion stays.
- **Phone:** one program full screen at a time, and the machine's frame shrinks away.
- **Order:** OS shell and window drawing on `CellGrid`, then move the existing screens into programs, then art and sound. Keyboard shortcuts keep working.
- **Gate additions:** every program reachable by keyboard, mouse and touch; text stays readable on the phone; sound starts only after a user action and mute persists.

**User feedback:** screen text is green phosphor, not blue. The machine follows the user's reference photo (white shell, teal face, two-tone keys, trackball), with a larger, roughly 4:3 screen and the entire game inside it.
