# codam :: milestone 1

> You know how everyone jokes that Born2beroot nearly killed them? This makes
> it literal.

An old-school RPG in an ASCII terminal. You are a Codam student. The curriculum
projects are the monsters. Your attacks are debugging commands — `valgrind`,
`gdb`, `strace`. Every project hides two bugs, drawn from a pool of twelve, and shows you the
symptoms; read them, hit them with the right command, pass the peer evaluation. Level up
Memory, Runtime or Systems. Clear all three projects before the deadline, or
you get **BLACKHOLED** — with your own intra login on the screen.

**You fight your projects with debugging commands, and your deadline is your
health bar.**

## Play it without building

Download a page from `play/` and open it in a browser. Each is one file and needs
no internet: `codam-today.html` is the game, `codam-new-combat.html` the separate
version. `make pages` builds them again.

## Build and run

Needs a C++17 compiler and raylib. Nothing else.

```
make          # the game (expects raylib where the linker can find it)
./codam

make sim      # the headless simulation harness
./codam-sim -n 20000

make web RAYLIB_WEB_SRC=/path/to/raylib/src   # browser build, needs emscripten
make web-new RAYLIB_WEB_SRC=...               # the separate version, build/web-new/codam.html
./eval.sh full                                # every release check; see the script header
```

## How you play it

You never type a command — commands are buttons, the terminal is for output.

| key | does |
| --- | --- |
| `1` `2` | aim at a bug |
| `V` `G` `S` | run valgrind / gdb / strace at it |
| `D` | dirty hack, when a bug has one progress to go |
| `C` | "I'm sure", before a command (daily rules only) |
| `E` | book the evaluation |
| `space` | skip the typewriter |
| `M` | reduce motion (shake, scanlines, typing) |
| `G` | the gear locker, before and after a run |
| `R` `Q` | run it again / quit |

Projects is a folder: the milestones are folders in it (only `milestone_1` is in
this version) and its projects are programs. An open project has the whole
monitor; `Esc` puts it away and `T` brings it back.

The game runs full screen. On the web it starts when you power it on; `View` >
`Full screen` turns it off and on (`F11` does too in the native build). An iPhone
or an embedded preview may not allow it, and then the game stays in the page.

Every command costs one day. So does a failed evaluation. A command that finds
nothing is not a failure — it rules a category out, and the game says so in
plain language underneath the real tool output. `valgrind` watches the whole
program, so it also says whether the *other* bug is Memory.

On most projects one bug hides or helps the other, so which one you fix first
matters. With both fixed you can hand the project in for 100/100, or spend days
on a bonus part for 125/125. The first bonus part also earns `make -j`: from then
on the first command in every project costs no day.

Once per project, a bug with one progress to go can be hacked: no day, no bonus
part, and the evaluator may read the code. How often they do is on the evaluate
button before you decide. If they catch it, you lose a day and the bug is back.
Who evaluates and what they will find is settled when the run is dealt, not
rolled when you press the key.

How long a bug takes and whether it spreads are dealt again every run, so the
labels never give its category away. When the numbers on the screen show that a
run can no longer be won, the game says so and `X` ends it. Losing shows what
the bugs were and where the days went.

## Eval Points and gear

Every run pays Eval Points, also the ones that end in the black hole: 3 for a bug
fixed (a hack pays nothing), 10 for a project passed, 5 more at 125/125, 20 for
clearing the milestone and 4 for every day left over. They buy gear that stays:

| gear | costs | does |
| --- | --- | --- |
| Cluster Coffee Mug | 30 | 2 more days |
| Rubber Duck | 50 | rules out one wrong type on bug 1 of every project |
| Noise-Cancelling Headphones | 70 | a spreading bug grows by 1 at most, not 2 |
| Custom `.zshrc` Aliases | 100 | a second skill starts at Lv2 |
| Second Monitor | 130 | the first wrong command in each project costs no day |
| Sanitizer Toolkit | 180 | every hit does 1 more progress |

The locker opens with `G` before a run and after one, not during. Buying puts a
piece on; it can be taken off again for a harder run. Gear never changes what a
run deals, only what you bring to it. Points and gear are kept per login. The
separate version below has neither.

## The daily rules

A switch in the settings (`7`), off at first, or `./codam --daily`. The same game
with two more things to weigh, a bug that needs 1 more progress, and 10 days:

- **Every day one command does 1 more.** Which one is on the screen before you
  choose, and settled when the run is dealt. Nobody knows tomorrow's.
- **Know what a bug is before its first hit, and that hit does 1 more.** If its
  type is on the screen that happens by itself. If it is not, but you are sure,
  press `C` and then the command. If you are wrong the bug needs 1 more.

The switch counts from the next run on. These runs have a record and gear of their
own. Why, and what it measures: iteration 20 in [TUNING.md](TUNING.md).

## Who it is for

**You do not need to know what valgrind is.** Half of the symptoms are written in
everyday words that match the words on the buttons; the other half are technical
or honestly ambiguous. Every category carries a text tag and a distinct shape,
and a wrong command tells you what it eliminated. Knowing the tools saves you
days; it is never required. That claim is [measured in simulation](TUNING.md): a
modelled player who reads only the everyday symptoms, and plays the rest
optimally, clears the milestone 72% of the time without any gear. It has not been tested on
people.

## The separate version: new combat

`make web-new`, or `./codam --new-combat`, is the same game with other rules for
the bugs, to play next to this one. It keeps its own record.

- Two commands make a day, and you have 11 commands in all.
- The right command does 2 work of the 4 a bug needs. A wrong one does none and
  rules its kind out.
- Every bug says what it will do tonight: grow, steal a command, shield the other
  bug or undo work on it. If it still stands when night falls, it does it.
- Each command does something else too, once a day. `valgrind` takes a shield or
  a growth off, `gdb` holds its bug for the night, `strace` names every bug, or
  reaches the other bug if its own is already named.
- At Lv2 a command does 3 work and its extra reaches further.

Why it is built this way, and what it measures: iteration 18 in
[TUNING.md](TUNING.md).

## What is where

```
src/core/     the whole game, with no idea a screen exists
  tunables.h    every balance number, in one block
  types.h       flat structs: bugs, projects, skills, encounter state
  content.cpp   the bugs, the projects, the voices, the fake tool output
  engine.cpp    the rules
  daily.*       the daily rules, and their best possible run
  combat.*      the rules of the new combat; engine_combat.cpp puts them on screen
src/ui/
  cellgrid.*    the one drawing primitive: a grid of glyph + brightness
  sound.h       plays real recordings: keyboard, mouse, lock, switch
  app.cpp       eight screens, all built out of CellGrid and nothing else
sim/
  main.cpp      strategies and measurements (see TUNING.md)
  solver.h      exact expectiminimax over the encounter
  duel.h        the same for the new combat, over its own rules
```

The raylib layer and the simulation harness drive the **same** `Game` class, so
the thing that is measured is the thing that is played.

## Tuning it

Every balance number lives in `src/core/tunables.h`. The harness takes the
interesting ones as flags so you can re-measure before committing to a change:

```
./codam-sim --deadline 12 --telegraphs 0 --bugs 3 --no-lv3 --no-hints
./codam-sim --gear 0x07       # with the first three pieces of gear; --gear-curve for all,
                               # --gear-career for how many runs it takes to buy them
./codam-sim --daily           # the daily rules; --call-pay, --call-cost, --extra-health, --no-calls, --no-boost
./codam-sim --dump 7          # what seed 7 actually deals
./codam --seed 7 --script '21gsse321gse111gve' --report
```

`--script` drives the game from a string of key presses. It opens a window like a
normal launch; add `--frames N` to make it exit by itself.

## Where it stands

Honestly judged against twelve traits, with numbers, in
**[TUNING.md](TUNING.md)**. The short version: fairness is verified (a player
who knows every category can clear every run the game deals: all 784 080
different setups are checked, and one that needs more than 11 days is dealt
again), autopilot is punished,
all three commands get used — and the weakest trait is per-turn decision
density.

That trait, and what would actually move it, is the subject of
**[GAME_DESIGN_AUDIT.md](GAME_DESIGN_AUDIT.md)** — a design audit against
Into the Breach, FTL, Mewgenics and Darkest Dungeon, with a measured (not
asserted) verdict on why per-turn decisions are still mostly one dominant
button or an exact coin flip, what was tried, what it actually moved, and
what the real fix would cost.
