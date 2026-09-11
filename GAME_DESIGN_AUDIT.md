# GAME_DESIGN_AUDIT.md

A design audit of this game against four systems-driven reference games —
Into the Breach, FTL, Mewgenics, Darkest Dungeon — following the process in
`Game Design Research, Audit & Implementation Prompt.md`. Where a claim can
be measured with `./codam-sim`, it is; where it can't (the reference games'
internals, human playtesting), it's marked as reasoning rather than data.

Companion to [TUNING.md](TUNING.md), which audits this game against its own
12-trait spec. This document asks a different question: not "does this game
do what it set out to do" (TUNING.md answers that, and mostly yes) but "what
do the strongest systems-driven games have in common, and where does that
lens find leverage TUNING.md's own framework didn't name."

---

## 1. Current Game

**Core fantasy**: you are a Codam (42-network) student. Three curriculum
projects (Libft, get_next_line, ft_printf) each hide two bugs. You have one
deadline for all three. Your attacks are real debugging commands — valgrind,
gdb, strace, reskinned as buttons — and a wrong guess is never a failure, it
rules a category out and says so in plain language.

**Core loop**: pick a project (`src/ui/app.cpp:drawProjectSelect`) → inside
it, read two symptom lines, spend days running tools against the two bugs
until both are fixed, book the evaluation → pick one of two skill upgrades
after projects 1 and 2 → repeat until all three projects are cleared (win) or
the shared day budget runs out with one unfinished (`blackhole()`,
`src/core/engine.cpp:489`, full-run loss, no partial credit).

**Current strengths** (measured in TUNING.md, confirmed while reading the
code):
- **Fairness is real, not claimed.** `perfect` (a strategy with full
  knowledge) clears 100.0% of 20,000 simulated runs. The 9-day deadline was
  tried and rejected specifically because it broke this (TUNING.md,
  iteration 5).
- **Uncertainty resolves through testing, never through a coin flip on
  success.** `doCommand` (`engine.cpp:318`) never rolls dice on whether a
  tool works — it tests a category that was already fixed at `startRun()`
  (`drawn_[project][slot]`, drawn once, before any player action). A wrong
  command always teaches something (`ruledOut[cat] = true`) and never costs
  more than the turn already spent.
- **Escalation (telegraphs) make sequencing matter.** `escalateOthers()`
  (`engine.cpp:226`) measurably quadrupled the value of careful play
  (TUNING.md, iteration 4: +27.5 days of value from playing well with
  telegraphs on, vs +7.7 off).
- **Run-level choices are real, not decorative.** `bestLine()`/
  `idealDaysFor()` (`engine.cpp:118-159`) prove the upgrade choice changes
  the optimal line in 100% of runs, project order in 40%.

**Current weaknesses** (TUNING.md's own honest score, which this audit's
research independently arrives at from a different angle — see trait 1
below): per-turn decisions inside an encounter are weak. Measured via exact
expectiminimax solve (`sim/solver.h`): **~58–61% of turns have one dominant
button, ~39–42% are exact ties (several buttons equally good), and ~0% are a
close call** (a real decision: cheap to get wrong, not free). Genuine
decision-making in this game lives almost entirely at the run level (which
project, which upgrade) and in sequencing escalating bugs — not turn to
turn inside a board.

---

## 2. Reference Game Findings

**Into the Breach** — the player has *complete* information before every
action: every enemy's next attack is shown, unhideable, before you move.
Tension comes entirely from the puzzle of resolving all of it with too few
actions, not from uncertainty. Threats are *heterogeneous in shape*: a
building-damage threat, a unit-damage threat, and a terrain-change threat
compete for the same handful of moves, and each demands a different kind of
response. There is no dominant "best" unit-response because the *problem
itself* changes shape every encounter.

**FTL: Faster Than Light** — multiple currencies (fuel, scrap, missiles,
drone parts, crew, hull) are never fungible with each other, so almost every
decision is a real trade-off between two things you want and can't both have.
Time pressure comes from a slowly advancing rebel fleet on the map screen,
visible well before it's dangerous — the clock has teeth you can see coming,
not just a countdown. Losing the ship ends the run; losing a single fight to
a single system failure usually doesn't, and the fight itself generates the
story ("I vented the O2 to kill the boarders, then couldn't refill it before
the next fight").

**Darkest Dungeon** — stress compounds *independently* of hit points; a hero
can be at full health and one bad reveal away from an affliction that wrecks
the run. Different enemies inflict qualitatively different pressure (bleed
vs blight vs stun vs stress), so a party has to be built and played to cover
several threat *types*, not just enough raw damage. Loss is graded: heroes
can be wounded, afflicted, or permanently die, in that order of severity —
most bad turns are recoverable, only compounding bad turns are fatal.

**Mewgenics** — genetics and traits carried between runs/battles create
build identity out of what would otherwise be near-identical tactical
skirmishes; a "weird" cat with contradictory traits becomes a strategy in
its own right rather than a stat penalty. (Reasoning from public design
material and released builds — early access, less exhaustively documented
than the other three; treated as a weaker-confidence source.)

**What all four share, restated as one sentence each:**
- ITB: decisions are about *interpreting known information*, not gambling.
- FTL: resources are *heterogeneous*, so choices are trade-offs, not just
  optimization along one axis.
- DD: the cost of neglect is *different depending on what you neglect*, and
  small losses are recoverable while the run itself is not.
- Mewgenics: what you already have changes what a *new* choice means.

---

## 3. Five Shared Design Principles

Ranked by (1) impact on engagement, (2) impact on replayability, (3)
relevance to this game's genre, (4) implementation complexity — lowest
number of listed factors needed first.

### Trait 1 — Asymmetric, Legible Threats Compete for One Action Economy
**Rank: 1**

**Mechanism**: several problems demand the same scarce resource (turns,
fuel, actions) at once, but they are not interchangeable: each has its own
shape of cost if ignored (how fast it worsens, what kind of penalty it
inflicts, whether that penalty is reversible).

**Psychological effect**: forces continuous triage instead of a single
optimization. This is where "I had to choose between X and Y" stories come
from — the choice has to be between things that are actually different.

**Examples**: ITB's threats differ in *what* they damage (building vs pilot
vs terrain). FTL's simultaneous fire/boarders/hull-breach/incoming-weapons
each need a different system or crew response. DD's bleed/blight/stun/stress
compound differently and call for different counters.

**Failure mode**: if every threat costs the same and worsens the same way,
players face one continuous optimization problem with a single correct
ranking, not repeated triage. Once the ranking is learned, every turn
collapses to "do the objectively best thing" — which is close to a
definition of a quiz, not a game.

**Diagnostic test**: are there turns where two options are both plausible,
but attending to one changes what's optimal for the other *because of what
they are*, not just because of the clock? Does the answer to "which first"
depend on the identity of the threats, not only their count?

**Transferability**: this section originally read the ~40% exact-tie rate
as direct evidence against this trait. **Corrected in a follow-up pass
(TUNING.md, iteration 8) — that reading was wrong.** Instrumenting *why*
turns tie found 0.0–1.3% are "both bugs already known and it still ties"
(the case this trait actually describes); essentially all the rest are a
bug whose category is still genuinely uncertain, which is trait 2's
territory, not this one. The real, corrected evidence for this trait is
the flip side of that finding: **whenever both bugs on a board are fully
known, the turn is never tied** — escalation timing always produces a
uniquely-best action once the category question is settled. That is what
this trait predicts, confirmed, not falsified. See §4/§6/§8 for what this
changes about where the design effort actually belongs.

### Trait 2 — Information Resolves Into Commitment, Not Luck
**Rank: 5 (already strongest — preserve, don't touch)**

**Mechanism**: uncertainty is front-loaded (content is fixed/drawn before
the decision), and play is about *deducing or responding to* a truth that
already exists, never about rolling dice on the outcome of the decision
itself.

**Psychological effect**: failure reads as "I misjudged," which motivates
improvement; a decision followed by a coin flip on success reads as "I got
unlucky," which erodes trust that skill matters.

**Examples**: ITB shows full enemy intent before your turn — literally zero
randomness at decision time. FTL/DD reveal a room or enemy composition before
the fight, then resolve it through choices (with some hit-chance RNG, but the
encounter's shape is known up front). This game: `drawn_[project][slot]` is
fixed at `startRun()`, before the player acts; `doCommand` never rolls for
success, it tests a pre-existing truth.

**Failure mode**: randomness *after* the decision (a success-chance roll on
the button you pressed) lets identical play produce opposite outcomes,
which is corrosive to the feeling that mastery matters.

**Diagnostic test**: can the player point to information they had (or could
have deduced) that justified the choice, after the fact?

**Transferability**: already strong here — and stronger than this document
first gave it credit for. The ~40–60% tie rate originally filed under
trait 1's weakness (§4) is, per TUNING.md iteration 8, almost entirely
*this* trait showing up correctly: when a bug's category is genuinely
undetermined, the tools that could be it are honestly, provably equally
good, and the game says so (`could be [MEM] [RUN] [SYS]` on the panel)
rather than hiding it. A tie under real uncertainty is this trait working,
not a gap in it. No trait in this audit recommends touching this — every
candidate design considered in §6 was checked against *not* breaking it
(see the rejection of the "eval gamble" idea) — and the corrected reading
of the tie rate is one more reason not to reach for anything that would.

### Trait 3 — Irreversible Run Loss, Recoverable Local Mistakes
**Rank: 4**

**Mechanism**: the run itself can be lost completely, but individual
mistakes inside the run are usually survivable and often informative, so
tension exists at the run scale without punishing experimentation at the
turn scale.

**Psychological effect**: enables "I took a huge risk and—" stories, because
risk-taking doesn't have to be reckless at the small scale to matter at the
large scale.

**Examples**: FTL — losing the ship ends the run, a single bad fight rarely
does. DD — a hero can permanently die, but most turns just cost resources.
ITB — losing all mechs ends the run, losing one building doesn't.

**Failure mode**: if small mistakes are catastrophic, players stop
experimenting; if nothing is ever really at stake, tension evaporates.

**Diagnostic test**: does a single misclick end the run? Does surviving a
mistake still leave a visible trace, or does it look identical to not having
made it?

**Transferability**: already well-tuned. `blackhole()` ends the whole
milestone; a wrong command in `doCommand`'s miss branch never costs more
than the day already spent and always yields information. One real gap:
nothing in a *cleared* run currently shows a scar from a close call short of
losing — the summary screen reports days and grade, nothing about how close
it got. Left as an unimplemented, low-priority opportunity (§8).

### Trait 4 — Compounding Choices Reshape the Rest of the Run
**Rank: 2**

**Mechanism**: an early choice changes what's *optimal or possible* later,
not just how much score accrues — so nominally identical content plays out
differently depending on prior choices.

**Psychological effect**: produces "I built around X" stories and rewards
planning ahead over pure per-turn optimization.

**Examples**: FTL's augment/weapon picks change how every subsequent fight
should be approached. DD's party composition and torch-level choices reshape
which rooms are viable. Mewgenics' genetics reshape which future breeding/
battle choices make sense.

**Failure mode**: if a choice only changes a scalar (score) and not the
shape of future decisions, it's closer to a slot machine than a build.

**Diagnostic test**: after choice A vs B, does the *set* of good future
decisions actually change, not just the numbers attached to them?

**Transferability**: this game already has this — `doUpgrade` changes
`progressFor()` for a whole category for the rest of the run, which is why
`bestLine()` shows the upgrade decision changes the optimal line 100% of the
time. The weakness is *how much* of it there is: exactly two upgrade
decisions across a whole run, over three skills that never interact with
each other. §6's chosen change (bug stakes vary) makes this trait *slightly*
richer for free — which category to invest in now also has to weigh which
projects hold this run's slower bugs, not only which category.

**Update, TUNING.md iteration 10**: tested whether the "spread to two
skills" vs "stack one skill to Lv3" choice is genuine or one-sided, via a
direct A/B (`coder-expert` vs a variant forced to stack). Spreading won by
5.9 points for an informed player, 4.4 for a less-informed one — a
real, if narrower, loss for both, never a win for either. This doesn't
contradict the design's own stated framing (the upgrade screen already
says Lv3 "buys information instead of speed," not that it competes on
speed) but it does mean that framing describes a one-sided cost, not the
two-sided trade-off its wording implies. See §8 for what, if anything,
this warrants.

### Trait 5 — The Clock's Cost Is Visible and Textured, Not Just a Number
**Rank: 3**

**Mechanism**: a ticking resource is made tense not by counting down, but by
periodically and visibly making the situation worse the longer it's ignored,
in a way specific to what's being ignored.

**Psychological effect**: converts a passive countdown into active,
moment-to-moment pressure rather than end-of-run arithmetic.

**Examples**: FTL's rebel fleet advancing on the map (spatial, visible,
building dread before it's actually dangerous). ITB's telegraphed attacks.
DD's torchlight decay raising ambush odds the longer the party lingers.

**Failure mode**: a pure countdown is only felt near zero; for most of the
run it's background numeracy the player isn't actively responding to.

**Diagnostic test**: does the player change behavior *because of* the clock
well before it's nearly out, or only in the last few turns?

**Transferability**: already this game's strongest existing systemic idea —
`escalateOthers()` fires a distinct, specific warning every turn a bug is
left alone, and TUNING.md iteration 4 measured it roughly quadrupling the
value of careful play. It operates only at the encounter scale; the run-wide
deadline has no equivalent texture (it's a flat number until the amber
warning near the end). Left as a low-priority opportunity — the encounter
scale is where this trait actually needs to live, and it already does.

---

## 4. Game Audit

| Trait | Score | Current Evidence | Weakness | Opportunity |
|---|---:|---|---|---|
| 1. Asymmetric threats | **3/5** *(was 2/5 — corrected)* | Escalation genuinely creates decisive sequencing pressure: TUNING iteration 8 found 0.0–1.3% of tied turns occur when both bugs are already known — once the category question is settled, escalation timing always resolves to a uniquely-best action. Iteration 4 separately measured telegraphs quadrupling the value of careful play. Iteration 9 gave escalation a second axis (rate, not just presence) and measured a real, narrowly-predicted 2-point tie-rate drop exactly where predicted (the both-escalating bucket) and nowhere else. | The *variety* of threat shapes is still thin: two numeric axes (need, rate) plus one boolean (escalates or not), all layered on the same underlying mechanic. ITB/DD-style threats differ in several qualitatively different ways at once (what they damage, not just how fast); this game's threats differ in degree more than in kind. | Further axes would need genuinely new consequences, not more numbers on the existing one — a real design decision, not a quick follow-up. |
| 4. Compounding choices | **3/5** | `bestLine`/`idealDaysFor` confirm *which categories* to invest in changes the optimal line in 100% of runs, order in 40–53% (TUNING.md). | Only 2 upgrade decisions per run, 3 skills that never interact. TUNING iteration 10: within those 2 decisions, "spread to two skills" beats "stack one to Lv3" by 4.4–5.9 points measured, for both tested player types — the *depth* half of the depth-vs-breadth choice is never actually worth taking, only less costly for some players than others. | Don't add a fourth skill/currency (brief's own caution). Whether to buff Lv3 so stacking wins in some real situation, or accept it as a deliberately weaker option, is an open design call — see §8. |
| 5. Ticking-cost texture | **4/5** | `escalateOthers()` fires a specific, attributable warning every turn a bug is left alone; TUNING iteration 4 measured telegraphs quadrupling the value of careful play. | This texture exists only inside a single encounter; the run-wide deadline has no equivalent mid-run escalation signal. Attempting to add one (§8) turned out to hit the same content-symmetry issue as Change 2 — see §6. | None currently scoped; would need new, deliberately asymmetric content, not a UI change. |
| 3. Recoverable local loss | **4/5** | `blackhole()` ends the whole run on a missed deadline; `doCommand`'s miss branch never costs more than the day already spent and always yields information (`ruledOut[cat] = true`). Change 4 (§6) now shows a legible scar for a maxed-out escalation. | Change 4's exact rendering is only partially verified (see §6) — reached six other screens, not that specific one, via scripted play. | Verify Change 4 on an actual screen when practical (informational, not blocking). |
| 2. Info before commitment | **5/5** | `drawn_[project][slot]` fixed at `startRun()`, before any action; `doCommand` (`engine.cpp:334`) tests a pre-existing truth, never rolls for success. TUNING iteration 8: the ~40–60% tie rate is this trait working as intended (honest symmetric uncertainty), not a gap anywhere else. | None identified. | Preserve. Every candidate design considered in §6 was checked against this. |

**Largest leverage point, corrected**: traits 1 and 4 are now tied at 3/5,
the joint-lowest, and — after iteration 8 — for a *shared* reason: both are
capped less by any single mechanic than by the small number of independent
axes the run-level and encounter-level systems vary along (one skill build
per run; one or two numeric threat properties per bug). Trait 2 (5/5) is
not the constraint on either; it turned out to explain most of what looked
like trait 1's shortfall instead. The clearest remaining leverage, per §8,
is content variety (more differentiated threat shapes, more build-relevant
skill interaction) rather than another mechanical patch to the tie rate,
which iteration 8 shows was never the right target.

---

## 5. Highest-Leverage Opportunities

In priority order, with the reasoning that ranks them:

1. **Differentiate bugs on a second axis (stakes), not just category.**
   Cheapest possible attack on trait 1, reuses fields the solver already
   supports per-bug. *(Implemented — §6.)*
2. **Surface volatility risk at project select.** The "which project first"
   decision already matters 40% of the time (TUNING.md); the reasoning was
   that the player only saw category weighting, not which projects tend to
   carry bugs that punish delay. *(Implemented, then reverted — §6, Change
   2: every milestone-1 project escalates exactly 2/6 bugs, so there was no
   actual difference between projects for this to surface. Kept in this
   list, marked corrected, so the mistake stays visible rather than
   disappearing from the record.)*
3. **Rearchitect the exact solver for a 3-bug board.** Highest conceptual
   alignment with trait 1 (more simultaneous threats is the most direct way
   ITB/FTL/DD create triage) — attempted in a follow-up pass, solver
   rearchitected and correctness-verified. The hypothesis it was built to
   test — that more simultaneous bugs would produce finer-grained,
   in-between decision margins — was **falsified by direct measurement**,
   not left untested: `DECISION` stayed at exactly 0.0% at three bugs too.
   Not shipped as the default; see §6/§8 for the full result and what it
   implies about the actual ceiling.

---

## 6. Changes Implemented

### Change 1 — Bug stakes vary independently of escalation

**Problem being solved**: trait 1 (asymmetric threats). With only two
differentiators per bug (category, and a boolean "does it escalate"), many
board pairings were interchangeable: two non-escalating bugs of equal
progress cost are provably order-invariant (nothing changes if you delay
one), which is a real source of the measured 40% exact-tie rate.

**Design principle**: trait 1 — a threat's cost-of-neglect should differ in
*kind*, not just be present or absent.

**Behavior before**: every bug needed exactly `cfg_.progressToFix` (2) units
of progress to fix, full stop. The only thing that varied per bug was
category, readability (how easily a human reads the symptom), and whether it
escalates.

**Behavior after**: `BugDefinition` gained `baseNeed` (`src/core/types.h`),
0 meaning "use the milestone default," otherwise an explicit override. Three
bugs — one per project, one per category, all deliberately **non**-escalating
— were set to `baseNeed = 3`: `libft_strlcpy_overrun`, `gnl_read_return`,
`printf_null_string` (`src/core/content.cpp`). A board can now pair a bug
that's a *race* (escalates, cheap once found) against one that's a *slog*
(static, expensive) — two different shapes of cost on the same board, not
just "worse" vs "better."

**Important code/files**:
- `src/core/types.h` — `BugDefinition::baseNeed`, `bugBaseNeed()` helper.
- `src/core/content.cpp` — three bug entries updated.
- `src/core/engine.h` / `engine.cpp` — `needOf()` and `idealDaysFor()` now
  read per-bug base need instead of the flat constant; new public
  `Game::needFor(int bugIndex)` accessor.
- `sim/solver.h` — `setupFor()` reads per-bug base need (the exact solver
  already had a per-bug `need[2]` slot; this was a data-source fix, not a
  state-space change).
- `sim/main.cpp` — the greedy heuristic's `actionValue()` now asks the game
  for the bug's real remaining need (previously it silently assumed the flat
  constant and ignored escalation `extra` entirely — a latent inaccuracy
  fixed as a side effect, not the point of this change).
- `src/ui/app.cpp` — `drawBugPanel` already rendered `need` as an "X/Y"
  progress bar with a variable-width bar (`std::max(need, 2)` was already
  there); it needed zero layout changes, only to read the real per-bug value
  via `needFor()`.

**Tuning parameters**: `Config::milestoneDeadline` raised from 11 to 12
(`src/core/tunables.h`) to hold fairness — see the measurement below.

**Honest result, as first measured**: re-measured with `./codam-sim -n
20000`, the `turns obvious/tie/DECISION` split for `perfect` was **58.2% /
41.8% / 0.0%** — statistically the same as before this change. At the time
this was written up as "it did not move the metric it targeted," with a
guess at why (integer day-costs quantizing margins to whole-day-or-zero).

**Revised, TUNING.md iteration 8**: that guess was incomplete in an
important way. Instrumenting *why* turns tie found the tie rate is almost
entirely driven by genuine category uncertainty (a bug whose true category
is still unknown), not by bug-pairing symmetry — and **`DECISION`/tie rate
was never a metric this change could have moved**, because varying how much
progress a bug needs doesn't touch category-prior symmetry at all. This
isn't a small caveat, it changes the verdict: Change 1 wasn't tested and
found wanting at what it actually does (differentiate threat *shape*, trait
1's real job) — it was benchmarked against a metric that measures something
else (trait 2's territory) and could never have responded either way. Judged
on its actual target instead: it does give escalation-timing choices real
day-cost weight (previously a fixed, capped +1 that never differentiated),
it is free content variety, and every fairness/balance metric in TUNING.md
holds within ~2 points of the pre-change baseline once the deadline was
retuned (full comparison table in TUNING.md, "Iteration 6"). **Kept, and
on reflection should have been judged on those terms from the start.**

A follow-up pass tried the other lever this document originally proposed —
three bugs instead of two (Change 3, below) — which *also* didn't move
`DECISION`, for the identical underlying reason iteration 8 later named:
more bugs doesn't reduce category-prior symmetry either. See §8 for what
finally does explain the tie rate, and what — if anything — is worth doing
about it now that the diagnosis is corrected.

### Change 2 — Escalation risk surfaced at project select, then reverted

**Problem being solved**: trait 4/1 — the project-order decision already
changes the optimal line 40% of the time (TUNING.md), but the player only
ever saw category weighting ("usually: [MEM]■■■□□□"), never which projects
tend to carry bugs that punish delay. An "expert" simulated strategy already
implicitly exploits this (it reads pool composition to plan); a human player
had no equivalent signal.

**Design principle**: trait 2 (information before commitment) applied to
the run-level decision, not just the encounter-level one — don't ask the
player to guess something the game already knows and a stronger player would
already infer.

**Behavior originally shipped**: each project card gained an `N/6 spreads`
line — how many of that project's six possible bugs escalate if ignored —
in accent color when nonzero.

**Correction (this pass)**: reverted. Checked the actual pool data
programmatically rather than trusting the earlier reasoning: **every one of
the three milestone-1 projects escalates exactly 2 of its 6 bugs** — Libft
(`libft_split_leak`, `libft_use_after_free`), get_next_line
(`gnl_stash_leak`, `gnl_quadratic`), ft_printf (`printf_arg_leak`,
`printf_short_write`). The line always read `2/6 spreads`, for every
project, every run. It could never help differentiate projects, because
there was never a difference for it to reveal — it was accurate but
content-free, taking up a line to restate something already true of the
whole milestone. The claim in the original writeup ("reinforces informed
project-order decisions") was not checked against the actual content before
being made, and turned out false. The genuinely informative, already-varying
signal for this decision is the category-weighting bars that were already
there before this change (Libft leans MEM 3/6, get_next_line is even 2/2/2,
ft_printf leans RUN 3/6) — those are unaffected and remain the real basis
for an informed project-order choice.

**Important code/files**: `src/ui/app.cpp:drawProjectSelect` — the `N/6
spreads` computation and line removed; the category-weighting bars are
untouched.

**Tuning parameters**: none — this was, and remains, informational only,
zero balance risk in either direction.

**Why this is logged as a change, not silently undone**: the same root
cause — this milestone's three projects are deliberately symmetric in
escalation count (2/6 each) — also invalidates §8's "run-level texture for
the deadline" idea as originally phrased ("two projects still volatile, one
deadline" would, for the same reason, always describe every remaining
project identically). That item is corrected in §8 rather than left to
mislead a future pass the same way this one did.

### Change 3 — 3-bug board: built, measured, and deliberately not shipped

This was §8's own top-ranked remaining opportunity from the first pass of
this audit, followed up rather than left as a suggestion. Full log in
TUNING.md, "Iteration 7" — summarized here because it changes what this
document can honestly claim about trait 1.

**Problem being solved**: the same one Change 1 targeted and didn't move —
trait 1, measured as `DECISION` (close, genuinely contestable turns)
sitting at exactly 0.0% of all turns. The hypothesis: two simultaneous bugs
is too small a combinatorial space to produce an in-between margin; three
should do better, the same way ITB/FTL/DD's multi-threat boards do.

**What was built**: both solvers this game's fairness claims depend on were
generalized from a hard-coded 2-bug state to a real N-bug one —
`Game::searchIdeal` (the deterministic search behind the "perfect line" a
player is actually scored against) and `EncounterSolver` (the probabilistic
expectiminimax behind `lay-expert`/`coder-expert`/the turn-quality metric
itself). Both were regression-tested to reproduce the pre-change 2-bug
numbers bit-for-bit before a single 3-bug number was trusted. One real bug
was caught in the process (a self-loop from testing an already-ruled-out
category, recursing forever — AddressSanitizer found it as a stack overflow
in under a minute; without that check it would have shipped as a silent
hang). The raylib UI's encounter screen was generalized to draw N bug
panels (input handling for bug selection was already generic — `c >= '1' &&
c <= '0' + e.bugCount` in `app.cpp:handleInput` needed no change at all).

**Result, measured**: deadline retuned to 19 for fairness (`perfect` 100%).
At three bugs, `DECISION` is **still exactly 0.0%** — not reduced,
unmeasurably identical to two bugs. `tie` went *up* (59.2% vs 41.8%): a
third simultaneous bug creates more ways for several buttons to be equally,
exactly optimal, not more ways to be nearly-but-not-quite optimal. The
hypothesis is falsified, not merely untested.

**Why, corrected in TUNING.md iteration 8**: the original writeup here
attributed this to the cost model (every action is exactly one integer
day). That's true but incomplete — the deeper reason, found by
instrumenting *why* turns tie rather than just measuring that they do, is
that ties are almost entirely category-prior symmetry (a bug whose true
category is still genuinely uncertain), not bug-pairing symmetry. A third
bug adds another chance for *some* bug on the board to be in that state; it
does nothing to make any individual bug's category less uncertain. That's
also why `tie` went up rather than down — more simultaneous unknowns is
more exposure to the actual mechanism, not less.

Two secondary traits did improve (project order now changes the perfect
line 53.3% of the time, up from 39.7%; tool variety per encounter rose) —
real, but not enough on their own to justify a meaningfully slower solver
and a bigger board for a change whose stated purpose didn't land.

**Decision**: `cfg_.bugsPerBoard` stays 2, `milestoneDeadline` stays 12
(from Change 1). The generalized solver code is kept — it is correct,
tested, reusable infrastructure regardless of this particular verdict, and
`--bugs 3` is now a real, measurable experiment rather than a broken one for
whoever picks up the "project order weighs more" thread next.

### Change 4 — A close call reads as a close call in the run summary

**Problem being solved**: trait 3 (irreversible run loss, recoverable local
mistakes) was already strong, but nothing distinguished a project where a
bug's neglect fully maxed out (`extra` hit `escalationCap`) from one that
went cleanly — both looked identical on the summary screen except for the
day count, which is also affected by plenty of things that have nothing to
do with a close call (readability, tool choice).

**Design principle**: trait 3, extending an already-good pattern rather than
introducing a new one — the same "small losses are informative, not just
punishing" idea `doCommand`'s miss branch already embodies, made visible at
the run-summary scale.

**Behavior before**: `RunRecord` tracked days, grade, and project order per
project, nothing about how close any individual bug came to spreading all
the way. The summary screen's per-project row had an unused blank line
beneath it (`y+1`, between each two-row project entry).

**Behavior after**: `passProject()` (`engine.cpp`) now records the worst
`extra` any bug on that board ever reached, per project. The summary screen
(`drawSummary`, `app.cpp`) prints a short accent-colored line in that
previously blank row when a project maxed out — "a bug spread all the way
before you got to it" — using `textClipped` (not the row's existing raw
`text`) specifically so a future symptom-length change can never make this
line overflow into another project's row.

**Important code/files**: `src/core/types.h` (`RunRecord::maxExtraPerProject`),
`src/core/engine.cpp` (`passProject`), `src/ui/app.cpp` (`drawSummary`).

**Tuning parameters**: none — reads existing `escalationCap`/`telegraphs`.

**Risk**: presentation only, no rule or balance change, so it needed no
re-simulation; regression-checked anyway (`-n 20000 --quiet` reproduces the
Change 1 baseline exactly).

**Visual verification, follow-up**: this environment has no raylib, but the
project's `make web` target only needs raylib compiled for web via
emscripten — built that from source and scripted a real headless-Chromium
playthrough (login → boot → milestone start → project select → an
encounter → the upgrade screen → the blackhole ending) against the game's
default seed (`seed = 1` for a fresh session, confirmed in `app.cpp`, and
cross-checked against what `./codam-sim --dump 1` says that seed deals).
Every one of those screens rendered correctly, including Change 2's `N/6
spreads` line and the encounter's escalation warning — no overflow, no
garbled text, no console errors. The one screen this didn't reach is the
*specific* conditional line Change 4 adds: that requires actually clearing
all three projects, and several scripted attempts at genuinely correct play
(right tool, right bug, informed upgrade choice, matched against the known
seed) still blackholed with one project left — a small, honest side
confirmation that the deadline is tuned tightly enough that even
*mechanically correct* play has no slack for the inefficiency scripted
input concedes, not evidence of a bug. The close-call line itself remains
unverified on an actual screen, but it reuses the exact same
`textClipped`-into-a-blank-row pattern just proven safe on six other
screens, so the remaining risk is small and cosmetic, not structural.

### Change 5 — Escalation rate varies, not just escalation presence

**Problem being solved**: trait 1, precisely this time. TUNING.md
iteration 8 found the one place ties *should* come from bug-pairing
symmetry — a board where both remaining bugs escalate — ties the most of
any bucket (95.9%), because two identically-escalating bugs are a mirror
image of each other. That's a narrow, testable prediction: break the
symmetry *between the two rates*, not whether each bug escalates, and only
that bucket should move.

**Design principle**: trait 1's actual mechanism — "each [threat] has its
own shape of cost if ignored (how fast it worsens...)" — applied literally
for the first time. Changes 1 and 3 both targeted trait 1 without touching
what makes two escalating bugs different from each other; this one does.

**Behavior before**: every escalating bug worsened by the same fixed
amount (+1 need/turn, capped at `escalationCap`) — escalation was boolean,
present or absent, with only one shape.

**Behavior after**: `BugDefinition::escalationRate` (0 = the milestone
default of 1, else an override) — the same pattern `baseNeed` already
established for `progressToFix`. One of each project's two escalating bugs
now escalates at rate 2 (maxes out in one turn of neglect instead of two):
`libft_use_after_free`, `gnl_quadratic`, `printf_short_write` — picked for
narrative fit with symptoms that already read as sudden rather than
gradual ("crashes on the third call," "slows to a crawl, and then it
stops," "cut short"). `Game::escalateOthers`, `Game::searchIdeal`, and
`EncounterSolver::escalate` all apply a per-bug rate now, capped the same
way as before. The encounter panel distinguishes it in play: `!! spreads
FAST if you work elsewhere` for a fast bug, the plain warning otherwise.

**Important code/files**: `src/core/types.h` (`escalationRate`,
`bugEscalationRate()`), `src/core/tunables.h` (`Config::escalationRate`
default), `src/core/content.cpp` (three bug entries), `src/core/engine.cpp`
(`escalateOthers`, `searchIdeal`/`idealDaysFor`), `sim/solver.h`
(`SolverSetup::escalationRate[]`, `escalate()`, `setupFor()`),
`src/ui/app.cpp` (`drawBugPanel`'s escalation warning).

**Result, measured, exactly where predicted and nowhere else**
(TUNING.md, iteration 9): the "both bugs escalate" bucket's tie rate
dropped from 95.9% (n=4172, always same-rate before this change) to 93.9%
(n=4247, now always different-rate, since each project's pool has exactly
two escalating bugs and exactly one is fast). Every other bucket, and the
overall `obvious/tie/DECISION` split, held within noise (58.2/41.8/0.0,
unchanged) — correctly, since category-prior symmetry (iteration 8) is
untouched by this change. Win rates across all eight strategies stayed
within ~1 point with **no deadline retune needed**, unlike Change 1 —
the total worst-case escalation penalty is unchanged, only how fast it's
reached.

**Why this one is trustworthy where "partial credit" (§8) wasn't**: it
doesn't touch category priors or introduce any randomness at decision
time — trait 2 is completely untouched. It reuses an axis (escalation)
that already existed, following the exact precedent Change 1 set for a
different axis (need). And its effect was predicted narrowly *before*
being measured, then found exactly where predicted and nowhere else —
the opposite of Changes 1 and 3's pattern of a plausible-sounding
hypothesis that didn't survive contact with measurement.

**Honest scope**: the effect is small (2 points, in a bucket that is
~21% of turns) — this was never going to be a large lever, and isn't
claimed as one. Its value is that it is a *correctly targeted, fully
understood* small win, on a trait that had two previous, larger, failed
attempts behind it.

**Visual verification**: unlike Change 4, this one was actually seen
rendered. Scripted a real playthrough to a seed known (via `--dump 2`) to
draw `gnl_quadratic` — pressed `R` on an ended run to reach seed 2, solved
Libft correctly, then opened get_next_line. The panel read exactly
`!! spreads FAST if you work elsewhere` in accent color, visibly distinct
from the plain warning shown on the non-fast bug moments earlier in the
same session.

### Design options considered and rejected

| Option | Why rejected |
|---|---|
| **A second currency (stress/status)** | Exactly the kind of "add an unrelated subsystem C" the brief warns against; no evidence surfaced that this game specifically needs a second currency rather than better-differentiated use of the one it has (days). |
| **Gambled/early evaluation** | The player always has perfect, visible information about whether a board is clear (progress bars). There is no genuine uncertainty to gamble on without first hiding that state, which would directly fight trait 2 (this game's strongest trait) to shore up trait 1. Rejected on that basis. |
| **Stickiness bonus for repeating a tool** | Would counteract the measured, working "autopilot is punished" trait (`one-note`/`stubborn` both ≈0% win, TUNING.md) by rewarding the exact repetition pattern that trait exists to punish. |

### Prioritization

| Candidate | Engagement | Strategic depth | Replayability | Synergy | Implementation cost | Balance risk | Leverage |
|---|---:|---:|---:|---:|---:|---:|---:|
| Bug stakes vary | 4 | 5 | 3 | 5 | 2 | 2 | **(4+5+3+5)/(2+2) = 4.25** |
| Volatility hint at select | 2 | 2 | 1 | 3 | 1 | 1 | predicted 4.00 — **measured result: engagement/synergy scored 0, not 2/3** (§6, Change 2 correction) — cheap and low-risk is not the same as checked; the formula never asked "does this information actually vary" |
| Bugs per board 2→3 | 5 | 5 | 4 | 4 | 5 | 4 | predicted 2.00 — **measured result: engagement/strategic-depth on its actual target scored 0, not 5** (§6, Change 3); the formula's own inputs were optimistic until tested |

The formula agreed with the qualitative call on cost and risk, and got both
of those right. What it could not catch — for either the cheap change or
the expensive one — is whether the *content* actually supported the payoff
being scored. Low cost bought a fast revert instead of a fast win; it did
not buy correctness for free.

### Pre-mortem (both implemented changes)

- **Obvious dominant strategy?** Checked via `-n 20000`: tool-use split
  stayed 38–40% / 32–38% / 24–28% across strategies, no tool became dead or
  dominant.
- **Randomness without agency?** No — `baseNeed` is fixed bug-identity data,
  known once the bug is diagnosed, never rolled at decision time; trait 2 is
  untouched.
- **Harder to understand?** The existing progress-bar UI (`X/Y`) already
  scales to any need value with no layout change — a need-3 bug just reads
  `0/3` instead of `0/2`, self-explanatory.
- **Longer turns, not more interesting ones?** No new clicks, same one-tool-
  per-turn grammar.
- **Rewards grinding over mastery?** No repetition incentive was added.
- **Undermines identity?** No — reinforces "the deadline is your health bar;
  some problems genuinely take longer," which is the game's own framing.
- **Early decisions made irrelevant?** No — need-3 bugs make Lv2 (halves
  time) proportionally *more* valuable, if anything strengthening the
  upgrade decision.
- **Winning depends more on luck than adaptation?** Directly checked: full
  `-n 20000` sweep at the retuned deadline shows `perfect` at 100.0% and
  every other strategy within ~2 points of its pre-change value.
- **More complicated without being deeper?** This is the one honest caveat:
  per §6, it did **not** deepen the specific metric (`DECISION`) it targeted.
  It adds data variety and weight to escalation timing without adding a new
  rule, which is why it was kept despite that — but it should not be
  oversold as "the depth fix."

---

## 7. Expected Player Impact

- **Decision density**: `DECISION` (the "close call" bucket) is unchanged,
  measured — but the headline finding of this whole audit turned out to be
  *why*, not just *that*. Neither differentiating bug stakes (Change 1) nor
  tripling the board size (Change 3) could have moved it, because
  TUNING.md's iteration 8 traced the ~40–60% tie rate to category-prior
  symmetry (honest uncertainty), not bug-pairing symmetry — and separately
  found that sequencing decisions, once both bugs are known, essentially
  never tie at all. Net effect on density: real decisions already exist at
  the run level (unchanged) and resolve decisively at the encounter level
  whenever information allows it (stronger evidence for this than
  previously known); the remaining ties are the game correctly declining to
  manufacture a preference where the player has none. See §8 — the
  corrected conclusion is not to keep attacking this number.
- **Tension**: slightly increased inside encounters that draw a slog bug
  against a racing one — the player now has to weigh "grind the slow one
  down early" against "the fast one is about to spread," a trade-off that
  didn't exist in a symmetric 2-vs-2-progress board. Change 5 sharpens this
  further specifically on boards where both bugs escalate: one now demands
  attention in a single missed turn, the other gives a full extra turn of
  slack, a genuinely different pacing decision rather than two identical
  countdowns.
- **Player agency**: unchanged at the encounter level (per the honest result
  above); unchanged at project-select too, now that Change 2 is reverted —
  the category-weighting bars that already existed remain the genuine
  signal for that decision, this pass did not add to it.
- **Build diversity**: marginally increased — which category to level up
  now also has to weigh which of this run's bugs are slow, not only which
  category is numerically common in the remaining pool.
- **Replayability**: marginally increased by Change 1 (more distinguishable
  board states: 3 bugs now carry a "slow" tag, interacting with the existing
  6 that carry an "escalates" tag) — a minor content addition, not a
  systemic deepening. Change 3, had it shipped, would have added a
  measurable amount here too (project order matters 53.3% of the time at
  three bugs vs 39.7% at two) — the reason it wasn't shipped is that this
  gain didn't come with the decision-density gain it was actually built for,
  not that the gain isn't real.
- **Emergent stories / "one more run"**: modestly served by Change 1 (a
  "the strlcpy one nearly got away from me because I was babysitting the
  other bug" story is now mechanically possible where it wasn't); not
  meaningfully changed by Change 2 (informational only).

---

## 8. Remaining Opportunities

- **DONE, FALSIFIED, THEN EXPLAINED — Rearchitect the exact solver for a
  3-bug board.** This was this document's own top-ranked item in its first
  pass; it was followed up rather than left as a suggestion (TUNING.md,
  iteration 7; §6, Change 3). The hypothesis behind ranking it "HIGH VALUE"
  — more simultaneous bugs produces finer-grained, in-between decision
  margins — was tested directly and did not hold: `DECISION` stayed at
  0.0%. A later pass (TUNING.md iteration 8) found *why*: the tie rate is
  driven by category-prior symmetry, which board size doesn't touch. Not a
  wasted pass — it converts "we think this would help" into "we know this
  lever doesn't, and now know what actually explains the number," and the
  generalized solver is correct, tested infrastructure regardless.
- **NOT RECOMMENDED, CORRECTED — "Change what a decision margin is made
  of."** This document originally proposed, here, adding a second axis a
  close-but-wrong guess trades against (partial progress on a near-miss, a
  cheaper-but-noisier action) to break the "whole day or exactly zero"
  quantization. **Withdrawn after TUNING.md iteration 8.** The quantization
  was never the actual mechanism — almost all ties are a bug whose category
  is honestly still unknown, where any of the equally-likely tools *really
  is* equally good. That's trait 2 (info before commitment) working
  correctly, not a gap to engineer around; partial credit on a near-miss
  guess, or a probabilistic action, would both directly blur "the truth was
  already fixed, testing only reveals it," which is this game's strongest
  trait. The honest conclusion is closer to the brief's own instruction to
  "be willing to conclude an existing system is already strong": don't
  build this. If the tie rate specifically still feels too high on
  playtesting, the only lever that wouldn't fight trait 2 is the
  *readability mix* (fewer bugs authored as genuinely symmetric-uncertain)
  — but that mix was deliberately tuned for fairness in TUNING.md iteration
  2, changing it needs the same fairness re-validation that iteration went
  through, and no evidence in this audit says it's currently wrong.
- **DONE — A legible "close call" scar in the run summary.** *(Change 4,
  §6.)* Trait 3 was already strong but nothing used to distinguish a project
  that hit the full escalation cap from one that went cleanly — implemented
  as presentation only, no rule change, no re-simulation needed.
- **CORRECTED, NOT RECOMMENDED AS PHRASED — Run-level texture for the
  deadline (trait 5, extended).** The encounter-scale telegraph system works
  and is proven; the run-scale deadline is currently a flat countdown with
  only a late-game amber warning. This item originally proposed a status
  line like "two projects still volatile, one deadline" — but §6's Change 2
  correction found that every milestone-1 project escalates exactly 2 of 6
  bugs, so "still volatile" is true of every remaining project always, and a
  line built on that count would be exactly as content-free as the reverted
  `N/6 spreads` tag was. Any future attempt at this trait needs a signal
  that actually varies across remaining projects — the category-weighting
  split is the only content axis currently authored to do that — or it
  needs new content authored with deliberately asymmetric escalation counts
  per project, which is a real content-design decision, not a UI change,
  and should be scoped as one.
- **EXPERIMENTAL — Vary `baseNeed` more aggressively, or make the "slow"
  tag legible to the player before they open a board** (right now it's only
  visible once inside the encounter, via the progress bar's width). Untested
  whether surfacing it earlier changes project-select behavior meaningfully;
  would need its own measurement pass.
- **OPEN DESIGN CALL — Is Lv3 ("stack") supposed to lose, and if not, by how
  much should it win?** TUNING.md iteration 10: measured, not assumed —
  stacking one skill to Lv3 loses to spreading across two skills by 4.4–5.9
  points for both tested player types, never a win for either. Two honest
  readings, and this document isn't picking one: (a) this is a deliberately
  weaker, information-flavored safety option, consistent with the upgrade
  screen's own copy, and the cost is the accepted price — leave it; or (b)
  a "trade-off" that never actually favors one side in any tested condition
  isn't really a trade-off, and Lv3 should be buffed until it wins in at
  least some real situation. If (b): the buff needs to be small and
  targeted (e.g., only the three `baseNeed = 3` bugs from Change 1 are
  short one hit at Lv2's gain of 2 but would be exactly closed at gain 3 —
  a narrow, mechanically justified lever, not an across-the-board number
  change) and re-measured with the exact same `coder-expert` /
  `coder-expert-stack` A/B this iteration built, watching for
  overcorrection (stacking becoming the *new* dominant strategy) as
  carefully as the original undercorrection. Not attempted this pass —
  the risk of guessing the calibration wrong outweighed doing it without
  real confidence in the target magnitude.
- **NOT RECOMMENDED — A second currency/status layer, meta-progression
  between runs, skill trees, rarity, or unlocks.** No evidence surfaced in
  this audit that this game's specific weakness (trait 1, encounter-level
  decision density) is caused by lacking any of these, and `save.h` already
  states the design intent explicitly: saves are "a record, not progress...
  nothing in here may make the next run easier." This audit found no reason
  to override that.
- **NOT RECOMMENDED — Hiding board-clear state to manufacture a gamble on
  evaluation timing.** Would directly weaken trait 2 (this game's strongest
  trait, 5/5) to shore up trait 1. The cost is asymmetric: trait 2 took no
  work to earn and no work to keep, and two direct, measured attempts on
  trait 1 (Changes 1 and 3) already exist to compare any future idea
  against before reaching for something that spends a different trait to
  patch this one.
