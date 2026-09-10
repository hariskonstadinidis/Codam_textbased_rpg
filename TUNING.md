# TUNING.md — the build/play/judge/improve log

Every number in this file comes out of `./codam-sim`, not out of an argument.
Reproduce with `make sim && ./codam-sim -n 20000`.

The harness plays the same `Game` class the raylib build plays. There is no
second implementation of the rules, so the two cannot disagree — and a scripted
UI run (`--script`) reaches the same day count as the harness for the same seed.

## The strategies, and why they are these strategies

Two axes, deliberately, because the brief asks two different questions.
*Knowledge*: can the player read a technical symptom? *Care*: do they plan the
order, or press the strongest button?

| | plays greedily | plays optimally |
| --- | --- | --- |
| reads plain symptoms only | `lay` | `lay-expert` |
| reads every symptom | `coder` | `coder-expert` |

`lay` vs `coder` measures whether programming knowledge is a **gate**.
`greedy` vs `expert` measures whether **thinking** is rewarded.
Plus `random`, `stubborn` (never changes command after a miss), `one-note`
(always its single strongest tool) as degenerate baselines, and `perfect`
(knows every category) as the fairness check.

`lay-expert` and `coder-expert` play the encounter with an exact
expectiminimax solver (`sim/solver.h`) over belief states, so "optimal" means
optimal, not "a good heuristic".

---

## Iteration 1 — first playable, deadline 9, no telegraphs

    random  0.1%   eliminator  3.7%   informed 58.3%   perfect 100.0%

**Two failures, both serious.**

1. **`eliminator` won 3.7%.** That strategy was meant to model a
   non-programmer playing carefully. It essentially always blackholed, which
   means programming knowledge was a **gate**, not a soft advantage — a direct
   violation of the pitch.
2. **Genuine choices: 0.0% of turns.** Every turn was either one dominant
   button or a symmetric coin flip.

---

## Iteration 2 — readability tiers (a writing fix, not a systems fix)

The `eliminator` model assumed the player reads *nothing*. That is not a
non-programmer, that is a blind player. A person who reads "hands back less
memory than it borrowed" and sees a button marked **Check memory** will press
it. But the game only deserves that credit if the symptoms actually do map onto
the labels — so it had to be earned in the writing.

Introduced `Readability` on every bug, and rewrote every symptom against it:

- `READ_PLAIN` (9 of 18) — names its domain in everyday words, using the same
  vocabulary as the button. Costs nobody a day.
- `READ_TECHNICAL` (3 of 18) — a programmer maps it on sight; everyone else
  pays a day. **This is the only place the soft advantage lives.**
- `READ_AMBIGUOUS` (6 of 18) — honestly fits two categories. Costs everyone.

The tool labels were rewritten as one vocabulary set with the symptoms:
memory/space → `valgrind`, the code/the answer → `gdb`, the machine/files →
`strace`. ("Trace execution" became "Step through the code" for this reason.)

| | before | after |
| --- | --- | --- |
| eliminator | 3.7% | **30.6%** |
| informed | 58.3% | **73.1%** |

**Kept.** Fixed the fairness problem. Did nothing for decision depth (still
0.0% genuine turns), which was the correct outcome to expect — it was never
aimed at that.

---

## Iteration 3 — a better instrument, and a corrected diagnosis

The "genuine choice" metric was one-ply greedy expected-progress. It called
every turn obvious, which said more about the metric than the game. Replaced it
with the exact solver, measuring **regret**: how many days the best button
saves over the next-best.

Result: **mean margin 1.00 days, 100% "obvious"** — and then a bug in the
metric itself surfaced. When several buttons tie at the optimum I was measuring
against the next *distinct* value instead of recognising the tie. Corrected:

    turns: ~60% one dominant button   ~40% exactly interchangeable   ~0% close

**This is the honest diagnosis, and it is structural.** The encounter was
*order-invariant*: days are fungible, there is no clock inside an encounter, so
it never mattered which bug you advanced first. Every turn collapsed to "use
your best tool". Worse, `optimal` beat `informed` by only **4 points** — there
was almost no room for skill inside an encounter.

---

## Iteration 4 — telegraphs

§14 q5 says to build the game without telegraphs first and then try adding
them. Built without; it was a quiz; added them.

Rule: a bug marked `escalates` needs **one more unit of progress** at the end
of any turn spent elsewhere, capped at +2. 6 of 18 bugs escalate, 2 per
project, so **60% of boards** carry a sequencing decision. The telegraph is
shown on the panel before it fires, so nothing is hidden.

The effect on the value of playing carefully (`expert` minus `greedy`):

| deadline | telegraphs | care is worth (lay) | care is worth (coder) |
| --- | --- | --- | --- |
| 11 | **on** | **+27.5** | **+20.2** |
| 11 | off | +7.7 | +2.3 |

Telegraphs roughly **quadruple** the value of thinking, while leaving the
knowledge gap essentially unchanged — they deepen the game *without* making it
less accessible. **Kept.**

They also broke fairness at the old budget (`perfect` fell to 99.5%), which
forced the next change.

---

## Iteration 5 — the deadline (answering §14 q1)

§14 q1 asks whether 9 days is right given a floor around 5–6. **It is not.**
The measured floor is 6 and the perfect line averages 7.2, so 9 left barely two
days of slack — and with telegraphs some boards became unwinnable even played
perfectly.

    deadline  9 : perfect  99.5%   <- unfair, rejected outright
    deadline 10 : lay-expert 53.2%  coder-expert 89.4%  perfect 100%
    deadline 11 : lay-expert 69.9%  coder-expert 96.0%  perfect 100%
    deadline 12 : lay-expert 82.8%  coder-expert 98.5%  perfect 100%

**Set to 11.** 12 lets a careless programmer coast; 10 puts a careful
non-programmer under 55%, which fails "a non-programmer must be able to play it
well".

---

## Iteration 6 — bug stakes vary, and an honest negative result

Full analysis in **[GAME_DESIGN_AUDIT.md](GAME_DESIGN_AUDIT.md)**, done against
Into the Breach, FTL, Mewgenics and Darkest Dungeon rather than against this
game's own spec. Short version here because it changes the baseline below.

Three bugs (`libft_strlcpy_overrun`, `gnl_read_return`, `printf_null_string`)
were given `baseNeed = 3` instead of the milestone default of 2 — one per
project, one per category, all non-escalating. The point was trait 1 in the
audit: two co-present bugs should not be interchangeable in *shape*, only one
of them should be a race (escalates, cheap once found) and the other a slog
(static, expensive), so "which first" stops being symmetric as often.

It measurably is not symmetric as often in the *day-cost* sense (a slog bug
paired with a racing one is no longer a coin flip on average days spent). It
did **not** move the `turns obvious/tie/DECISION` split at all —
`perfect` is 58.2% obvious / 41.8% tie / **0.0% close**, statistically
identical to before. The reason: with 2 bugs and 3 categories, an
expectiminimax margin between two genuinely different actions is almost
always exactly one whole day (both options are integer-day plans that differ
by a full turn) or exactly zero (the prior is symmetric and neither action
teaches or costs anything different). A margin strictly between "tied" and
"a full day apart" needs a probability mix fine enough to land there, and a
2-bug/3-category board rarely produces one. Varying how much progress a bug
needs does not add that fineness — it shifts which whole-day plan wins, not
how close the second-best plan is.

**Kept anyway** — it is free content variety, it makes escalation-timing
choices carry real day-cost weight instead of a fixed +1-capped-at-2 that
never differentiates, and it does not touch fairness once the deadline is
retuned (below). But it must not be reported as having fixed the
`DECISION` metric, because it measurably did not. That's the honest result,
not the hoped-for one.

**Deadline raised 11 → 12** to hold fairness: `perfect` fell to 99.9% at 11
once three bugs got more expensive, and `lay`/`coder` dropped ~12–15 points
each. At 12, `perfect` is back to 100.0% and every other strategy lands
within ~2 points of its old value (see the retuned baseline below) — a clean
compensation, not a coincidence: three bugs each ~1/3 of one project's pool
picked up +1 progress, which averages out to just under one extra day of
expected cost per run.

The real fix for `DECISION` — the audit's conclusion — needs a bigger board
(3 bugs, not 2), which needs the exact solver in `sim/solver.h` rearchitected
from a 2-bug state `(r0,r1,e0,e1,m0,m1)` to a 3-bug one. That is not a data
change: `--bugs 3` was tried against the *current* solver and collapsed every
solver-driven strategy (`lay-expert`, `coder-expert`, `perfect`) to
~0% win rate, because the solver silently only ever plans for bugs 0 and 1 —
it does not know bug 2 exists. Logged as the top remaining opportunity, not
attempted this pass; see the audit for the cost/risk reasoning.

---

## Current baseline — deadline 12, telegraphs on, cap 2, bug stakes vary (n = 20 000)

| strategy | win | avg days | floor | over perfect | repeats button |
| --- | --- | --- | --- | --- | --- |
| random | 0.0% | 11.00 | 9 | +4.25 | 16.7% |
| stubborn | 0.1% | 10.00 | 7 | +1.85 | 87.6% |
| one-note | 0.0% | 9.00 | 9 | +1.00 | 87.9% |
| lay | 44.3% | 10.61 | 6 | +2.92 | 32.7% |
| lay-expert | 67.2% | 10.21 | 6 | +2.38 | 23.1% |
| coder | 77.8% | 10.23 | 6 | +2.26 | 35.2% |
| coder-expert | 95.0% | 9.63 | 6 | +1.55 | 28.5% |
| **perfect** | **100.0%** | 8.16 | 6 | +0.00 | 26.5% |

- **Fairness holds**: `perfect` clears 100.0% of 20 000 runs.
- **Autopilot is punished**: `one-note` and `stubborn` both ≈0%, and both
  repeat the same button ~88% of the time. Real strategies repeat 23–35%, so
  the repetition trap named in §4 is avoided.
- **No dead button**: valgrind 38–40% / gdb 32–38% / strace 24–28% across
  strategies. `strace` is still the least used and is worth watching.
- **Day spread is wide, not a spike**: winners finish anywhere from day 6 to
  day 12; the perfect line itself varies d6 4% / d7 23% / d8 38% / d9 27% /
  d10 8%.
- **The choices the game offers actually matter**: the upgrade changes the
  optimal line in **100%** of runs, project order in **40%** — unchanged by
  iteration 6, because bug stakes vary within a board, not between projects.
- **`turns obvious/tie/DECISION` is unchanged**: 58.2% / 41.8% / 0.0% for
  `perfect`, same as the deadline-11 baseline before this iteration. See
  above — this is the honest, measured non-result.

---

## Judging this build, 1–5, harshly (§12 step 3)

| # | trait | score | why |
| --- | --- | --- | --- |
| 1 | Meaningful decisions | **3** | Measured: ~58% of turns have one dominant button, ~42% are exact ties, 0.0% are close. Real decisions are at the run level (upgrade 100%, order 40%) and in sequencing escalating bugs. Iteration 6 tried to move this from inside the 2-bug board and, honestly measured, did not — see [GAME_DESIGN_AUDIT.md](GAME_DESIGN_AUDIT.md). **Still lowest.** |
| 2 | Clarity | 4 | Symptoms and buttons share one vocabulary; eliminations are stated in plain language under the authentic output; candidate sets and telegraphs are on the panel. Untested on an actual human. |
| 3 | Feedback | 4 | Real tool output, typewriter, screen shake, stepped bars, per-project voices. No audio yet. |
| 4 | Tension | 3 | The bar goes amber in the last two days and the blackhole screen lands. But I have not verified that the last day *feels* different from the first. |
| 5 | Progression | 4 | The upgrade screen states the arithmetic ("1 progress per day → 2"), and the choice changes the optimal line in 100% of runs. |
| 6 | Fairness | **5** | 100.0% for `perfect` over 20 000 runs, measured, and the 9-day budget was rejected precisely because it broke this. |
| 7 | Variety | 3 | 18 bugs, 15 board combinations per project, perfect line spread d6–d10. But run 5 will start repeating symptom lines. §14 q6 is unanswered. |
| 8 | Readability | 4 | The board reads in about two seconds (verified against a screenshot, not asserted). |
| 9 | Theme | 4 | Real valgrind/gdb/strace output, intra login, the −42 gag, the Pace deadline, distinct project voices. Born2beroot deferred. |
| 10 | Pace | 4 | The typewriter is skippable and a command keypress acts immediately instead of only skipping; reduced-motion toggle on `M`. |
| 11 | Polish per second | 3 | Effort is concentrated on the encounter screen, which is right. Summary is serviceable. No audio at all. |
| 12 | Scope honesty | 3 | Born2beroot is authored but not in the milestone; no audio; the Lv3 passive is implemented and reachable but rarely reached, so it is under-tested. |

## Open questions, and where they stand

1. **Is 9 days right?** Answered: **no, 11**. Measured above.
2. **Two bugs or three?** Tried in iteration 6. `--bugs 3` exists in the
   harness but the exact solver (`sim/solver.h`) is hard-coded to a 2-bug
   state and silently ignores a third bug, so every solver-driven strategy
   collapses to ~0% win rate — that is a broken measuring instrument, not a
   measured answer. A real answer needs the solver rearchitected to a 3-bug
   state space first. Logged as the top remaining opportunity.
3. **Does the Lv3 hint trivialise its encounter?** Not yet isolated. `--no-lv3`
   exists; the passive is rarely reached, so the sample is thin.
4. **Is `strace` the right third command?** It is the least-used tool (27%) but
   is not dead. Watch it.
5. **Do telegraphs add depth or just turn length?** Answered: **depth**. They
   quadruple the value of careful play (iteration 4).
6. **How many bug variants before replay value plateaus?** Unanswered.

## Deliberate cuts

- **Born2beroot** is authored (3 bugs, sullen-sysadmin voice, `valgrind` and
  `gdb` disabled against it) but is **not** in milestone 1. The disabled-tool
  rule is implemented and enforced by the engine rather than being a stub.
- **No audio.** Listed in §9; not started. Named here rather than pretended.
- **No mid-run saving, no meta-progression.** Per §13. The save file is a
  record only.
