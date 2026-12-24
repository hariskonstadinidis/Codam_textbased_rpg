#pragma once

// Perfect play, computed by driving the real Game::apply on a copy of the
// game.  Nothing here re-implements a rule: the engine decides what a command
// costs and does, this only searches over which one to press.

#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "../src/core/engine.h"

namespace codam {

struct BoardPlan {
	int days = 1000;        // command-days to clear the board
	std::vector<int> order; // bug index of each command, tool = its category
};

// Exhaustive search from a freshly opened encounter.
inline void searchBoard(const Game &g, std::vector<int> &path, BoardPlan &best) {
	const EncounterState &e = g.encounter();
	bool open = false;
	for (int b = 0; b < e.bugCount; ++b)
		if (!e.bugs[b].fixed) open = true;
	if (!open) {
		if (static_cast<int>(path.size()) < best.days) {
			best.days  = static_cast<int>(path.size());
			best.order = path;
		}
		return;
	}
	if (static_cast<int>(path.size()) + 1 >= best.days) return;
	for (int b = 0; b < e.bugCount; ++b) {
		if (e.bugs[b].fixed) continue;
		if (g.hiddenBy(b) >= 0) continue; // a day for nothing: never on a best line
		Game next = g;
		next.clearLog();
		Action a;
		a.kind = ACT_COMMAND;
		a.bug  = b;
		a.tool = bugDef(e.bugs[b].def).category;
		if (!next.apply(a)) continue; // tool disabled: unfixable
		path.push_back(b);
		searchBoard(next, path, best);
		path.pop_back();
	}
}

// Plays a planned board and then its bonus part for real; returns its days.
inline int bonusDaysByPlay(Game g, const BoardPlan &plan) {
	Action a;
	a.kind = ACT_COMMAND;
	for (size_t i = 0; i < plan.order.size(); ++i) {
		a.bug  = plan.order[i];
		a.tool = bugDef(g.encounter().bugs[a.bug].def).category;
		if (!g.apply(a)) return 1000;
	}
	if (!g.encounter().bonusOpen) return 1000;
	const int from = g.day();
	a.bug  = g.encounter().bugCount;
	a.tool = bugDef(g.encounter().bugs[a.bug].def).category;
	while (!g.bonusDone()) if (!g.apply(a)) return 1000;
	return g.day() - from;
}

inline int levelKey(const PlayerStats &s) {
	return s.level[0] * 100 + s.level[1] * 10 + s.level[2];
}

// The best whole-run line.  `board(project, stats)` supplies board plans.
struct RunPlan {
	int days = 100000;
	std::vector<int> projects; // order to take them
	std::vector<int> skills;   // upgrade after each project that offers one
};

// `bonus(project, stats)` supplies the days its bonus part takes, or a number
// below 0 for a plan that leaves every bonus alone.  Once one is done, the
// first command of every later project is free.
struct NoBonus { int operator()(int, const PlayerStats &) const { return -1; } };

template <class BoardFn, class BonusFn = NoBonus>
RunPlan planRun(const Config &cfg, BoardFn &board, PlayerStats st, unsigned mask,
                int upgrades, BonusFn bonus = BonusFn(), bool firstFree = false) {
	RunPlan best;
	if (mask == 0) {
		best.days = 0;
		return best;
	}
	for (int p = 0; p < milestone1ProjectCount(); ++p) {
		if (!(mask & (1u << p))) continue;
		const unsigned rest = mask & ~(1u << p);
		const int extra = rest && !firstFree ? bonus(p, st) : -1;
		for (int b = 0; b < (extra >= 0 ? 2 : 1); ++b) {
		const int here = board(p, st).days + cfg.evalCostOnPass - (firstFree ? 1 : 0) + (b ? extra : 0);
		const bool ff = firstFree || b;
		bool offered = false;
		if (rest && upgrades > 0) {
			for (int s = 0; s < CAT_COUNT; ++s) {
				if (st.level[s] >= cfg.maxLevel) continue;
				offered = true;
				PlayerStats st2 = st;
				st2.level[s]++;
				RunPlan r = planRun(cfg, board, st2, rest, upgrades - 1, bonus, ff);
				if (here + r.days < best.days) {
					best = r;
					best.days += here;
					best.projects.insert(best.projects.begin(), p);
					best.skills.insert(best.skills.begin(), s);
				}
			}
		}
		if (!offered) {
			RunPlan r = planRun(cfg, board, st, rest, upgrades, bonus, ff);
			if (here + r.days < best.days) {
				best = r;
				best.days += here;
				best.projects.insert(best.projects.begin(), p);
			}
		}
		}
	}
	return best;
}

} // namespace codam
