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

## Iteration 7 — the 3-bug solver, built and measured, and the hypothesis it kills

Iteration 6 ended by naming a specific next step: rearchitect `sim/solver.h`'s
exact solver from a hard-coded 2-bug state to an N-bug one, then actually
measure `bugsPerBoard = 3` instead of reasoning about it. Done this pass.

**What was built.** Both solvers that matter were generalized:
- `Game::searchIdeal` (`engine.cpp`) — the deterministic full-knowledge
  search behind `idealDaysFor`/`bestLine`/the "perfect line" a real player is
  scored against — now takes `std::vector<int>` state instead of two named
  ints, sized to `cfg_.bugsPerBoard`.
- `EncounterSolver` (`sim/solver.h`) — the probabilistic expectiminimax used
  by `lay-expert`/`coder-expert`/`measureTurn` — now holds one independent
  per-bug category distribution instead of a fixed 3×3 joint table, keyed
  by a packed `unordered_map`. This is not an approximation: the old joint
  table was always the product of two independent marginals (bugs are drawn
  from separate, evenly-categorized pools — see `content.cpp`), so the
  factored form produces identical numbers for two bugs while scaling to
  any count without an exponential-size dense table.

**Correctness, checked before trusting a single 3-bug number.** Both
rewrites were regression-tested against the *exact* pre-rewrite 2-bug
baseline: `./codam-sim -n 20000 --quiet` reproduced `44.3% / 67.2% / 77.8% /
95.0% / 100.0%` bit-for-bit, and the full report reproduced `58.2% obvious /
41.8% tie / 0.0% DECISION` bit-for-bit. One real bug surfaced and was fixed
during the rewrite: testing a category a bug has already ruled out is a
genuine self-loop (the "miss" transition leaves the state unchanged), which
recursed forever until a placeholder-before-recursing guard was restored
(AddressSanitizer caught it as a stack overflow in minutes; it would have
been a silent hang or crash in the field otherwise).

**Performance, honestly.** A 3-bug board's solved state space is much larger
than 2-bug's. A full 8-strategy report at `n = 20000` for one deadline did
not finish inside a 180s cap and had to be re-run at `n = 3000–5000` instead
(~50–95s per deadline). This alone is a real cost of the change, independent
of whether it helps: the measurement harness gets meaningfully slower to
iterate with the moment a board grows past 2 bugs.

**The result.** Deadline swept to `19` (the point where `perfect` holds
100.0% and `lay-expert`/`coder`/`coder-expert` land close to the 2-bug
profile). At `n = 3000`:

    turns  obvious 40.8%  tie 59.2%  DECISION  0.0%   mean margin 1.00d

**`DECISION` is still exactly 0.0%.** Not smaller — *unmeasurably* the same
as the 2-bug board, twice now, at two different sample sizes. Worse, `tie`
went **up** (59.2% vs 41.8%) and `obvious` went down: a 3-bug board has
*more* ways for several buttons to be simultaneously, exactly optimal, not
fewer. The original hypothesis behind naming this the top opportunity —
"more simultaneous unknowns should produce finer-grained, in-between
margins" — is falsified by direct measurement, not merely untested.

**Why, as best as can be told:** every action in this game costs exactly one
integer day, and (per iteration 6) a distinguishable best-vs-second-best
margin between two genuinely different plans is almost always a whole day
apart (one plan finishes a full turn sooner) or exactly zero (the prior is
symmetric). That is a property of the *cost model* — uniform, integer,
per-action — not of how many bugs are competing for it. Adding a third bug
adds more ways to land in one of those two bins; it does not open a third,
in-between bin. A genuine fix would need to change what a margin *is* made
of (non-integer stakes, or a second axis a close-but-wrong guess costs
against), not how many bugs generate it.

**Not a wash, though — two real, smaller wins surfaced:**
- **Project order weighs more.** "Project order changes the perfect line"
  rose from 39.7% (2 bugs) to **53.3%** (3 bugs, n=3000) — trait 4
  (compounding choices) got measurably stronger even though trait 1 (the
  target) did not move.
- **More of the toolkit gets used per encounter.** Distinct tools per
  encounter rose to 2.31 (from 1.76–1.95 across strategies at 2 bugs).

**Decision: keep the 2-bug default.** The generalized solver is correct,
tested, and committed — it is real, reusable capability, not thrown away.
But `bugsPerBoard` stays 2 and the deadline stays 12: the specific thing a
3-bug board was built to fix did not get fixed, the harness got
meaningfully slower to iterate on, and the two things that *did* improve
(order weight, tool variety) do not on their own justify the cost per
§6/§8's own leverage formula. `--bugs 3` remains available as a correctly
measurable experiment for whoever picks up the "change what a margin is
made of" thread next, rather than a half-answered question. Full writeup:
[GAME_DESIGN_AUDIT.md](GAME_DESIGN_AUDIT.md).

---

## Iteration 8 — the tie rate was never about sequencing

Iterations 6 and 7 both targeted `DECISION`/tie rate through the lens of
"threats should be asymmetric" (bug stakes, then board size) and both,
honestly measured, did nothing to it. Before trying a third mechanical
lever, this iteration asks a more basic question the harness had never
actually answered: **when two buttons tie, why?**

Added two small counters to `sim/main.cpp` (kept permanently, not a
one-off script): at every measured turn, bucket by how many *unfixed*
bugs on the board still escalate (0/1/2), and, among tied turns
specifically, whether every unfixed bug's category is already known
(`revealed`) or at least one is still genuinely uncertain.

**Result, `perfect`, n = 20 000:**

    tie rate by unfixed-escalating-bugs-on-board:
      0-escalating 41.8%  (n=113839)
      1-escalating 36.9%  (n=45183)
      2-escalating 95.9%  (n=4172)
    of tied turns: 0.0% pure sequencing (all bugs already known)
                   100.0% a genuine symmetric guess

Two things, both the opposite of what iterations 6/7 assumed:

1. **Escalation symmetry does not break ties, it *deepens* them.** A board
   where *both* remaining bugs escalate identically ties **95.9%** of the
   time — the highest of the three buckets, not the lowest. That's the
   correct direction once you think it through: if both bugs get worse at
   the same rate either way, delaying either one is a mirror image of
   delaying the other, which is *more* symmetric, not less. The board that
   should matter most for sequencing — exactly one bug escalating — ties
   the *least* (36.9%), but that's still over a third of those turns, not
   near zero.

2. **Every strategy that plays sensibly (`lay` through `perfect`) shows
   0.0–1.3% of its ties as "pure sequencing" — turns where both bugs'
   categories are already known and the turn still ties anyway.**
   Practically all of it is the other bucket: **a bug whose true category
   is still genuinely uncertain, where two or more tools are equally
   likely to be right.** `random` is the outlier (30.3% pure sequencing),
   because it's the one strategy that reaches board states no sensible
   player would leave a bug in — not a counterexample, a sanity check that
   the instrument is measuring something real.

**What this means, corrected:** the ~40–60% tie rate was never evidence
against trait 1 (asymmetric threats/sequencing) at all. It's trait 2 —
honest, front-loaded uncertainty — showing up exactly where it's supposed
to: when the player genuinely cannot tell two categories apart yet, any of
the equally-likely tools *is* equally good, and that is not a design flaw,
it's the design working. This also *retroactively* explains, cleanly, why
iterations 6 and 7 both failed to move `DECISION`: neither bug-need
variance nor a third bug touches category-prior symmetry at all, so
neither could ever have worked, regardless of how well either was
executed. Full reasoning, and what it means for trait 1's score, in
[GAME_DESIGN_AUDIT.md](GAME_DESIGN_AUDIT.md).

**Not changed as a result of this**: no config, no content, no balance
number. This iteration corrects a diagnosis, not a tuning. The counters
stay in the harness so this stops being re-litigated by feel next time.

---

## Iteration 9 — escalation rate varies too, and it moves exactly where predicted

Iteration 8 corrected the diagnosis: ties are ~100% category-prior symmetry,
not bug-pairing symmetry. But it also surfaced a real, narrower prediction
worth testing: a board where *both* remaining bugs escalate ties the most
of any bucket (95.9%, n≈4200) — not because escalation causes ties, but
because two identically-escalating bugs are, in that specific case, a
mirror image of each other. If that's right, breaking the *symmetry between
the two escalation rates* — not whether they escalate — should move that
one bucket and nothing else.

**Change**: `BugDefinition` gained `escalationRate` (0 = the milestone
default of 1 unit/turn, else an override), mirroring how `baseNeed` already
overrides `progressToFix`. One of each project's two escalating bugs was
set to rate 2 — maxes out in a single turn of neglect instead of two —
chosen for narrative fit with bugs that already read as sudden
(`libft_use_after_free`: "crashes on the third call"; `gnl_quadratic`:
"slows to a crawl, and then it stops"; `printf_short_write`: "cut short").
`escalateOthers`, `searchIdeal`, and `EncounterSolver::escalate` all now
apply a per-bug rate (capped at `escalationCap`, same as before) instead of
a hardcoded `+1`. The encounter panel distinguishes it: a fast bug reads
"!! spreads FAST if you work elsewhere" instead of the plain warning.

**Result, exactly as predicted, nowhere else:**

    perfect, before (iteration 8):  2-escalating tie 95.9%  (n=4172, all same-rate)
    perfect, after:                 2-escalating tie 93.9%  (n=4247, all different-rate)

Because each project pool has exactly two escalating bugs, a "both
escalate" board is *always* that project's specific pair — and since
exactly one of each pair is now fast, every such board went from
same-rate to different-rate, not just some of them. The tie rate in that
bucket dropped by 2 points; every other bucket, and the overall
`obvious/tie/DECISION` split, moved by nothing outside noise (58.2/41.8/0.0,
identical to before) — correctly, since this change doesn't touch category
priors, which iteration 8 showed is where the rest of the tie rate lives.

**Fairness and balance, unaffected**: win rates across all eight strategies
stayed within ~1 point of the pre-change baseline with *no* deadline
retune needed (unlike iteration 6) — makes sense, since the total worst-case
escalation penalty (`escalationCap`) is unchanged, only *how fast* it's
reached. Tool balance, autopilot punishment, and 125/125 rates all held.

**Verdict**: small, honest, fully-explained. This is not a fix for the
overall tie rate — iteration 8 already established that lever mostly
doesn't exist without fighting trait 2 — but it is a real, correctly-scoped
win for trait 1 specifically (asymmetric threat *shape*, not asymmetric
threat *presence*), achieved by adding one more independent axis to a
mechanic that already existed, with no balance cost. Kept.

---

## Iteration 10 — is "stack to Lv3" ever actually the right call?

Trait 4 (compounding choices) has been the audit's other joint-lowest score
alongside trait 1, and hadn't been tested this pass. The specific question:
with exactly two upgrades and three skills, is "spread to two different
Lv2s" vs "stack one skill to Lv3" a genuine choice, or does one side always
win?

**First signal, structural.** `idealDaysFor`/`bestLine` — the full-knowledge
cost model behind every "optimal play" measurement in this file — cannot
see Lv3's value *at all*: `progressFor()` treats Lv2 and Lv3 identically
(`level >= 2`), and the model has no representation of `wrongCommands` or
`lv3RevealsCategory`. Asking "does `perfect` ever stack" is not a fair test
of Lv3's worth — it's structurally invisible to that model, by
construction, regardless of its real value. (`perfect`'s measured 6.1%
"stacked" rate is consistent with pure tie-breaking artifacts, not genuine
preference — the loop that picks an upgrade favors the lowest skill index
on an exact tie, and Lv3 has no real weight in that tie either way.)

**Real test**: added two harness-only strategies, `coder-expert-stack` and
`lay-expert-stack` — identical to `coder-expert`/`lay-expert`, except the
second upgrade is forced to stack the first skill to Lv3 instead of
spreading. This measures *actual, uncertain* play, not the idealized model.

    coder-expert        win 95.3%
    coder-expert-stack  win 89.4%   (-5.9 points)
    lay-expert          win 67.6%
    lay-expert-stack    win 63.2%   (-4.4 points)

**Stacking loses, for both player types, every time measured.** Not a
tie, not context-dependent in these 20 000-run samples — a clear, one-
directional penalty. The gap is smaller for the less-informed player
(-4.4 vs -5.9), consistent with the passive's information being worth
relatively more to someone who reads fewer symptoms correctly — but it's
still a net loss for them too, not a break-even or a win. A genuine
trade-off would favor stacking in at least *some* tested condition; this
doesn't.

**Is this a bug, or working as designed?** The upgrade screen's own copy
already frames the choice honestly: Lv2 is "the biggest single saving in
the game," Lv3 "buys information instead of speed" (`app.cpp:drawUpgrade`)
— the original design never claimed Lv3 competes on speed. That's a real,
stated design intent, not an oversight this iteration is correcting. What
the measurement adds is the missing other half: that copy *implies* a
two-sided trade (speed vs. information, pick your poison), but the data
shows it's one-sided in practice — the "poison" is never worth picking
over the alternative, for either player type tested. Whether that's
acceptable (a deliberately weaker, safety-flavored option some players
might still enjoy taking) or worth tightening (buffing Lv3 so it
genuinely wins in *some* real situation) is a design call this iteration
is not making unilaterally — see GAME_DESIGN_AUDIT.md for the reasoning
and why a blind buff wasn't attempted without a much more careful pass.

**Kept**: both `-stack` strategies stay in the harness (clearly commented
as diagnostic, not real player archetypes) so any future Lv3 rebalance
can be measured with the same before/after rigor immediately, rather than
needing this scaffolding rebuilt.

---

## Iteration 11 — the pool doubles, 18 bugs to 36

**Change.** Each of the 18 milestone-1 bugs got a sibling with the same
category, readability, decoy, escalation flag and rate. Pools are now 12 per
project, 66 boards each instead of 15. The new entries sit after Born2beroot in
the table so no old index moved.

**What broke.** Copying `baseNeed` too broke fairness: 12 of 862 488 setups
needed 13 days, because one board could now draw two 3-need bugs.
`libft_substr_short` therefore stays at the default need, although the bug it
mirrors (`libft_strlcpy_overrun`) needs 3. `gnl_eintr` and `printf_int_min`
keep need 3, so 5 of 36 bugs need 3 where a like-for-like copy would give 6.
**Do not give a pool another 3-need bug without running the fairness proof.**

**Result, n = 20 000.** Fairness: all 862 488 setups cleared.

| seeds | lay-expert | coder-expert | stubborn | one-note |
| --- | --- | --- | --- | --- |
| tuning, before (18 bugs) | 67.6% | 95.3% | 0.10% | 0.01% |
| tuning, after | 68.0% | 93.4% | 0.12% | 0.11% |
| offset 2^40 | 67.7% | 93.7% | 0.09% | 0.09% |
| offset 7777777777777 | 67.1% | 93.8% | 0.12% | 0.09% |

Other strategies on the tuning seeds: lay 45.6%, coder 77.8%, random 0.0%,
perfect 100.0%. No tool fell below 24.1% of commands. Deadline unchanged at 12.

---

## Iteration 12 — Lv3 deals 3 progress (measured, not applied)

**Prediction.** Stacking to Lv3 loses because it only buys information. If a
matching command at Lv3 also dealt 3 progress, one hit would kill a 3-need or
once-escalated bug, and the penalty would roughly halve without reversing.

**Measured** on a scratch copy of the engine (`progressFor` and `idealDaysFor`),
n = 20 000, win rate:

| | spread | stack, current rule | stack, Lv3 = 3 progress |
| --- | --- | --- | --- |
| coder-expert | 93.4% | 88.2% (-5.2) | 89.0% (-4.4) |
| lay-expert | 68.0% | 64.1% (-3.9) | 65.9% (-2.1) |

Fairness with the variant: 862 488 of 862 488. Spread play and the other
strategies did not move. **Stacking still loses**, so the rule alone does not
make Lv3 a real choice. The engine in the repo is unchanged.

---

## Iteration 13 — mechanics tried in a scratch model (measured, nothing applied)

Not from `codam-sim`: a separate scratch model of the same rules, 8 000–10 000
runs a row. With no new rule it gives lay-expert 71.0 and coder-expert 95.4,
against 70.2 and 95.6 for the engine under the same trait shuffle.

**Problem found first.** Within a project, the visible need and spread labels
almost always belong to one category. A lay-expert who learns them goes from
68.6% to 99.5%. Shuffling need and spread between a project's bugs each run
removes that (every row below has it), but 2 of 100 000 deals then need 13
days, so a deal over the deadline has to be redrawn.

"Close" is a turn whose best move beats the next by under 0.35 days.

| rule | lay-expert | coder-expert | close turns, lay | verdict |
| --- | --- | --- | --- | --- |
| none, 12 days | 71.0 | 95.4 | 0.3% | baseline |
| valgrind also says whether the other bug is Memory | 80.3 | 97.5 | 8.7% | **best** |
| the same, 11 days | 65.5 | 91.3 | 8.9% | in band; deals over 11 days need a redraw |
| spend a day to name both bugs | 75.8 | 95.4 | 0.3% | used on 2.7% of turns or fewer |
| strace stops the other bug spreading that day | 74.0 | 96.8 | 1.5% | more ties, not fewer |
| carry one unfixed bug into the next project, free | 79.4 | 98.9 | 0.3% | always carrying: 78.4 / 98.2, so no choice |
| the same, the carried bug needs 1 more | 72.8 | 97.2 | 0.3% | worth it 3–4% of the time |

---

## Iteration 14 — iteration 13 applied to the game

- **Labels are dealt, not owned.** `Game::dealTraits` shuffles each project's
  needs and spreads over its bugs every run. A unit test checks that every label
  carries the same category mix as its project.
- **valgrind hints at the other bug** (`Config::valgrindHints`, `--no-hints`).
- **Deadline 12 -> 11**, because the hint made the game easier.
- **A deal over the deadline is dealt again**: 27 of 30 000 real runs. After
  eight tries nothing spreads; all 648 such deals fit 11 days.
- **A lost run says so** (`Game::minDaysLeft`, from visible numbers only) and can
  be ended. 100 000 random runs check that a run called lost is never cleared.

Predicted lay-expert 65.5, coder-expert 91.3. Measured (n = 20 000): 63.4 and 91.4;
on unseen seeds 63.4 and 91.2. All inside the bands.

---

## Iteration 15 — masks, coupled bugs, deadline leaks and `--all` (measured, nothing applied)

Roadmap target: `DECISION` over 20% with perfect at 100% and lay-expert at 65%
or more. **No version reached it.** Scratch model of the current rules, 2 000 to
10 000 runs a row; with nothing added it gives 65.8 / 92.0 against 63.4 / 91.4 in
`codam-sim`. The rules had no definition, so several were tried:

- masks: while this bug lives, hits on the other do nothing (M2) or 1 at most (M1)
- coupled: fixing this bug takes 1 off the other (C1), or every hit does (C2)
- leak: still alive after its third turn, it costs one extra day (L1)
- `--all`: one command tries both bugs and does 1 to each that matches (A2), or
  1 less than usual to each (A1)

"Careless" always takes the largest expected progress now. "Special" is the
share of projects that get one of the rules.

| rules | special | lay-expert | coder-expert | DECISION, lay | ties, lay | careless |
| --- | --- | --- | --- | --- | --- | --- |
| none | - | 65.8 | 92.0 | 9.0 | 45 | 46.6 |
| M2 | 60% | 55.5 | 83.6 | 12.1 | 34 | 14.0 |
| M2 | 100% | 46.9 | 76.5 | 14.4 | 27 | 4.9 |
| L1 | 60% | 61.0 | 89.6 | 9.2 | 38 | 39.6 |
| A1 | - | 67.8 | 92.6 | 8.1 | 47 | 46.6 |
| A2 | - | 77.8 | 95.9 | 9.8 | 50 | 46.6 |
| M2 + C1 | 100% | 65.4 | 89.4 | 12.1 | 36 | 23.4 |
| M2 + C1 + L1 + A2 | 75% | 74.1 | 93.0 | 9.8 | 47 | 31.0 |

- **For a player who knows every type it is always 0**: with nothing unknown,
  every button costs a whole number of days, so no margin falls under 0.35.
  (`codam-sim` prints 1.6% for perfect because it scores with a coder's reading.)
- **`--all` adds ties**, not decisions, and is used on 12% of turns at most.
- **M2 + C1 is the best**, for another reason: planning beats careless play by
  about 42 points instead of 19. At 70% it gives 65.5 / 90.0 / 11.2 (64.3 / 89.1
  on other seeds), so it must be rarer still to hold the coder band of 90.

**Found on the way: the printed project lean misleads.** A lay-expert who trusts
it scores 21.8% `DECISION` today, which looks like the target, but wins less
(62.2 against 65.8). Libft's bugs are 6 MEM / 4 RUN / 2 SYS, but the ones a
beginner cannot read are 4 / 0 / 2. Knowing the true mix gives 73.7, so this can
also be learnt by heart. Not fixed yet.

Later roadmap targets as they stand: project order matters in 45.0% of runs
(target 70), strace 24.4% of lay-expert commands (target 33), and `--no-lv3`
costs a player who stacks one skill 9.2 points (lay) or 2.7 (coder) and the
other strategies nothing: they rarely or never buy Lv3.

---

## Iteration 16 — links, a bonus part, and advice that is true

Chosen from the director audit (option C) by what measured best; applied.

- **Links** (`Config::linkPercent`, 60%): one bug hides the other or helps it.
- **Advice**: six Libft and ft_printf symptoms were rewritten so the bugs a
  beginner cannot read follow the mix the project screen shows. A unit test
  holds this.
- **Bonus part** (`Config::bonusPart`): an optional third bug for 125/125, which
  used to mean "no wrong command". The first one earns `make -j`.

What the bonus should pay was tried in the scratch model first. One more skill
level: not worth its days (0-11% taken, no gain). Of three permanent flags,
`make -j` was always better than "bugs never spread" and "misses are free", so
offering all three would have been a false choice. A bonus bug that needs 3
instead of 2: almost never worth it. Always taking the bonus is ruinous.

`codam-sim`, n = 20 000 for the first and last row, 3 000 for the others:

| rules | lay-expert | lay-trusting | coder-expert | DECISION, lay-trusting |
| --- | --- | --- | --- | --- |
| iteration 14 | 63.4 | - | 91.4 | - |
| + true advice | 66.6 | 69.8 | 92.9 | 21.0 |
| + links | 66.5 | 70.5 | 92.3 | 22.9 |
| + bonus part | 69.0 | 74.4 (n = 3 000) | 93.6 | 22.9 |

`lay-trusting` is new: a lay-expert who goes by the project's advertised mix.
A lay-expert who ignores it still has 10.6% `DECISION`. The experts do the bonus
on 12-17% of the projects where it can earn `make -j`. Project order now matters
in 50% of runs (45% before). Unseen seeds: 68.9 and 93.7.

The fairness proof groups boards that take the same days at every skill state:
784 080 setups, all checked, every dealt run winnable without a bonus part.

---

## Iteration 17 — the overhaul plan: its combat tested, its dirty hack taken

A design document proposed half-day actions, 3-health bugs, a special effect per
command, tool heat and nightly bug attacks, with its own pass mark: more than
20% `DECISION` turns. Tested in a scratch model on the real bugs before any
rebuild (one two-bug project, solved exactly, lay player):

| rules | DECISION | per action | ties |
| --- | --- | --- | --- |
| as written | 11.1 | 7.9 | 63.7 |
| no bug attacks | 0.0 | 0.0 | 77.7 |
| no command effects | 0.5 | 0.3 | 79.1 |
| best of 65 variants (health 4, no reveal) | 21.0 | 12.4 | 50.7 |

An action there is half a day, so the 0.35-day mark is passed more easily
without the choice being closer; "per action" halves the mark to match. Three
actions a day "reaches" 44% that way. The game as shipped has 10.6% and about
40% ties. **Not built.**

A second version of the document gives every bug an attack (above, 1 bug in 5
had none). Solved again, n = 20 000 as written, 6 000 for the others:

| rules, every bug attacks | DECISION | per action | ties |
| --- | --- | --- | --- |
| as written (health 3, base 1, match +1) | 12.4 | 8.5 | 62.3 |
| health 4, strace names nothing | 24.6 | 15.2 | 44.5 |
| health 4, wrong command does 0, right one 2 | 23.4 | 17.6 | 24.0 |

So the numbers written down miss the mark, but `baseFix = 0`,
`matchBonusFix = 2`, `defaultBugHp = 4` passes it, with fewer ties than the
shipped game. For a player who knows every type it stays 0. This is a model of
one project; a whole run, win rates and people have not been tried.

**Dirty hack** (`Config::hacks`), from the same document, built with a change:
once per project a bug with one progress to go can be covered for no day. It
gives up the bonus part, and the evaluator reads the code 1 time in 3, 1 in 2 or
2 in 3. The odds are on screen first, and the outcome is dealt with the run, so
nothing is rolled after the choice. Caught: a day lost and the bug is back. On
the last day of the last project it is the last chance.

The document's own test for it was "cut it if it is always right or never used".
n = 20 000, now part of the gate (seen seeds, then unseen):

    hacks: weighed 72.42%  never 69.00%  always 62.30%  ok
    hacks: weighed 72.08%  never 68.86%  always 62.57%  ok

The fairness proof does not count on hacks: every dealt run can be won without.

---

## Iteration 18 — the new combat, built as a separate version

The user asked for the combat of iteration 17 with the changed numbers, next to
today's game and not in place of it. `Config::newCombat` turns it on; it is off
in `Config()`, and with it off the simulator's output is the same line for line
as before the change (3 000 runs, every strategy).

**The rules.** Two commands make a day. A bug has 4 health. The right command
does 2 work, a wrong one 0 but rules its kind out. Each command also has a side
effect, once a day: valgrind takes a shield or a growth off, gdb holds the bug
for the night, strace names every bug, or, run at a bug already named, does 1
work on the other. At night every bug that stands and is not held does the one
thing its line announced: grows by 1 (twice at most), steals a command, shields
the other bug, or undoes 1 of its work. The clock is 11 commands. Every board,
the bonus part included, opens on a fresh morning.

What a model of single boards could not say, whole runs did:

| question | measured (lay-expert) | taken |
| --- | --- | --- |
| Does the day run on from one project into the next? | a fresh morning gives more close turns: 21% against 14% | fresh morning |
| What should Lv2 do? | side effect twice a day only: worth nothing (65.7% with, 67.0% without) | 1 more work, and the side effect reaches both bugs |
| How long? | 12 commands: coder-expert 95.8%, over its band | 11 |
| What must a deal be? | winnable with the bonus part open to the player | every run |

**A trap on the way.** The first "good" setting, 10 commands, was not. More than
half of its runs could not be won as dealt, and the fallback after 8 tries had
quietly given their bugs no attack at all; harder boards then scored *better*.
The new combat now gets 200 tries, and its gate fails if a single run falls back.

**The gate** (the bands the plan asked for, n = 20 000):

| | band | measured |
| --- | --- | --- |
| DECISION, lay-expert | over 20% | 20.8% |
| lay-expert wins | 55% or more | 70.4% |
| coder-expert wins | 75–92% | 90.6% |
| perfect wins | 100% | 100% |
| stubborn, one-note | 5% or less | 0.04%, 0.04% |
| hacks: weighed / never / always | weighed best | 70.4 / 67.2 / 12.4 |

Read it with care:

- DECISION counts a turn as close when the best button is ahead by less than
  0.35 days. A command here is half a day, so the same mark is easier to reach.
  By the length of one command it is 15.3%, against 10.6% in today's game: better,
  but not twice as good. Ties go from about 40% to 33%.
- A player who knows every type still has few close calls (10%, and 0.5% by the
  length of one command). For them this is a puzzle with one answer.
- The bonus part is taken in nearly every run by the expert strategies. It is
  close to a must, not a choice; the plan's M3 is where that would be looked at.
- None of this says whether it is more fun. That needs people.

`tests/combat.cpp` plays 20 000 dealt runs along the promised best line, checks
that line's length on opening boards by a second search that only plays the game,
and runs random moves. It found two faults before release: the best line ignored
that Lv3 names bugs in advance, and a command stolen after the last one was
forgiven, so a run called lost could come back.

## Iteration 19 — Eval Points and gear

The user's spec: every run, won or lost, pays Eval Points, and those buy six
permanent pieces of equipment. This ends the rule that nothing carries over
between runs (`GAME_DESIGN_AUDIT.md` advised against a second currency; the user
decided otherwise). It is in today's game only: the new combat has no spreading
and counts commands, so half of the gear would mean nothing there.

**A run is dealt without the gear, and the gear goes on afterwards.** The same
seed is the same run whatever is worn, so gear only ever helps, buying it never
changes a board the player is about to open, and the fairness proof covers every
loadout. With no gear the simulator's output is the same line for line as before
(3 000 runs, every strategy).

`codam-sim --gear-curve -n 5000`, win % with the gear bought in order of price:

| mask | gear | lay | lay-expert | coder | coder-expert | asked for (same order) | EP a run (lay-expert) |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `0x00` | no gear | 47.70 | 73.74 | 81.10 | 93.70 | 42 / 70 / 75 / 96 | 63.1 |
| `0x01` | +Coffee Mug | 75.10 | 92.52 | 96.24 | 99.40 | 66 / 91 / 84 / 100 | 76.5 |
| `0x03` | +Rubber Duck | 82.92 | 95.74 | 97.12 | 99.52 | 75 / 96 / 85 / 100 | 79.2 |
| `0x07` | +Headphones | 89.24 | 96.86 | 99.30 | 99.82 | 87 / 98 / 98 / 100 | 80.0 |
| `0x0f` | +.zshrc | 99.14 | 99.68 | 99.98 | 100.00 | 99 / 100 / 100 / 100 | 88.6 |
| `0x1f` | +Second Monitor | 99.94 | 99.98 | 100.00 | 100.00 | 100 / 100 / 100 / 100 | 91.9 |
| `0x3f` | +Sanitizer | 100.00 | 100.00 | 100.00 | 100.00 | 100 / 100 / 100 / 100 | 100.0 |

The players without a plan start higher than the spec expected because the game
has changed since its numbers were taken; from the second item on it is close.
The simulated players do not know about the free first miss, so the Second
Monitor is worth a little more than it shows.

**Prices, doubled.** At the spec's prices (280 EP for all six) everything was
bought after about four runs, and from `.zshrc` on hardly any run is lost. The
user chose to double them: 30, 50, 70, 100, 130 and 180, 560 in all. What a piece
does is the same, so the table above still holds. `codam-sim --gear-career -n 2000`,
runs played before a piece is owned, buying the cheapest as soon as it can be had:

| player | mug | duck | headphones | .zshrc | monitor | sanitizer | sanitizer, old prices |
| --- | --- | --- | --- | --- | --- | --- | --- |
| lay | 1.2 | 2.2 | 3.2 | 4.5 | 6.2 | 8.3 | 4.6 |
| lay-expert | 1.1 | 1.8 | 2.6 | 4.0 | 5.4 | 7.4 | 4.1 |
| coder | 1.0 | 1.8 | 2.4 | 3.9 | 5.2 | 7.3 | 4.1 |
| coder-expert | 1.0 | 1.6 | 2.2 | 3.5 | 5.0 | 6.9 | 3.9 |

**What to watch.** The game is still nearly unlosable from `.zshrc` on, now after
about four runs in place of two. A personal best with gear counts the same as one
without.

## Iteration 20 — the daily rules, a switch

The user asked how to make the fights deeper and more rewarding. Seven ideas went
through a throwaway model of one project; two were worth building. They are behind
a switch, so today's game stays as it is: with the switch off the simulator's
output is the same line for line (3 000 runs, every strategy).

1. **Today's command.** Every morning one command does 1 more progress. Dealt with
   the run, shown before the choice, and it only ever helps.
2. **Calling it.** Say you are sure what an unknown bug is, then run the command.
   Right: 1 more. Wrong: the bug needs 1 more.

Every bug needs 1 more progress, and the deadline is 10 days.

**The real game was not the model.** The model said +2 for a right call and 13
days. In the real game a player who can read the symptom calls nearly always, and
+2 made calling better than knowing: never calling won 17 to 29% where always
calling won 45 to 71%. +1 keeps all three apart.

**Knowing more must not cost anything.** As first built, a bug that valgrind's hint
or the Rubber Duck had named could no longer be called, so the +1 was lost, and
the Duck made the coder win *less* (98.9 to 98.6% with the mug, n=12 000). The gear
check caught it. Now the first hit on a bug whose type is known always does 1 more,
and a call is a way to claim that early. With that rule the deadline went from 11 to
10 days.

What it does to the choices, n=5 000. A turn is "close" if the best and second-best
option are less than 0.35 days apart, and "tied" if several are exactly as good:

| player | rules | win | obvious | tied | close |
| --- | --- | --- | --- | --- | --- |
| lay-expert | today's game | 73.7 | 49.6 | 40.0 | 10.4 |
| lay-expert | daily rules | 62.6 | 25.7 | 19.1 | **55.2** |
| coder-expert | today's game | 93.7 | 74.2 | 24.6 | 1.2 |
| coder-expert | daily rules | 91.8 | 40.8 | 25.5 | **33.7** |

Calling or not calling the same command counts as two options there. Counting every
command once gives 64.7 and 58.9% close (n=3 000), so that is not where it comes
from. Most of it is today's command: without calls 63.2% is close, without the
morning 40.5%.

A lay-expert calls 47% of the commands that could be called and is right 83% of the
time. The gate, n=20 000: lay-expert 61.90, coder-expert 91.94, one-note and
stubborn under 0.1, perfect 100; unseen seeds 62.26 and 91.87. Never calling wins
27.93% and always calling 52.55%, so when to call is a real choice.

`--daily --gear-curve`, win %, every piece helps everybody:

| gear, n=5 000 | lay | lay-expert | coder | coder-expert |
| --- | --- | --- | --- | --- |
| none | 40.62 | 62.64 | 82.70 | 91.80 |
| +Coffee Mug | 71.36 | 86.76 | 97.14 | 99.24 |
| +Rubber Duck | 79.86 | 91.88 | 97.92 | 99.42 |
| +Headphones | 85.98 | 94.28 | 99.32 | 99.70 |
| +.zshrc | 97.10 | 99.14 | 99.94 | 100.00 |
| +Second Monitor | 99.74 | 99.86 | 100.00 | 100.00 |
| +Sanitizer | 100.00 | 100.00 | 100.00 | 100.00 |

All six are owned after 6.8 to 8.5 runs (500 careers), as in today's game.

**Checked by** `tests/daily.cpp`: what a boost and a call do press by press; dealt
runs played along the promised best line finish on exactly that day; a second search
that only plays the game finds no board that clears sooner; and random play, sense
or not, never beats the best line without a hack and never wins a run called lost.
The first full check failed here, 1 random run in 100 000: the best line had not
thought of opening with a wrong command to wait for a better morning. Now it has.

**What to watch.** It is harder than today's game for a player without the
knowledge (62 against 72%). "Close" is what a perfect calculator sees: whether
people enjoy weighing it, or find a new favourite every morning annoying, needs
people. And there is more to read on the first screen.

## Current baseline (before iteration 14) — deadline 12, telegraphs on, cap 2, bug stakes vary, escalation rate varies (n = 20 000)

The table below was measured on the 18-bug pool. Win rates for the 36-bug pool
are in iteration 11; the other columns have not been re-measured.

| strategy | win | avg days | floor | over perfect | repeats button |
| --- | --- | --- | --- | --- | --- |
| random | 0.0% | 11.00 | 9 | +4.25 | 16.8% |
| stubborn | 0.1% | 10.10 | 7 | +1.95 | 87.6% |
| one-note | 0.0% | 9.00 | 9 | +1.00 | 87.9% |
| lay | 42.6% | 10.60 | 6 | +2.90 | 33.5% |
| lay-expert | 67.6% | 10.20 | 6 | +2.36 | 23.2% |
| coder | 76.9% | 10.28 | 6 | +2.31 | 35.7% |
| coder-expert | 95.3% | 9.63 | 6 | +1.55 | 28.5% |
| **perfect** | **100.0%** | 8.16 | 6 | +0.00 | 26.5% |

(All within ~1–2 points of iteration 6's baseline — see iteration 9 above;
no deadline retune was needed this time.)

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
| 1 | Meaningful decisions | **3** | Measured: ~58% of turns have one dominant button, ~42% are exact ties, 0.0% are close. Iteration 8 traced the tie rate to its actual source: 0.0–1.3% of ties are "both bugs already known and it still ties" (pure sequencing); ~100% are a bug whose category is still genuinely uncertain, where several tools are honestly equally likely. That is trait 2 working correctly, not trait 1 failing — it also explains why iterations 6 and 7 couldn't have moved this number, since neither touches category-prior symmetry. Real decisions are at the run level (upgrade 100%, order 40–53%) and in sequencing escalating bugs, which resolve **without a single tie** once both bugs are known. See [GAME_DESIGN_AUDIT.md](GAME_DESIGN_AUDIT.md). |
| 2 | Clarity | 4 | Symptoms and buttons share one vocabulary; eliminations are stated in plain language under the authentic output; candidate sets and telegraphs are on the panel. Untested on an actual human. |
| 3 | Feedback | 4 | Real tool output, typewriter, screen shake, stepped bars, per-project voices. No audio yet. |
| 4 | Tension | 3 | The bar goes amber in the last two days and the blackhole screen lands. But I have not verified that the last day *feels* different from the first. |
| 5 | Progression | 4 | The upgrade screen states the arithmetic ("1 progress per day → 2"), and the choice changes the optimal line in 100% of runs. |
| 6 | Fairness | **5** | 100.0% for `perfect` over 20 000 runs, measured, and the 9-day budget was rejected precisely because it broke this. |
| 7 | Variety | 3 | 36 bugs, 66 board combinations per project. Repeats come later than with 18, but how many runs stay fresh is unmeasured. §14 q6 is unanswered. |
| 8 | Readability | 4 | The board reads in about two seconds (verified against a screenshot, not asserted). |
| 9 | Theme | 4 | Real valgrind/gdb/strace output, intra login, the −42 gag, the Pace deadline, distinct project voices. Born2beroot deferred. |
| 10 | Pace | 4 | The typewriter is skippable and a command keypress acts immediately instead of only skipping; reduced-motion toggle on `M`. |
| 11 | Polish per second | 3 | Effort is concentrated on the encounter screen, which is right. Summary is serviceable. No audio at all. |
| 12 | Scope honesty | 3 | Born2beroot is authored but not in the milestone; no audio; the Lv3 passive is implemented and reachable but rarely reached, so it is under-tested. |

## Open questions, and where they stand

1. **Is 9 days right?** Answered: **no, 11**. Measured above.
2. **Two bugs or three?** Answered in iteration 7: **stay at two.** The
   solver was rearchitected to a real N-bug state space and correctness was
   regression-tested against the 2-bug baseline bit-for-bit. At three bugs
   (deadline retuned to 19), the `DECISION` metric this was built to move
   stayed at exactly 0.0% — not smaller, unmeasurably identical — while
   `tie` rose and the harness got noticeably slower to run. Two secondary
   traits did improve (project order weighs 53.3% vs 39.7%; tool variety per
   encounter rose), but not enough to justify shipping the extra board size
   and solver cost for a hypothesis the measurement itself falsified.
   `--bugs 3` remains available and now correctly measurable for anyone who
   wants to build on the secondary wins specifically.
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
- **No mid-run saving.** Per §13. Meta-progression was cut too, until iteration 19.
