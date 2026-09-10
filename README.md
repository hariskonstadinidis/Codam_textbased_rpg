# codam :: milestone 1

> You know how everyone jokes that Born2beroot nearly killed them? This makes
> it literal.

An old-school RPG in an ASCII terminal. You are a Codam student. The curriculum
projects are the monsters. Your attacks are debugging commands — `valgrind`,
`gdb`, `strace`. Every project hides two bugs and shows you the symptoms; read
them, hit them with the right command, pass the peer evaluation. Level up
Memory, Runtime or Systems. Clear all three projects before the deadline, or
you get **BLACKHOLED** — with your own intra login on the screen.

**You fight your projects with debugging commands, and your deadline is your
health bar.**

## Build and run

Needs a C++17 compiler and raylib. Nothing else.

```
make          # the game
./codam

make sim      # the headless simulation harness
./codam-sim -n 20000
```

## How you play it

You never type a command — commands are buttons, the terminal is for output.

| key | does |
| --- | --- |
| `1` `2` | aim at a bug |
| `V` `G` `S` | run valgrind / gdb / strace at it |
| `E` | book the evaluation |
| `space` | skip the typewriter |
| `M` | reduce motion (shake, scanlines, typing) |
| `R` `Q` | run it again / quit |

Every command costs one day. So does a failed evaluation. A command that finds
nothing is not a failure — it rules a category out, and the game says so in
plain language underneath the real tool output.

**You do not need to know what valgrind is.** Every symptom is written in
everyday words that match the words on the buttons, every category carries a
text tag and a distinct shape, and a wrong command tells you what it eliminated.
Knowing the tools saves you days; it is never required. That claim is
[measured, not asserted](TUNING.md) — a non-programmer playing carefully clears
the milestone 67% of the time.

## What is where

```
src/core/     the whole game, with no idea a screen exists
  tunables.h    every balance number, in one block
  types.h       flat structs: bugs, projects, skills, encounter state
  content.cpp   the bugs, the projects, the voices, the fake tool output
  engine.cpp    the rules
src/ui/
  cellgrid.*    the one drawing primitive: a grid of glyph + brightness
  app.cpp       eight screens, all built out of CellGrid and nothing else
sim/
  main.cpp      strategies and measurements (see TUNING.md)
  solver.h      exact expectiminimax over the encounter
```

The raylib layer and the simulation harness drive the **same** `Game` class, so
the thing that is measured is the thing that is played.

## Tuning it

Every balance number lives in `src/core/tunables.h`. The harness takes the
interesting ones as flags so you can re-measure before committing to a change:

```
./codam-sim --deadline 12 --telegraphs 0 --bugs 3 --no-lv3
./codam-sim --dump 7          # what seed 7 actually deals
./codam --seed 7 --script '21gsse321gse111gve' --report
```

`--script` replays a run headlessly, which is how the screenshots and the
end-to-end checks are made.

## Where it stands

Honestly judged against twelve traits, with numbers, in
**[TUNING.md](TUNING.md)**. The short version: fairness is verified (a player
who knows every category clears 100% of 20 000 runs), autopilot is punished,
all three commands get used — and the weakest trait is per-turn decision
density.

That trait, and what would actually move it, is the subject of
**[GAME_DESIGN_AUDIT.md](GAME_DESIGN_AUDIT.md)** — a design audit against
Into the Breach, FTL, Mewgenics and Darkest Dungeon, with a measured (not
asserted) verdict on why per-turn decisions are still mostly one dominant
button or an exact coin flip, what was tried, what it actually moved, and
what the real fix would cost.
