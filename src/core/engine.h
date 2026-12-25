#pragma once

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "combat.h"
#include "content.h"
#include "daily.h"
#include "rng.h"
#include "types.h"

namespace codam {

// ============================================================================
//  The whole game, with no idea that a screen exists.
//  The raylib layer reads state and pushes Actions.  So does the headless
//  simulation harness.  They must never diverge. (spec 12)
// ============================================================================

class Game {
public:
	void startRun(const std::string &user, uint64_t seed, const Config &cfg,
	              const Loadout &loadout = Loadout());

	// --- inspection ------------------------------------------------------
	Phase              phase()      const { return phase_; }
	int                day()        const { return day_; }
	int                deadline()   const { return cfg_.milestoneDeadline + (loadout_.has(EQ_COFFEE) ? cfg_.coffeeExtraDays : 0); }
	int                daysLeft()   const { return deadline() - day_; }
	// The most a bug can spread.
	int                escalationCap() const {
		return std::max(0, cfg_.escalationCap - (loadout_.has(EQ_HEADPHONES) ? cfg_.headphonesCapReduction : 0));
	}
	const Loadout     &loadout()    const { return loadout_; }
	// The first wrong command here would cost nothing (Second Monitor).
	bool               freeMissReady() const { return loadout_.has(EQ_MONITOR) && !enc_.freeMissUsed; }
	bool               newCombat()  const { return cfg_.newCombat; }
	// New combat only.  Its clock counts commands, not days: day(), deadline()
	// and the whole record with them.
	int                untilNight() const { return cfg_.commandsPerDay - enc_.used; }
	DuelBoard              board()      const;
	// Fewest commands to win from here, knowing everything and never hacking.
	int                commandsToWin() const;
	// Deals tried before the run was one that can be won; at dealTries() the
	// attacks were taken out instead, which must be next to never.
	int                dealTries() const;
	const Config      &config()     const { return cfg_; }
	const PlayerStats &stats()      const { return stats_; }
	const std::string &user()       const { return user_; }
	int                startingSkill() const { return startingSkill_; }
	int                secondStartingSkill() const { return secondStartingSkill_; } // -1 without .zshrc
	const EncounterState &encounter() const { return enc_; }
	const RunRecord   &record()     const { return record_; }
	int  upgradesLeft()             const { return cfg_.upgradesOffered - upgradesGiven_; }
	const std::vector<int> &projectsRemaining() const { return remaining_; }
	bool runOver() const { return phase_ == PHASE_RUN_SUMMARY || phase_ == PHASE_BLACKHOLE; }

	// Progress one command of the given category would deal right now.
	int  progressFor(int category) const;
	int  baseProgress(int category) const; // without today's boost

	// Daily rules only.
	bool daily()      const { return cfg_.dailyBoost || cfg_.callIt; }
	int  boostOn(int day) const;           // the command boosted that day, or -1
	int  boostToday() const { return boostOn(day_); }
	// Its type is not on the screen yet, and `tool` (if given) not crossed out.
	bool canCall(int bug, int tool = -1) const;
	// It is, and nothing has hit it yet: the first hit does more, as after a
	// right call.  So finding out what a bug is never costs a player anything.
	bool knownFirst(int bug) const;
	Action perfectDaily() const;           // the next step of the best line
	// Total progress the given bug on the board needs, escalation included.
	int  needFor(int bugIndex) const;
	// Cheapest possible day count for this project given the levels held now.
	int  idealDaysFor(int project, const PlayerStats &st) const;
	// Cheapest total for the projects in `mask`, playing order and upgrades
	// optimally with full knowledge.  The harness uses this to ask whether a
	// decision the player is offered actually matters.
	// `firstFree` is whether `make -j` is owned; `bonus` whether the line may
	// stop to earn it.
	int  bestLine(PlayerStats st, unsigned mask, int upgradesLeft,
	              bool firstFree = false, bool bonus = false) const;
	// Days the bonus part of a project takes, knowing its category.
	int  bonusDaysFor(int project, const PlayerStats &st) const;
	bool hasBonus() const { return cfg_.bonusPart && cfg_.bugsPerBoard < 4; }
	bool firstFree() const { return firstFree_; }
	// Whether this bug can be hacked right now, whether one already is, and how
	// often this project's evaluator reads the code, in sixths.
	bool canHack(int bug) const;
	bool hackPending() const;
	int  hackOdds(int project) const { return hackOdds_[project]; }
	// Bugs a command may be aimed at: the board's, then the bonus once open.
	int  openBugs() const { return enc_.bugCount + (enc_.bonusOpen ? 1 : 0); }
	bool bonusDone() const { return enc_.bonusOpen && enc_.bugs[enc_.bugCount].fixed; }
	// The unfixed bug that keeps commands on `bug` from working, or -1.
	int  hiddenBy(int bug) const;
	// The best line for the whole run, computed at run start.  The number the
	// summary screen holds the player against.
	int  perfectDays() const { return record_.perfectDays; }
	int  drawnBug(int project, int slot) const { return drawn_[project][slot]; }
	const BugTraits &drawnTraits(int project, int slot) const { return traits_[project][slot]; }
	int  redeals() const { return redeals_; }
	// The fewest days the rest of the run can take, going only by what the
	// player can see; and whether that is already more than there are.
	int  minDaysLeft() const;
	bool lost() const {
		if (runOver()) return false;
		return day_ + (cfg_.newCombat ? minCommandsLeft() : minDaysLeft()) > deadline();
	}
	int  minCommandsLeft() const;

	// --- driving ---------------------------------------------------------
	std::vector<Action> legalActions() const;
	bool apply(const Action &a);
	void dismissBoot();      // PHASE_BOOT -> PHASE_MILESTONE_START
	void beginMilestone();   // PHASE_MILESTONE_START -> PHASE_PROJECT_SELECT

	// --- output ----------------------------------------------------------
	const std::vector<LogLine> &log() const { return log_; }
	void clearLog() { log_.clear(); }
	// Index of the first line produced by the most recent action, so the UI
	// can typewriter-reveal only what is new.
	size_t lastActionStart() const { return lastActionStart_; }
	// What the evaluator said at the most recent pass, kept so a screen that
	// is not showing the log can still show it.  Empty before the first pass.
	const std::vector<LogLine> &lastEvaluation() const { return lastEvaluation_; }

private:
	void  emit(const std::string &text, Style s = ST_NORMAL);
	void  emitBlock(const char *multiline, Style s = ST_NORMAL);
	void  emitRule();

	void  openEncounter(int project);
	void  applyLv3Passive();
	void  applyDuckPassive();
	int   gainAt(int level) const;     // progress of one hit, gear included
	void  payEvalPoints();
	void  doCommand(int tool, int bug, bool call);
	void  doStrike(int tool, int bug);        // the same, in the new combat
	void  readBoard(const DuelBoard &b);
	void  tellNight(const Strike &s);
	void  spendIdle(int commands);
	void  types(int out[2]) const;
	void  spend(int commands);
	DuelBoard openingBoard(int project, const PlayerStats &st, bool free) const;
	DuelBoard bonusBoard() const;
	int   line(const PlayerStats &st, unsigned mask, int upgradesLeft, bool free, bool bonus) const;
	int   afterBoard(const PlayerStats &st, unsigned rest, int upgradesLeft, bool free, bool bonus, int project) const;
	void  computeLeast();

	void  hintAtOthers(int target);
	void  warnIfLost();
	void  dealTraits(int attempt);
	void  planDaily();
	void  tellMorning();
	int   minDaysDaily() const;
	DailyState dailyState() const;
	unsigned remainingMask() const;
	void  openBonus();
	void  doHack(int bug);
	bool  hackCaught();
	void  boardChanged();
	void  tellAboutHacks();
	bool  hackClears() const;
	void  progressBug(int bug, int gain);
	void  escalateOthers(int spared);
	int   needOf(const BugState &b) const;
	// Fewest command-days to clear the remaining `n` (one entry per bug),
	// given each bug's progress gain and its escalation rate (0 = doesn't
	// escalate).  Works for any board size, not just two -- see
	// GAME_DESIGN_AUDIT.md, "bugs per board".
	int   searchIdeal(std::vector<int> n, std::vector<int> e, const std::vector<int> &gain,
	                  const std::vector<int> &escRate, std::vector<int> &memo,
	                  const std::vector<Link> &link, int nBucket, int eBucket) const;
	void  doEvaluate();
	void  doUpgrade(int skill);
	void  passProject();
	void  deduceCategories(BugState &b);
	bool  boardClear() const;
	bool  canStillFinish() const;
	void  checkDeadline();
	void  blackhole();
	void  finishRun();
	void  computePerfectLine();
	std::string named(const char *fmt) const;

	Config           cfg_;
	Rng              rng_;
	uint64_t         seed_          = 0;
	std::string      user_          = "student";
	Phase            phase_         = PHASE_LOGIN;
	int              day_           = 0;
	bool             overrun_       = false; // new combat: a thief took a command that was not there
	int              least_[2]      = {0, 0}, leastBonus_ = 0;
	PlayerStats      stats_;
	int              startingSkill_ = 0, secondStartingSkill_ = -1;
	Loadout          loadout_;
	int              upgradesGiven_ = 0;
	std::vector<int> remaining_;
	EncounterState   enc_;
	RunRecord        record_;
	std::vector<LogLine> log_;
	std::vector<LogLine> lastEvaluation_;
	size_t           lastActionStart_ = 0;
	int              drawn_[8][4] = {{0}};   // bugs per project, fixed at run start
	BugTraits        traits_[8][4];          // how each of them behaves this run
	int              hackOdds_[8]   = {0};
	bool             strict_[8]     = {false}; // this one reads the code
	std::shared_ptr<DailyPlanner> plan_;     // daily rules: knows this run's answers
	int              redeals_      = 0;
	bool             lostShown_    = false;
	bool             firstFree_    = false;
	bool             hackTold_     = false;
	int              cheatShown_   = 0;
	int              missVariant_  = 0;
};

} // namespace codam
