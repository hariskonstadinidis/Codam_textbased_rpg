You are acting as a **principal game designer, systems designer, UX designer, and senior gameplay engineer**.

You have access to an existing game repository. Your job is to deeply understand the game that already exists, research why several highly successful systems-driven games are compelling, identify the strongest common design principles between them, audit this repository against those principles, and then intelligently implement the highest-value missing pieces.

## Reference games

Study these games in particular:

- Into the Breach
- FTL: Faster Than Light
- Mewgenics
- Darkest Dungeon

Also examine other highly successful games when useful, especially games with strong replayability, strategic decision-making, emergent systems, run-based progression, meaningful randomness, risk/reward decisions, player stories, build variety, or "one more run/turn" appeal.

Useful additional references may include games such as:

- Slay the Spire
- Balatro
- Hades
- XCOM
- The Binding of Isaac
- RimWorld
- Vampire Survivors
- Monster Train
- Inscryption
- Brotato
- Spelunky

Do NOT blindly copy mechanics from these games.

The goal is to discover **generalizable design principles** that explain why these games consistently create compelling decisions, replayability, tension, experimentation, memorable stories, and the desire to play another run.

---

# PHASE 1 — UNDERSTAND THIS GAME FIRST

Before recommending or changing anything, thoroughly inspect the repository.

Read:

- README files
- design documents
- gameplay code
- game-state systems
- progression systems
- combat systems
- economy/resources
- procedural generation
- items/abilities/characters
- UI
- save/progression systems
- configuration/data files
- tests
- TODOs/comments

Run the game if the environment allows it.

Determine:

1. What is the game's core fantasy?
2. What is the primary gameplay loop?
3. What decisions does the player repeatedly make?
4. What creates tension?
5. What resources are scarce?
6. What can the player lose?
7. What creates build variety?
8. What creates run-to-run variation?
9. What information is hidden versus known?
10. What creates short-term versus long-term goals?
11. What currently makes someone want to play another turn, encounter, level, or run?
12. Where does the experience become predictable, low-stakes, repetitive, or automatic?

Create a concise **Current Game Design Model** before moving on.

Do not assume the game's genre from superficial implementation details.

Understand what the game is trying to be.

---

# PHASE 2 — RESEARCH SUCCESSFUL GAMES

Research the reference games using reliable sources such as:

- developer interviews
- GDC talks
- postmortems
- official documentation
- reputable design analysis
- long-form player discussions/reviews when useful
- direct observation of their mechanics

Avoid shallow SEO articles.

For each major reference game, analyze:

### Core loop
What does the player repeatedly do?

### Decision structure
What makes individual decisions interesting?

### Resource pressure
What prevents obvious optimal play?

### Risk/reward
How are safe and dangerous choices presented?

### Randomness
What is randomized?

More importantly: **when does randomness occur relative to player decisions?**

Separate:

- randomness before a decision
- randomness after a decision

### Information
What does the game tell the player in advance?

What remains uncertain?

### Synergies
How do simple systems combine into surprising strategies?

### Constraints
What prevents players from simply choosing everything they want?

### Loss
How does the possibility of losing something create emotional weight?

### Recovery
Can a bad situation create interesting recovery decisions instead of simply ending the run?

### Progression
What changes:

- during a run
- between runs

### Variety
What makes two runs meaningfully different rather than cosmetically different?

### Story generation
How do mechanical systems create memorable player stories without requiring scripted narrative?

### Decision density
How frequently does the player encounter a genuinely meaningful choice?

### Pacing
How does the game alternate:

- planning
- tension
- payoff
- recovery
- escalation

### "One more..." mechanism
What specifically makes players want:

- one more turn
- one more room
- one more fight
- one more upgrade
- one more run

---

# PHASE 3 — FIND THE FIVE STRONGEST SHARED TRAITS

After studying the games, identify the **five strongest high-level design traits shared across the best examples**.

Do not choose vague concepts like:

- "fun gameplay"
- "good progression"
- "interesting mechanics"
- "replayability"

The traits must be specific enough that they can be audited and implemented.

For example, a trait might resemble:

> Players repeatedly make decisions where multiple options are attractive, but limited resources prevent taking all of them.

That is useful.

"Meaningful choices" alone is not useful.

For each of the five traits explain:

### Trait
Give it a concise name.

### Mechanism
Explain how it actually works.

### Psychological effect
Why does this keep players engaged?

### Examples
Show how at least 3 reference games implement it differently.

### Failure mode
What happens when a game lacks this trait?

### Diagnostic test
Provide concrete questions that can determine whether another game contains the trait.

### Transferability
Explain how the trait could apply to THIS game without copying the reference games.

Then rank the five traits by:

1. impact on engagement
2. impact on replayability
3. relevance to this game's genre
4. implementation complexity

---

# PHASE 4 — AUDIT THIS GAME

Now evaluate this repository against each of the five traits.

Use a score from:

0 — absent  
1 — barely present  
2 — weak  
3 — functional  
4 — strong  
5 — exceptional

Create an audit table:

| Trait | Score | Current Evidence | Weakness | Opportunity |
|---|---:|---|---|---|

Evidence must reference concrete mechanics or code already present in the repository.

Do not invent features.

Then identify the largest **design leverage points**.

A leverage point means:

> a relatively small system change capable of producing a disproportionately large improvement in decision-making, tension, variety, synergy, replayability, or player storytelling.

---

# PHASE 5 — DESIGN IMPROVEMENTS

For every trait scoring below 4, propose ways to strengthen it.

Generate several possibilities first.

For each proposed feature/change evaluate:

- Expected player impact
- Interaction with existing mechanics
- Emergent possibilities
- Development cost
- Balance risk
- UI complexity
- Content requirements
- Whether it reinforces the game's core fantasy
- Whether it makes existing content more interesting
- Whether it creates genuinely new decisions

Strongly prefer systems that **multiply the value of existing mechanics**.

Prefer:

> existing system A × existing system B = new strategic possibilities

over:

> add an unrelated new subsystem C.

Avoid feature bloat.

Avoid adding systems merely because another successful game has them.

Do NOT automatically add:

- meta progression
- roguelite unlocks
- rarity systems
- currencies
- skill trees
- random loot
- permanent upgrades

unless the analysis demonstrates that they solve a specific weakness in this game.

---

# PHASE 6 — PRIORITIZATION

Create an implementation matrix.

Score each candidate improvement from 1-5 for:

- Engagement impact
- Strategic depth
- Replayability
- Synergy with existing systems
- Player readability
- Implementation cost
- Balance risk

Calculate an approximate:

DESIGN LEVERAGE =
(Engagement + Strategic Depth + Replayability + Synergy)
/
(Implementation Cost + Balance Risk)

Use this only as a prioritization aid, not as an absolute formula.

Select the **smallest set of changes that produces the largest improvement**.

Ideally choose 1-3 changes.

Do not attempt to implement ten mediocre mechanics.

---

# PHASE 7 — PRE-MORTEM

Before coding, perform a short design pre-mortem.

For each selected improvement ask:

- Could this create an obvious dominant strategy?
- Could this increase randomness without increasing agency?
- Could this make the game harder to understand?
- Could this make turns longer without making them more interesting?
- Could this reward grinding instead of mastery?
- Could this undermine the game's identity?
- Could this create unnecessary content-production requirements?
- Could this make early-game decisions irrelevant?
- Could this make winning depend more on luck than adaptation?
- Could this make the game more complicated without becoming deeper?

Modify the design if necessary.

---

# PHASE 8 — IMPLEMENT

After the audit and design work, implement the selected improvements directly in the repository.

Rules:

1. Preserve the existing architecture when reasonable.
2. Avoid unnecessary rewrites.
3. Keep systems data-driven/configurable when appropriate.
4. Reuse existing infrastructure.
5. Keep changes modular.
6. Add comments only where they provide meaningful context.
7. Update relevant tests.
8. Add tests where new systemic behavior warrants them.
9. Run existing tests/build/linting after changes.
10. Fix regressions caused by your changes.

When implementing game-design systems, expose important tuning values through existing configuration/data structures rather than burying balance numbers throughout the code.

---

# PHASE 9 — PLAYTEST THROUGH SIMULATION

After implementation, reason through multiple hypothetical runs/player situations.

Test at minimum:

### New player
Does the system create understandable decisions?

### Skilled player
Is there room for optimization and mastery?

### Bad-luck situation
Can the player adapt?

### Strong run
Does success still contain meaningful decisions?

### Weird build
Can unusual combinations become viable or interesting?

### Repeated runs
Will the change continue producing new situations after the player understands it?

Look specifically for:

- dominant strategies
- fake choices
- automatic decisions
- snowballing
- dead upgrades
- degenerate combinations
- excessive randomness
- excessive complexity
- decisions with insufficient information

Adjust implementation where obvious problems appear.

---

# PHASE 10 — FINAL DESIGN REPORT

Create a file such as:

`GAME_DESIGN_AUDIT.md`

It should document:

## 1. Current Game

Core fantasy  
Core loop  
Current strengths  
Current weaknesses

## 2. Reference Game Findings

Concise observations from the games studied.

## 3. Five Shared Design Principles

Detailed explanation of the five strongest principles.

## 4. Game Audit

Scores and evidence.

## 5. Highest-Leverage Opportunities

What could improve the game most and why.

## 6. Changes Implemented

For each change:

- problem being solved
- design principle involved
- behavior before
- behavior after
- important code/files
- tuning parameters

## 7. Expected Player Impact

How the changes should affect:

- decision density
- tension
- player agency
- build diversity
- replayability
- emergent stories
- desire for another run

## 8. Remaining Opportunities

Rank future ideas as:

- HIGH VALUE
- PROMISING
- EXPERIMENTAL
- NOT RECOMMENDED

---

# VERY IMPORTANT DESIGN PRINCIPLES

Throughout this task follow these rules.

## Depth over complexity

Depth is:

> a small number of understandable rules creating a large decision space.

Do not confuse adding more systems with making the game deeper.

## Agency over randomness

Randomness should primarily create situations the player must solve.

Avoid randomness that simply determines whether the player succeeds.

Prefer:

RANDOMNESS → INFORMATION → PLAYER DECISION → CONSEQUENCE

over:

PLAYER DECISION → RANDOM ROLL → SUCCESS/FAILURE

unless uncertainty itself is central to the design.

## Interesting constraints

The player should frequently want multiple things but be unable to have all of them.

Look for opportunities involving:

- limited actions
- limited resources
- opportunity cost
- positional constraints
- timing constraints
- mutually exclusive rewards
- short-term versus long-term tradeoffs

## System interaction

Prefer mechanics that interact with several existing systems.

A mechanic that interacts with five existing mechanics is generally more valuable than five mechanics that interact with nothing.

## Consequences

Strong decisions change the player's future decision space.

Whenever possible create:

DECISION
↓
CONSEQUENCE
↓
NEW GAME STATE
↓
DIFFERENT FUTURE DECISIONS

rather than isolated choices whose effects disappear immediately.

## Player stories

Look for situations where players naturally tell stories such as:

"I thought the run was dead, but then..."

"I sacrificed X because..."

"I built around this weird combination..."

"I had to choose between..."

"I took a huge risk and..."

"I completely changed my strategy when..."

These are signals of strong systemic design.

---

# IMPORTANT CONSTRAINT

Do not optimize the game for literal psychological addiction or manipulative engagement.

Optimize for:

- compelling decisions
- mastery
- curiosity
- discovery
- experimentation
- tension
- strategic expression
- replayability
- memorable player stories

The goal is:

> "I want to play again because I want to explore another strategy or solve another interesting situation."

Not:

> "I am being manipulated into continuing."

---

# WORKING STYLE

Do not immediately start adding features.

Work in this order:

UNDERSTAND  
→ RESEARCH  
→ EXTRACT PRINCIPLES  
→ AUDIT  
→ GENERATE OPTIONS  
→ PRIORITIZE  
→ PRE-MORTEM  
→ IMPLEMENT  
→ TEST  
→ DOCUMENT

Be willing to conclude that an existing system is already strong and should remain unchanged.

Be willing to remove or simplify something if simplification creates stronger decisions.

Challenge your initial ideas.

The objective is not to make the game resemble Into the Breach, FTL, Mewgenics, or Darkest Dungeon.

The objective is to understand **why those games generate unusually strong decision-making and replayability**, then use those insights to make this game a stronger version of itself.