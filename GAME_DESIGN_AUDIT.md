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

**Transferability**: this is a near-exact restatement, from an external
lens, of what TUNING.md's own solver-based metric already found: ~40% of
turns are *exact* ties. The two axes that exist to differentiate bugs
(category, and whether they escalate) collapse to interchangeable pairings
often enough that "which bug first" is frequently a coin flip. See §4/§6.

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

**Transferability**: already strong here. No trait in this audit
recommends touching this — every candidate design considered in §6 was
checked against *not* breaking it (see the rejection of the "eval gamble"
idea).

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
| 1. Asymmetric threats | **2/5** | Escalation is a single boolean (`BugDefinition.escalates`); progress-to-fix was one flat constant (`cfg_.progressToFix`) for every bug regardless of category or readability. Solver-measured: ~40% of turns are exact ties (`sim/main.cpp:measureTurn`, TUNING.md baseline). | Two co-present bugs are frequently interchangeable in cost and shape, so "which first" collapses to a coin flip almost as often as it's a real decision. | Give bugs a second, independent stakes axis so pairings aren't symmetric by default. *(Implemented, §6 — with an honest limit on how far it moved the actual metric; see §6.)* |
| 4. Compounding choices | **3/5** | `bestLine`/`idealDaysFor` confirm upgrade choice changes the optimal line in 100% of runs, order in 40% (TUNING.md). But only 2 upgrade decisions exist per run, across 3 skills that never interact (`doUpgrade`, `engine.cpp:450`, only touches `stats_.level[skill]`). | The "build space" is tiny: `startingSkill × upgrade1 × upgrade2`, no combinatorics between skills. | Don't add a fourth skill/currency (the brief explicitly warns against this without a demonstrated need). Let §6's stakes-variance change deepen what an upgrade choice *means* instead. |
| 5. Ticking-cost texture | **4/5** | `escalateOthers()` fires a specific, attributable warning every turn a bug is left alone; TUNING iteration 4 measured telegraphs quadrupling the value of careful play. | This texture exists only inside a single encounter; the run-wide deadline has no equivalent mid-run escalation signal. | Low priority — the trait already lives where it matters most (the encounter). |
| 3. Recoverable local loss | **4/5** | `blackhole()` ends the whole run on a missed deadline; `doCommand`'s miss branch never costs more than the day already spent and always yields information (`ruledOut[cat] = true`). | No run currently shows a legible "scar" from a close call short of failure — a near-miss project looks identical to a clean one except for day count. | Low priority optional extension (§8). |
| 2. Info before commitment | **5/5** | `drawn_[project][slot]` fixed at `startRun()`, before any action; `doCommand` (`engine.cpp:334`) tests a pre-existing truth, never rolls for success. | None identified. | Preserve. Every candidate change in §6 was checked against this. |

**Largest leverage point**: trait 1. It's the lowest score, it's the same
weakness TUNING.md's own framework independently flagged as this build's
worst trait ("Meaningful decisions", 3/5, "next iteration targets this"),
and — critically — the fields needed to address it (a numeric per-bug
"need") were already latent in the data model (`BugState.extra` already
proved per-bug numeric variance works; `needOf()` already composed it).

---

## 5. Highest-Leverage Opportunities

In priority order, with the reasoning that ranks them:

1. **Differentiate bugs on a second axis (stakes), not just category.**
   Cheapest possible attack on trait 1, reuses fields the solver already
   supports per-bug. *(Implemented — §6.)*
2. **Surface volatility risk at project select.** The "which project first"
   decision already matters 40% of the time (TUNING.md); the player
   currently only sees category weighting, not which projects tend to carry
   bugs that punish delay. Free information, no rule change. *(Implemented
   — §6.)*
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

**Honest result** (this is the part that matters): re-measured with
`./codam-sim -n 20000`, the `turns obvious/tie/DECISION` split for `perfect`
is **58.2% / 41.8% / 0.0%** — statistically the same as before this change.
**It did not move the metric it targeted.** The reason, diagnosed by looking
at the actual margins the solver reports: with 2 bugs and 3 categories, a
distinguishable best-vs-second-best margin is almost always exactly one
whole day (two integer-day plans differing by a full turn) or exactly zero
(symmetric prior, truly interchangeable) — there's rarely a probability mix
fine enough to land *between* those. Varying how much progress a bug needs
shifts *which* whole-day plan wins; it doesn't add that fineness. **Kept
anyway**, because it's free content variety, it gives escalation-timing
choices real day-cost weight (previously a fixed, capped +1 that never
differentiated), and — once the deadline was retuned — every fairness/
balance metric in TUNING.md holds within ~2 points of the pre-change
baseline (full comparison table in TUNING.md, "Iteration 6"). A follow-up
pass tried the other obvious lever (three bugs instead of two — Change 3
below) and it didn't move `DECISION` either; see §8 for what that implies
about where the real fix would have to live.

### Change 2 — Escalation risk surfaced at project select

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

**Behavior before**: `drawProjectSelect` (`src/ui/app.cpp`) showed only a
per-category bug-count bar per project.

**Behavior after**: each project card also shows `N/6 spreads` — how many of
that project's six possible bugs escalate if ignored — in accent color when
nonzero. Purely informational; changes no rule, no `Game` state, no solver
input, so it carries zero balance risk and needed no re-simulation (the
simulated strategies already had this information implicitly; only the
human-facing screen was behind them).

**Important code/files**: `src/ui/app.cpp:drawProjectSelect` only.

**Tuning parameters**: none.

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
hypothesis is falsified, not merely untested. Reasoning in TUNING.md
iteration 7: every action costs exactly one integer day, so a real margin
between two distinguishable plans is essentially always a whole day apart or
exactly zero — that is a property of the cost model, not of board size.
Two secondary traits did improve (project order now changes the perfect
line 53.3% of the time, up from 39.7%; tool variety per encounter rose) —
real, but not enough on their own to justify a meaningfully slower solver
and a bigger board for a change whose stated purpose didn't land.

**Decision**: `cfg_.bugsPerBoard` stays 2, `milestoneDeadline` stays 12
(from Change 1). The generalized solver code is kept — it is correct,
tested, reusable infrastructure regardless of this particular verdict, and
`--bugs 3` is now a real, measurable experiment rather than a broken one for
whoever picks up the "project order weighs more" thread next.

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
| Volatility hint at select | 2 | 2 | 1 | 3 | 1 | 1 | **(2+2+1+3)/(1+1) = 4.00** |
| Bugs per board 2→3 | 5 | 5 | 4 | 4 | 5 | 4 | predicted 2.00 — **measured result: engagement/strategic-depth on its actual target scored 0, not 5** (§6, Change 3); the formula's own inputs were optimistic until tested |

The formula agrees with the qualitative call in §6: the two cheap,
low-risk, reuse-what-exists changes score higher than the conceptually
bigger but expensive, risky one — which is why only the first two shipped
this pass.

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

- **Decision density**: unchanged, measured — twice now. Neither
  differentiating bug stakes (Change 1) nor tripling the board size (Change
  3) moved `DECISION` off exactly 0.0%. This is the headline honest finding
  of this whole audit: the cost model (uniform, integer, one day per action)
  looks like the actual ceiling on this metric, not board composition or
  size. See §8 for what a genuine next attempt would need to change instead.
- **Tension**: slightly increased inside encounters that draw a slog bug
  against a racing one — the player now has to weigh "grind the slow one
  down early" against "the fast one is about to spread," a trade-off that
  didn't exist in a symmetric 2-vs-2-progress board.
- **Player agency**: unchanged at the encounter level (per the honest
  result above); marginally increased at the project-select level (Change
  2 gives real signal for a decision already proven to matter 40% of runs).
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

- **DONE, FALSIFIED — Rearchitect the exact solver for a 3-bug board.**
  This was this document's own top-ranked item in its first pass; it was
  followed up rather than left as a suggestion (TUNING.md, iteration 7; §6,
  Change 3). The solver was correctly generalized and the specific
  hypothesis behind ranking it "HIGH VALUE" — more simultaneous bugs
  produces finer-grained, in-between decision margins — was tested directly
  and did not hold: `DECISION` stayed at 0.0%. Not a wasted pass: it
  converts "we think this would help" into "we know this specific lever
  doesn't," which is worth more than the reasoning alone, and the
  generalized solver is now correct, tested infrastructure for whoever
  wants to pull a different thread from it (see the next item).
- **HIGH VALUE, UNTRIED — Change what a decision margin is made of, not how
  many bugs generate it.** The actual conclusion of Change 3: this game's
  margins quantize to "a whole day apart" or "exactly zero" because every
  action costs exactly one integer day, regardless of board size. A genuine
  fix needs a second axis a close-but-wrong guess trades against — not a
  new currency (§8 still recommends against that), but something like a
  guess that can be *partially* right (partial progress on a near-miss
  category) or a cost that isn't uniformly one day (an action that's cheaper
  but noisier). This is speculative and unbuilt; it would need its own
  pre-mortem and its own honest measurement pass before being trusted, the
  same way Changes 1 and 3 were — not assumed to work because it sounds
  plausible, which is exactly the mistake Change 3's initial ranking made.
- **PROMISING — A legible "close call" scar in the run summary.** Trait 3 is
  already strong, but nothing currently distinguishes a project that nearly
  hit the escalation cap from one that went cleanly. A one-line callout
  ("bug 2 nearly got away from you — 1 more turn ignored and it would have
  cost you a day") would cost little and sharpen an already-good trait
  further. Low risk because it's presentation, not a new rule.
- **PROMISING — Run-level texture for the deadline (trait 5, extended).**
  The encounter-scale telegraph system works and is proven; the run-scale
  deadline is currently a flat countdown with only a late-game amber warning.
  Something as small as a status line acknowledging "two projects still
  volatile, one deadline" could extend the same principle upward without a
  new subsystem.
- **EXPERIMENTAL — Vary `baseNeed` more aggressively, or make the "slow"
  tag legible to the player before they open a board** (right now it's only
  visible once inside the encounter, via the progress bar's width). Untested
  whether surfacing it earlier changes project-select behavior meaningfully;
  would need its own measurement pass.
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
