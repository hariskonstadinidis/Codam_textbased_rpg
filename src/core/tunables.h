#pragma once

// ============================================================================
//  EVERY BALANCE NUMBER IN THE GAME LIVES HERE.  (spec 10: "Tunables in one place")
//  Nothing outside this struct may invent a constant that affects play.
//  The simulation harness sweeps these; the game ships with the defaults.
// ============================================================================

namespace codam {

struct Config {
	// --- The deadline (spec 3) -------------------------------------------
	// A property of the milestone, not of the game, so milestone 2 needs no
	// new plumbing.  We ship milestone 1 only.
	int  milestoneDeadline   = 11;  // days available before the black hole
	                                // 9 was too tight: it made a perfect run
	                                // impossible on some boards.  Raised from
	                                // 11 to 12 when three bugs were authored
	                                // slower to fix (spec: bug stakes vary),
	                                // and back to 11 when valgrind began to
	                                // hint at the other bug (iteration 14).
	                                // See TUNING.md.

	// --- The board (spec 4) ----------------------------------------------
	int  bugsPerBoard        = 2;   // spec 14 q2: is 2 right, or 3?
	int  progressToFix       = 2;   // a bug dies at this much progress
	// Telegraphs (spec 4, spec 14 q5).  An escalating bug you spend a turn
	// away from needs one more unit of progress, up to this many extra.
	// Set to 0 to play the game without telegraphs at all.
	bool telegraphs          = true;
	int  escalationCap       = 2;
	// Default units of extra need added per turn of neglect, for a bug that
	// escalates.  A few bugs are authored faster (see BugDefinition), so a
	// second, independent race-vs-slog axis exists alongside baseNeed.
	int  escalationRate      = 1;

	// valgrind watches the whole program, so whatever it is aimed at it also
	// says whether each other bug is a memory one.  This is what makes "the
	// likeliest command" and "the command that tells me most" differ.
	bool valgrindHints       = true;

	// Links: on this share of projects one bug hides the other (commands on it
	// do nothing yet) or helps it (fixing one does 1 to the other).  This is
	// what makes the order matter.  TUNING.md, iterations 15 and 16.
	int  linkPercent         = 60;

	// The bonus part: a third bug, optional, once the board is clear.  It is
	// worth 125/125, and the first one also earns `make -j`: from then on the
	// first command in every project costs no day.
	bool bonusPart           = true;

	// The dirty hack: once per project, a bug with one progress to go can be
	// papered over for no days.  It gives up the bonus part, and if this
	// project's evaluator reads the code (dealt with the run, in sixths, and the
	// odds are on screen) the bug is back and the evaluation costs its day.
	// TUNING.md, iteration 17.
	bool hacks               = true;
	int  hackOdds[3]         = {2, 3, 4};

	// --- The daily rules (TUNING.md, iteration 20) -----------------------
	// Off in the shipped game; dailyConfig() turns them on together.
	// Every morning one command is boosted: a hit does this much more.  Which
	// one is dealt with the run, and shown before anything is chosen.
	bool dailyBoost          = false;
	int  boostPay            = 1;
	// A bug whose type is not on the screen yet can be called: say which
	// command finds it.  Right, the hit does more.  Wrong, the bug grows.
	// The first hit on a bug whose type is known does more by itself.
	bool callIt              = false;
	int  callPay             = 1;
	int  callCost            = 1;
	int  extraHealth         = 0;   // progress every bug needs on top

	// --- Skills (spec 5) -------------------------------------------------
	int  maxLevel            = 3;
	int  progressAtLv1       = 1;   // two hits to kill a bug
	int  progressAtLv2       = 2;   // one hit to kill a bug -- the payoff
	bool lv3RevealsCategory  = true; // spec 14 q3: does the passive trivialise?
	int  upgradesOffered     = 2;   // after project 1 and 2; the 3rd is dead

	// --- Day costs (spec 3: "every action costs exactly 1 day") ----------
	int  commandCost         = 1;
	int  evalCostOnFail      = 1;   // the evaluator sends you away, you lose a day
	int  evalCostOnPass      = 0;   // you walk out; the day was the work, not the eval
	int  cheatEvalCost       = 0;   // the -42 gag must never be able to blackhole you

	// --- The new combat (TUNING.md, iteration 18) ------------------------
	// A separate version of the game, off in the shipped one.  The numbers
	// below mean nothing while it is off; newCombatConfig() turns it on.
	// Its clock counts commands: wherever the engine says day, read command.
	bool newCombat           = false;
	int  commandsPerDay      = 2;
	int  bugHealth           = 4;    // work to fix a bug
	int  hitRight            = 2;    // work done by the command that finds it
	int  hitWrong            = 0;    // and by one that does not
	int  skillHit            = 1;    // Lv2 adds this to a hit that finds it,
	                                 // and its side effect reaches further
	int  growCap             = 2;    // the most a bug can grow
	int  shieldCap           = 2;
	int  hackReach           = 2;    // work left that a dirty hack can cover
	int  failCommands        = 1;    // what a failed evaluation costs
	int  bonusFreeCommands   = 2;    // make -j: free commands in each later project

	// --- Grades (spec 4) -------------------------------------------------
	int  gradePass           = 100;
	int  gradeFullClear      = 125; // earned by doing the bonus part too
	int  gradeCheat          = -42; // the gag

	// --- Eval Points and gear (TUNING.md, iteration 19) ------------------
	// Paid at the end of a run, won or lost.  Not in the new combat.
	int  epPerBug            = 3;   // fixed for real; a hacked one pays nothing
	int  epPerProject        = 10;
	int  epBonus125          = 5;
	int  epClearBonus        = 20;
	int  epPerUnusedDay      = 4;
	// What the gear does.  None of it changes what a run is dealt.
	int  coffeeExtraDays        = 2;
	int  headphonesCapReduction = 1;
	int  sanitizerBonusProgress = 1;

	// --- Content ---------------------------------------------------------
	int  projectsInMilestone = 3;
};

// The separate version: `make web-new`, `codam --new-combat`.
inline Config newCombatConfig() {
	Config c;
	c.newCombat         = true;
	c.milestoneDeadline = 11;    // commands, two to a day
	c.linkPercent       = 0;     // tonight's attacks take the place of links,
	c.telegraphs        = false; // of spreading,
	c.valgrindHints     = false; // and side effects that of the hint
	return c;
}

// Today's game with something new every morning: the switch in the settings.
inline Config dailyConfig() {
	Config c;
	c.milestoneDeadline = 10;
	c.dailyBoost        = true;
	c.callIt            = true;
	c.extraHealth       = 1;
	return c;
}

} // namespace codam
