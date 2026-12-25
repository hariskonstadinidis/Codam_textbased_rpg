// The daily rules (TUNING.md, iteration 20).
//   daily [--rules] [--proof N] [--fuzz N] [--jobs J]
// --rules  what a boost and a call do, press by press.
// --proof  N dealt runs, half with gear: following the engine's best line must
//          clear on exactly the day it promises, and a second search that only
//          plays the game must not find a board that clears any sooner.
// --fuzz   random moves: nobody beats the best line without a hack, a run
//          called lost never clears, and the bookkeeping adds up.

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include "../src/core/engine.h"

using namespace codam;

static thread_local const char *gKind = "rules";
static thread_local int gRun = 0;
static std::atomic<long long> gChecks(0), gFailed(0), gBoards(0);
#define CHECK(c) check((c), __LINE__, #c)
static void check(bool ok, int line, const char *what) {
	++gChecks;
	if (ok) return;
	if (++gFailed <= 20) std::printf("FAIL daily.cpp:%d  %s  (%s run %d)\n", line, what, gKind, gRun);
}

static Game fresh(uint64_t seed, const Config &cfg = dailyConfig(), const Loadout &gear = Loadout()) {
	Game g;
	g.startRun("jdoe", seed, cfg, gear);
	g.dismissBoot();
	g.beginMilestone();
	return g;
}
static Action open(int p) { Action a; a.kind = ACT_SELECT_PROJECT; a.project = p; return a; }
static Action run(int tool, int bug, bool call = false) {
	Action a; a.kind = ACT_COMMAND; a.tool = tool; a.bug = bug; a.call = call; return a;
}
static int typeOf(const Game &g, int b) { return bugDef(g.encounter().bugs[b].def).category; }
static bool said(const Game &g, const char *what) {
	for (const LogLine &l : g.log()) if (l.text.find(what) != std::string::npos) return true;
	return false;
}

static void rules() {
	const Config cfg = dailyConfig();
	CHECK(!Config().dailyBoost && !Config().callIt && !Config().extraHealth); // today's game has none of it
	{ // and refuses a call
		Game g = fresh(3, Config());
		g.apply(open(0));
		CHECK(!g.daily() && g.boostToday() < 0 && !g.canCall(0) && !g.canCall(1));
		CHECK(!g.apply(run(0, 0, true)) && g.day() == 0);
		CHECK(!said(g, "more today"));
	}
	int seen[CAT_COUNT] = {0, 0, 0}, right = 0, wrong = 0, hidden = 0, known = 0, spread = 0, knew = 0;
	for (uint64_t seed = 1; seed <= 400; ++seed) {
		Game a = fresh(seed), b = fresh(seed);
		for (int d = 0; d < cfg.milestoneDeadline; ++d) CHECK(a.boostOn(d) == b.boostOn(d)); // dealt, not rolled
		++seen[a.boostToday()];
		a.apply(open(static_cast<int>(seed % 3)));
		CHECK(said(a, (std::string("day 1: ") + toolCommand(a.boostToday()) + " does 1 more today").c_str()));
		for (int i = 0; i < 2; ++i) {
			const int cat = typeOf(a, i), need = a.needFor(i), level = a.stats().level[cat];
			CHECK(need >= 3);
			if (a.hiddenBy(i) >= 0) { // nothing works on it, so there is nothing to bet on
				++hidden;
				CHECK(!a.canCall(i));
				Game g = a;
				CHECK(!g.apply(run(cat, i, true)));
				g.apply(run(cat, i)); // names it and does no work: no extra, and none promised
				CHECK(g.encounter().bugs[i].revealed && !g.encounter().bugs[i].hit);
				CHECK(g.encounter().bugs[i].progress == 0 && !g.knownFirst(i));
				g.apply(run(cat, i));
				CHECK(g.encounter().bugs[i].progress == 0 && !said(g, "you knew"));
				continue;
			}
			CHECK(a.canCall(i) && !a.canCall(i, TOOL_COUNT)); // no such tool
			const int plain = std::min(need, level + (a.boostToday() == cat ? 1 : 0));
			CHECK(a.progressFor(cat) == level + (a.boostToday() == cat ? 1 : 0));
			Game g = a;
			CHECK(g.apply(run(cat, i)));
			CHECK(std::min(need, g.encounter().bugs[i].progress) == plain && g.day() == 1);
			CHECK(!g.canCall(i) && g.record().calls == 0);
			if (!g.encounter().bugs[i].fixed) { ++known; Game h = g; CHECK(!h.apply(run(cat, i, true))); }
			g = a;
			CHECK(g.apply(run(cat, i, true)));
			CHECK(std::min(need, g.encounter().bugs[i].progress) == std::min(need, plain + 1));
			CHECK(g.record().calls == 1 && g.record().callsRight == 1 && said(g, "you called it"));
			++right;
			g = a;
			CHECK(g.apply(run((cat + 1) % CAT_COUNT, i, true)));
			CHECK(g.needFor(i) == need + 1 && g.encounter().bugs[i].progress == 0);
			CHECK(g.encounter().bugs[i].extra == 0); // not spreading: headphones and the cap are apart
			CHECK(g.record().calls == 1 && g.record().callsRight == 0 && said(g, "sure, and wrong"));
			{ // found out the slow way: its first hit does 1 more all the same, once
				Game h = a;
				h.apply(run((cat + 1) % CAT_COUNT, i));
				if (!h.encounter().bugs[i].revealed) h.apply(run((cat + 2) % CAT_COUNT, i));
				CHECK(h.encounter().bugs[i].revealed && h.knownFirst(i) && !h.canCall(i));
				const int one = h.progressFor(cat) + 1, was = h.encounter().bugs[i].progress;
				if (h.phase() == PHASE_ENCOUNTER && h.apply(run(cat, i))) {
					CHECK(std::min(h.needFor(i), h.encounter().bugs[i].progress) == std::min(h.needFor(i), was + one));
					CHECK(!h.knownFirst(i) && h.record().calls == 0);
					++knew;
				}
			}
			if (!g.encounter().bugs[i].revealed) { // crossed out: no second bet on it
				CHECK(g.canCall(i) && !g.canCall(i, (cat + 1) % CAT_COUNT));
				CHECK(!g.apply(run((cat + 1) % CAT_COUNT, i, true)) && g.record().calls == 1);
			}
			++wrong;
			spread += g.encounter().bugs[1 - i].extra > 0;
		}
	}
	CHECK(seen[0] > 90 && seen[1] > 90 && seen[2] > 90); // no command is favoured
	CHECK(right > 100 && wrong > 100 && hidden > 20 && known > 100 && spread > 20 && knew > 100);
	{ // a morning that costs nothing is the same morning
		for (uint64_t seed = 1; seed <= 60; ++seed) {
			Game g = fresh(seed, cfg, Loadout(1u << EQ_MONITOR));
			g.apply(open(0));
			const int i = g.hiddenBy(0) >= 0 ? 1 : 0, boost = g.boostToday();
			g.apply(run((typeOf(g, i) + 1) % CAT_COUNT, i, true));
			CHECK(g.day() == 0 && g.boostToday() == boost && g.encounter().bugs[i].misread == 1);
		}
	}
}

// The soonest a board can be cleared, by playing the game and nothing else.
static int soonest(const Game &g, int project, int limit, std::map<std::vector<int>, int> &memo) {
	if (g.phase() != PHASE_ENCOUNTER || g.encounter().project != project) return DailyPlanner::kNever;
	bool clear = true;
	std::vector<int> key(1, g.day());
	for (int i = 0; i < 2; ++i) {
		const BugState &b = g.encounter().bugs[i];
		clear = clear && b.fixed;
		key.push_back(b.fixed ? 0 : g.needFor(i) - b.progress);
		key.push_back(b.extra);
		int out = b.revealed ? 7 : 0;
		for (int c = 0; !b.revealed && c < CAT_COUNT; ++c) out |= b.ruledOut[c] << c;
		key.push_back(out + (b.hit ? 8 : 0));
	}
	key.push_back(g.encounter().commandsRun > 0);
	if (clear) return g.day();
	if (g.day() >= limit) return DailyPlanner::kNever;
	const auto it = memo.find(key);
	if (it != memo.end()) return it->second;
	int best = DailyPlanner::kNever;
	for (const Action &a : g.legalActions()) {
		if (a.kind != ACT_COMMAND && !(a.kind == ACT_EVALUATE && g.encounter().commandsRun)) continue;
		Game h = g;
		h.clearLog();
		if (h.apply(a) && (h.day() > g.day() || h.encounter().commandsRun > g.encounter().commandsRun))
			best = std::min(best, soonest(h, project, std::min(limit, best), memo));
	}
	return memo[key] = best;
}

static void proof(int i) {
	gKind = "proof"; gRun = i;
	const uint64_t seed = static_cast<uint64_t>(i) * 104729ull + 17;
	const Loadout gear(i % 2 ? static_cast<uint32_t>(Rng(mixSeed(seed, 0x6EA2)).roll(1 << EQ_COUNT)) : 0u);
	Game g = fresh(seed, dailyConfig(), gear);
	CHECK(g.redeals() < g.dealTries());
	CHECK(g.perfectDays() <= dailyConfig().milestoneDeadline);
	const int promised = g.perfectDays();
	for (int step = 0; !g.runOver() && step < 200; ++step) {
		CHECK(!g.lost());
		// (idealDaysFor() is a board without make -j.)
		if (g.phase() == PHASE_ENCOUNTER && !g.encounter().commandsRun && !g.firstFree() && i % 10 < 2) {
			std::map<std::vector<int>, int> memo;
			const int p = g.encounter().project;
			CHECK(soonest(g, p, g.deadline(), memo) == g.day() + g.idealDaysFor(p, g.stats()));
			++gBoards;
		}
		if (!g.apply(g.perfectDaily())) { CHECK(!"the best line is a legal move"); return; }
	}
	CHECK(g.record().cleared);
	CHECK(g.record().days == promised);
	int best = 0;
	for (int k = 0; k < g.record().projectsDone; ++k) {
		CHECK(g.record().perfectPerProject[k] <= g.record().daysPerProject[k]);
		best += g.record().perfectPerProject[k];
	}
	CHECK(best <= promised && g.record().calls == g.record().callsRight);
}

static void fuzz(int i) {
	gKind = "fuzz"; gRun = i;
	Rng rng(mixSeed(static_cast<uint64_t>(i), 0xDA17));
	const uint64_t seed = rng.next();
	const Loadout gear(i % 3 ? 0u : static_cast<uint32_t>(rng.roll(1 << EQ_COUNT)));
	Game g = fresh(seed, dailyConfig(), gear);
	const int skill = i % 4 ? 70 + rng.roll(31) : 0;
	bool wasLost = false;
	for (int step = 0; !g.runOver(); ++step) {
		if (step > 2000) { CHECK(!"the run ends"); return; }
		const std::vector<Action> legal = g.legalActions();
		Action a = legal[static_cast<size_t>(rng.roll(static_cast<int>(legal.size())))];
		if (rng.roll(100) < skill) a = g.perfectDaily();
		const int day = g.day(), least = g.minDaysLeft();
		if (rng.roll(8) == 0) { // anything at all, sense or not
			a = Action();
			a.kind = static_cast<ActionKind>(rng.roll(ACT_COMMAND + 4));
			a.tool = rng.roll(5) - 1; a.bug = rng.roll(5) - 1; a.project = rng.roll(5) - 1; a.skill = rng.roll(5) - 1;
			a.call = rng.roll(2) != 0;
			if (a.kind == ACT_GIVE_UP) a.kind = ACT_COMMAND;
		}
		const bool could = a.kind != ACT_COMMAND || !a.call || g.canCall(a.bug, a.tool);
		const bool done = g.apply(a);
		CHECK(!done || could);
		if (!done && !g.apply(legal[0])) { CHECK(!"a legal move is taken"); return; }
		CHECK(g.day() >= day && g.day() <= g.deadline());
		// What is still needed at least never drops by more than was done.
		if (a.kind == ACT_COMMAND && g.phase() == PHASE_ENCOUNTER && !g.encounter().bonusOpen)
			CHECK(day + least <= g.day() + g.minDaysLeft() || a.kind != ACT_COMMAND);
		wasLost = wasLost || g.lost();
		for (int b = 0; b < g.openBugs(); ++b) {
			const BugState &bs = g.encounter().bugs[b];
			CHECK(bs.extra >= 0 && bs.extra <= g.escalationCap() && bs.misread >= 0 && bs.misread <= 2);
			CHECK(bs.fixed == (bs.progress >= g.needFor(b)));
			CHECK(!bs.ruledOut[bugDef(bs.def).category]);
		}
		if (g.log().size() > 200) g.clearLog();
	}
	const RunRecord &r = g.record();
	CHECK(r.callsRight <= r.calls);
	CHECK(r.daysFixing + r.daysRuling + r.daysFailed == r.days);
	if (r.cleared) {
		CHECK(!wasLost);
		if (r.hacks == r.hacksCaught) CHECK(r.days >= g.perfectDays());
	}
}

int main(int argc, char **argv) {
	int proofs = 0, fuzzes = 0, jobs = 1;
	bool wantRules = false;
	for (int i = 1; i < argc; ++i) {
		if      (!std::strcmp(argv[i], "--rules")) wantRules = true;
		else if (!std::strcmp(argv[i], "--proof") && i + 1 < argc) proofs = std::atoi(argv[++i]);
		else if (!std::strcmp(argv[i], "--fuzz") && i + 1 < argc)  fuzzes = std::atoi(argv[++i]);
		else if (!std::strcmp(argv[i], "--jobs") && i + 1 < argc)  jobs = std::max(1, std::atoi(argv[++i]));
		else { std::fprintf(stderr, "daily: unknown option '%s'\n", argv[i]); return 2; }
	}
	if (wantRules) rules();
	std::atomic<int> next(0);
	auto work = [&]() {
		for (int i = next++; i < proofs + fuzzes; i = next++) i < proofs ? proof(i) : fuzz(i - proofs);
	};
	std::vector<std::thread> pool;
	for (int j = 1; j < jobs; ++j) pool.emplace_back(work);
	work();
	for (std::thread &t : pool) t.join();
	std::printf("daily: %lld checks, %lld failed (%d runs proved, %lld boards searched, %d random runs)\n",
	            gChecks.load(), gFailed.load(), proofs, gBoards.load(), fuzzes);
	return gFailed ? 1 : 0;
}
