#include "daily.h"

#include <algorithm>

#include "engine.h"

namespace codam {

DailyState DailyPlanner::opening(int project, bool free, int day) const {
	const DailyBoard &b = board[project];
	DailyState s;
	for (int i = 0; i < 2; ++i) {
		s.n[i]    = b.need[i];
		s.first[i] = calls;
	}
	s.free = free;
	s.day  = day;
	return s;
}

// Bug `o` was left alone for a command.
void DailyPlanner::spread(int project, DailyState &s, int o) const {
	const int rate = board[project].rate[o];
	if (!telegraphs || s.n[o] <= 0 || rate <= 0 || s.e[o] >= cap) return;
	const int worse = std::min(rate, cap - s.e[o]);
	s.n[o] += worse;
	s.e[o] += worse;
}

// An evaluation only lets a day pass once a command has been run, so a line that
// wants to wait before its first hit has to open with a wrong command.
DailyState DailyPlanner::miss(int project, DailyState s, int i) const {
	if (!freeMiss) {
		spread(project, s, 1 - i);
		s.day += !s.free;
	}
	s.free  = false;
	s.begun = true;
	return s;
}

DailyState DailyPlanner::hit(int project, const PlayerStats &st, DailyState s, int i) const {
	const DailyBoard &b = board[project];
	const int o = 1 - i, cat = b.cat[i];
	s.n[i] = std::max(0, s.n[i] - gain(st, cat) - (boost[s.day] == cat ? boostPay : 0) - (s.first[i] ? callPay : 0));
	s.first[i] = false;
	if (!s.n[i] && b.link[i] == LINK_HELPS && s.n[o] > 0) --s.n[o];
	spread(project, s, o);
	s.day += !s.free;
	s.free = false;
	s.begun = true;
	return s;
}

uint32_t DailyPlanner::clears(int project, const PlayerStats &st, const DailyState &s) {
	if (s.day > kDays) return 0;
	if (s.n[0] <= 0 && s.n[1] <= 0) return 1u << s.day;
	if (s.day >= kDays) return 0;
	const DailyBoard &b = board[project];
	uint64_t key = static_cast<uint64_t>(project);
	// All that a skill level changes on a board.
	for (int i = 0; i < 2; ++i) key = key * 2 + (st.level[b.cat[i]] >= 2);
	for (int i = 0; i < 2; ++i) key = ((key * 16 + static_cast<uint64_t>(s.n[i])) * 8 + static_cast<uint64_t>(s.e[i])) * 2 + s.first[i];
	key = ((key * 2 + s.begun) * 2 + s.free) * 32 + static_cast<uint64_t>(s.day);
	const auto it = boards_.find(key);
	if (it != boards_.end()) return it->second;
	uint32_t days = 0;
	for (int i = 0; i < 2; ++i) {
		if (s.n[i] <= 0 || (s.n[1 - i] > 0 && b.link[1 - i] == LINK_HIDES)) continue;
		days |= clears(project, st, hit(project, st, s, i));
	}
	if (waits && s.begun) {
		DailyState t = s;
		++t.day;
		days |= clears(project, st, t);
	}
	for (int i = 0; waits && !s.begun && i < 2; ++i)
		if (s.n[i] > 0) days |= clears(project, st, miss(project, s, i));
	return boards_[key] = days;
}

uint32_t DailyPlanner::bonusClears(int project, const PlayerStats &st, int need, bool first, int day) {
	if (day > kDays) return 0;
	if (need <= 0) return 1u << day;
	if (day >= kDays) return 0;
	const int cat = board[project].bonusCat;
	const int one = gain(st, cat) + (boost[day] == cat ? boostPay : 0);
	uint32_t days = bonusClears(project, st, need - one - (first ? callPay : 0), false, day + 1);
	if (waits) days |= day + 1 < kDays && day < 20 ? bonusClears(project, st, need, first, day + 1) : 0;
	return days;
}

int DailyPlanner::after(unsigned rest, const PlayerStats &st, int up, bool free, bool bonus, int day) {
	if (!rest) return day;
	int best = kNever;
	bool any = false;
	for (int s = 0; up > 0 && s < CAT_COUNT; ++s) {
		if (st.level[s] >= maxLevel) continue;
		any = true;
		PlayerStats better = st;
		++better.level[s];
		best = std::min(best, finish(rest, better, up - 1, free, bonus, day));
	}
	return any ? best : finish(rest, st, up, free, bonus, day);
}

int DailyPlanner::finish(unsigned mask, const PlayerStats &st, int up, bool free, bool bonus, int day) {
	if (!mask) return day;
	if (day >= kDays) return kNever;
	uint64_t key = mask;
	for (int c = 0; c < CAT_COUNT; ++c) key = key * 4 + static_cast<uint64_t>(st.level[c]);
	key = (((key * 8 + static_cast<uint64_t>(up)) * 2 + free) * 2 + bonus) * 32 + static_cast<uint64_t>(day);
	const auto it = runs_.find(key);
	if (it != runs_.end()) return it->second;
	int best = kNever;
	for (int p = 0; p < 3; ++p) {
		if (!(mask >> p & 1)) continue;
		const unsigned rest = mask & ~(1u << p);
		const uint32_t days = clears(p, st, opening(p, free, day));
		if (!days) continue;
		const int first = __builtin_ctz(days);
		if (!rest) { best = std::min(best, first); continue; }
		// Three days of waiting would never come back.
		for (int c = first; c < std::min(first + 4, kDays); ++c) {
			if (!(days >> c & 1)) continue;
			if (c < best) best = std::min(best, after(rest, st, up, free, bonus, c));
			if (!bonus || free) continue;
			const uint32_t done = bonusClears(p, st, board[p].bonusNeed, calls, c);
			const int soon = done ? __builtin_ctz(done) : kDays;
			for (int d = soon; d < std::min(soon + 4, kDays); ++d)
				if ((done >> d & 1) && d < best) best = std::min(best, after(rest, st, up, true, bonus, d));
		}
	}
	return runs_[key] = best;
}

DailyPlan DailyPlanner::toward(int project, const PlayerStats &st, const DailyState &s, int target) {
	const DailyBoard &b = board[project];
	DailyPlan p;
	for (int i = 0; i < 2; ++i) {
		if (s.n[i] <= 0 || (s.n[1 - i] > 0 && b.link[1 - i] == LINK_HIDES)) continue;
		if (!(clears(project, st, hit(project, st, s, i)) >> target & 1)) continue;
		p.tool = b.cat[i];
		p.bug  = i;
		return p;
	}
	for (int i = 0; waits && !s.begun && i < 2; ++i) {
		if (s.n[i] <= 0 || !(clears(project, st, miss(project, s, i)) >> target & 1)) continue;
		p.tool = (b.cat[i] + 1) % CAT_COUNT;
		p.bug  = i;
		p.miss = true;
		return p;
	}
	return p;
}

// ---------------------------------------------------------------------------
//  The daily rules, engine side
// ---------------------------------------------------------------------------

int Game::boostOn(int day) const {
	if (!cfg_.dailyBoost) return -1;
	return Rng(mixSeed(seed_, 0xDA1000 + static_cast<uint64_t>(day))).roll(TOOL_COUNT);
}

bool Game::knownFirst(int bug) const {
	if (!cfg_.callIt || phase_ != PHASE_ENCOUNTER || bug < 0 || bug >= openBugs()) return false;
	const BugState &b = enc_.bugs[bug];
	return !b.fixed && b.revealed && !b.hit && hiddenBy(bug) < 0;
}

// A call is a bet, so there has to be something left to be wrong about.
bool Game::canCall(int bug, int tool) const {
	if (!cfg_.callIt || phase_ != PHASE_ENCOUNTER || bug < 0 || bug >= openBugs()) return false;
	const BugState &b = enc_.bugs[bug];
	return !b.fixed && !b.revealed && hiddenBy(bug) < 0 && tool < TOOL_COUNT && (tool < 0 || !b.ruledOut[toolCategory(tool)]);
}

void Game::tellMorning() {
	const int t = boostToday();
	if (t < 0 || runOver() || daysLeft() <= 0) return;
	emit("-> day " + std::to_string(day_ + 1) + ": " + toolCommand(t) + " does " + std::to_string(cfg_.boostPay) +
	     " more today.", ST_NORMAL);
}

void Game::planDaily() {
	plan_ = std::make_shared<DailyPlanner>();
	DailyPlanner &d = *plan_;
	for (int p = 0; p < milestone1ProjectCount(); ++p) {
		DailyBoard &b = d.board[p];
		for (int i = 0; i < 2; ++i) {
			b.cat[i]  = bugDef(drawn_[p][i]).category;
			b.need[i] = traits_[p][i].need;
			b.rate[i] = traits_[p][i].rate;
			b.link[i] = traits_[p][i].link;
		}
		b.bonusCat  = hasBonus() ? bugDef(drawn_[p][2]).category : 0;
		b.bonusNeed = cfg_.progressToFix + cfg_.extraHealth;
	}
	for (int i = 0; i <= DailyPlanner::kDays; ++i) d.boost[i] = boostOn(i);
	d.gain1 = gainAt(1);
	d.gain2 = gainAt(2);
	d.boostPay = cfg_.boostPay;
	d.callPay  = cfg_.callPay;
	d.calls    = cfg_.callIt;
	d.waits    = cfg_.evalCostOnFail > 0;
	d.freeMiss = loadout_.has(EQ_MONITOR);
	d.cap      = escalationCap();
	d.maxLevel = cfg_.maxLevel;
	d.telegraphs = cfg_.telegraphs;
}

unsigned Game::remainingMask() const {
	unsigned m = 0;
	for (int p : remaining_) m |= 1u << p;
	return m;
}

DailyState Game::dailyState() const {
	DailyState s;
	for (int i = 0; i < 2; ++i) {
		const BugState &b = enc_.bugs[i];
		s.n[i] = b.fixed ? 0 : needOf(b) - b.progress;
		s.e[i] = b.extra;
		s.first[i] = cfg_.callIt && !b.fixed && !b.hit;
	}
	s.begun = enc_.commandsRun > 0;
	s.free  = firstFree_ && !s.begun;
	s.day   = day_;
	return s;
}

Action Game::perfectDaily() const {
	DailyPlanner &d = *plan_;
	const unsigned mask = remainingMask();
	const int up = upgradesLeft();
	Action a;
	int best = DailyPlanner::kNever + 1;
	if (phase_ == PHASE_PROJECT_SELECT) {
		a.kind = ACT_SELECT_PROJECT;
		for (int p : remaining_) {
			const unsigned rest = mask & ~(1u << p);
			const uint32_t days = d.clears(p, stats_, d.opening(p, firstFree_, day_));
			for (int c = 0; c < DailyPlanner::kDays; ++c) {
				if (!(days >> c & 1)) continue;
				int v = d.after(rest, stats_, up, firstFree_, hasBonus(), c);
				if (rest && !firstFree_ && hasBonus()) {
					const uint32_t done = d.bonusClears(p, stats_, d.board[p].bonusNeed, d.calls, c);
					for (int e = c; e < DailyPlanner::kDays; ++e)
						if (done >> e & 1) v = std::min(v, d.after(rest, stats_, up, true, true, e));
				}
				if (v < best) { best = v; a.project = p; }
			}
		}
		return a;
	}
	if (phase_ == PHASE_UPGRADE) {
		a.kind = ACT_UPGRADE;
		for (int s = 0; s < CAT_COUNT; ++s) {
			if (stats_.level[s] >= cfg_.maxLevel) continue;
			PlayerStats st = stats_;
			++st.level[s];
			const int v = d.finish(mask, st, up - 1, firstFree_, hasBonus(), day_);
			if (v < best) { best = v; a.skill = s; }
		}
		return a;
	}
	const int p = enc_.project;
	const unsigned rest = mask & ~(1u << p);
	const bool earns = rest && !firstFree_ && hasBonus() && !enc_.hackUsed;
	a.kind = ACT_EVALUATE;
	if (boardClear()) {
		if (!earns || !enc_.bonusOpen || bonusDone()) return a;
		const BugState &b = enc_.bugs[enc_.bugCount];
		const int now = d.after(rest, stats_, up, false, true, day_), left = needOf(b) - b.progress;
		const uint32_t done = d.bonusClears(p, stats_, left, d.calls && !b.hit, day_);
		int target = -1;
		best = now;
		for (int e = day_; e < DailyPlanner::kDays; ++e)
			if (done >> e & 1) {
				const int v = d.after(rest, stats_, up, true, true, e);
				if (v < best) { best = v; target = e; }
			}
		if (target < 0) return a;
		a.kind = ACT_COMMAND;
		a.bug  = enc_.bugCount;
		const int cat = d.board[p].bonusCat;
		const int first = d.calls && !b.hit ? cfg_.callPay : 0;
		if (d.bonusClears(p, stats_, left - progressFor(cat) - first, false, day_ + 1) >> target & 1) {
			a.tool = cat;
			a.call = canCall(a.bug);
			return a;
		}
		a.tool = (cat + 1) % CAT_COUNT; // wait: the same dead end every time
		return a;
	}
	const DailyState s = dailyState();
	const uint32_t days = d.clears(p, stats_, s);
	int target = -1;
	for (int c = day_; c < DailyPlanner::kDays; ++c) {
		if (!(days >> c & 1)) continue;
		int v = d.after(rest, stats_, up, firstFree_, hasBonus(), c);
		if (earns) {
			const uint32_t done = d.bonusClears(p, stats_, d.board[p].bonusNeed, d.calls, c);
			for (int e = c; e < DailyPlanner::kDays; ++e)
				if (done >> e & 1) v = std::min(v, d.after(rest, stats_, up, true, true, e));
		}
		if (v < best) { best = v; target = c; }
	}
	if (target < 0) return a;
	const DailyPlan next = d.toward(p, stats_, s, target);
	if (next.tool < 0) return a;
	a.kind = ACT_COMMAND;
	a.tool = next.tool;
	a.bug  = next.bug;
	a.call = !next.miss && canCall(a.bug);
	return a;
}

// Goes only by what is on the screen, so it assumes the best about the rest:
// every coming morning boosts the right command, and every call is right.
int Game::minDaysDaily() const {
	const int boost = cfg_.dailyBoost ? cfg_.boostPay : 0, call = cfg_.callIt ? cfg_.callPay : 0;
	const auto daysFor = [&](int work, int gain, bool first) {
		return (std::max(1, work - (first ? call : 0)) + gain - 1) / gain;
	};
	int days = 0, untouched = static_cast<int>(remaining_.size());
	if (phase_ == PHASE_ENCOUNTER) {
		--untouched;
		for (int i = 0; i < enc_.bugCount; ++i) {
			const BugState &b = enc_.bugs[i];
			if (b.fixed) continue;
			int gain = 1;
			for (int c = 0; c < CAT_COUNT; ++c)
				if (b.revealed ? c == bugDef(b.def).category : !b.ruledOut[c])
					gain = std::max(gain, baseProgress(c));
			int work = needOf(b) - b.progress;
			for (int j = 0; j < enc_.bugCount; ++j)
				if (j != i && !enc_.bugs[j].fixed && enc_.bugs[j].traits.link == LINK_HELPS) --work;
			if (work > 0) days += daysFor(work, gain + boost, !b.hit);
		}
		if (firstFree_ && enc_.commandsRun == 0) days = std::max(0, days - 1);
		if (cfg_.hacks && !enc_.hackUsed) days = std::max(0, days - 1);
	}
	const int bug = daysFor(cfg_.progressToFix + cfg_.extraHealth, std::max(gainAt(1), gainAt(2)) + boost, true);
	days += untouched * (cfg_.bugsPerBoard * bug - (cfg_.hacks ? 1 : 0));
	const int later = phase_ == PHASE_ENCOUNTER ? untouched : untouched - 1;
	if (firstFree_)      days -= untouched;
	else if (hasBonus()) days -= std::max(0, later - bug);
	return std::max(0, days);
}

} // namespace codam
