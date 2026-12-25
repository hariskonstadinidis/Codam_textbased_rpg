#pragma once

// ============================================================================
//  The daily rules' best line: the soonest a whole run can end for somebody who
//  knows every bug and every morning in advance.  A deal is only played if this
//  fits the deadline, and the summary holds the player against it.
//
//  One command is one day.  Besides commands a line may let a day pass (book an
//  evaluation that fails), because tomorrow's boost can be worth waiting for.
// ============================================================================

#include <cstdint>
#include <unordered_map>

#include "types.h"

namespace codam {

struct DailyBoard {
	int  cat[2]  = {0, 0}, need[2] = {0, 0}, rate[2] = {0, 0};
	Link link[2] = {LINK_NONE, LINK_NONE};
	int  bonusCat = 0, bonusNeed = 0;
};

// A board in play: what each bug still needs, how far it has spread, and
// whether it is still to be hit for the first time: somebody who knows every bug
// always gets the extra progress for that, by calling it if need be.
struct DailyState {
	int  n[2] = {0, 0}, e[2] = {0, 0};
	bool first[2] = {false, false};
	bool begun = false;         // a command has been run here
	bool free  = false;         // the next command costs no day
	int  day   = 0;
};

struct DailyPlan { int tool = -1, bug = 0; bool miss = false; }; // miss: a wrong command, on purpose // tool -1: let the day pass

class DailyPlanner {
public:
	static constexpr int kDays = 22; // days looked at; no deadline comes near
	static constexpr int kNever = 1000;

	DailyBoard board[3];
	int  boost[kDays + 1] = {0};   // the command boosted on each day, -1 for none
	int  gain1 = 1, gain2 = 2, boostPay = 1, callPay = 1, cap = 2, maxLevel = 3;
	bool telegraphs = true, calls = true, waits = true;
	bool freeMiss = false;         // Second Monitor: a board's first miss costs nothing

	// Soonest day the projects in `mask` can all be done, starting on `day`.
	int  finish(unsigned mask, const PlayerStats &st, int up, bool free, bool bonus, int day);
	// The same once the project just played is handed in: an upgrade comes first.
	int  after(unsigned rest, const PlayerStats &st, int up, bool free, bool bonus, int day);
	// Days, as bits, on which this board can be clear.
	uint32_t clears(int project, const PlayerStats &st, const DailyState &s);
	uint32_t bonusClears(int project, const PlayerStats &st, int need, bool first, int day);
	DailyState opening(int project, bool free, int day) const;
	// The command that keeps `target` reachable from here.
	DailyPlan toward(int project, const PlayerStats &st, const DailyState &s, int target);

private:
	int  gain(const PlayerStats &st, int cat) const { return st.level[cat] >= 2 ? gain2 : gain1; }
	void spread(int project, DailyState &s, int o) const;
	DailyState miss(int project, DailyState s, int bug) const;
	DailyState hit(int project, const PlayerStats &st, DailyState s, int bug) const;
	std::unordered_map<uint64_t, uint32_t> boards_;
	std::unordered_map<uint64_t, int> runs_;
};

} // namespace codam
