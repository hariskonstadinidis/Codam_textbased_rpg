// The new combat, checked in one program:
//   combat [--rules] [--proof N] [--fuzz N] [--seed-offset N] [--jobs N]
// rules  each rule by hand, through Game::apply
// proof  N dealt runs: every one can be won, the promised best line is there
//        when played, no search over the game itself finds a better one, and
//        nobody is told "lost" while it is not
// fuzz   N runs of random moves with invariants

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "../src/core/engine.h"

using namespace codam;

static std::atomic<long long> g_checks(0), g_fails(0);
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_fails; \
	std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static Action act(ActionKind k, int a = 0, int b = 0) {
	Action x;
	x.kind = k;
	if (k == ACT_COMMAND) { x.tool = a; x.bug = b; }
	if (k == ACT_HACK) x.bug = a;
	if (k == ACT_SELECT_PROJECT) x.project = a;
	if (k == ACT_UPGRADE) x.skill = a;
	return x;
}

static Game fresh(uint64_t seed) {
	Game g;
	g.startRun("jdoe", seed, newCombatConfig());
	g.dismissBoot();
	g.beginMilestone();
	return g;
}

static int typeOf(const Game &g, int bug) { return bugDef(g.encounter().bugs[bug].def).category; }
static int workLeft(const Game &g, int bug) {
	return g.encounter().bugs[bug].fixed ? 0 : g.needFor(bug) - g.encounter().bugs[bug].progress;
}

// --- rules -------------------------------------------------------------------

// A first board with these two attacks and types; none of them at Lv2 if `plain`.
static Game board(int t0, int t1, Attack a0, Attack a1, int lv2 = -1) {
	for (uint64_t s = 1; s < 60000; ++s) {
		Game g = fresh(s);
		if (lv2 >= 0 ? g.startingSkill() != lv2 : g.startingSkill() == t0 || g.startingSkill() == t1) continue;
		for (int p = 0; p < milestone1ProjectCount(); ++p) {
			Game h = g;
			h.apply(act(ACT_SELECT_PROJECT, p));
			const EncounterState &e = h.encounter();
			if (typeOf(h, 0) == t0 && typeOf(h, 1) == t1 && e.bugs[0].traits.attack == a0 &&
			    e.bugs[1].traits.attack == a1) return h;
		}
	}
	std::printf("FAIL no such board\n");
	std::exit(1);
}

static void rules() {
	const int V = TOOL_VALGRIND, G = TOOL_GDB, T = TOOL_STRACE;
	{ // two commands a day, 2 work each, and growth at night up to its cap
		Game g = board(V, V, ATTACK_GROW, ATTACK_GROW);
		CHECK(g.deadline() == 11 && g.daysLeft() == 11 && g.untilNight() == 2);
		CHECK(workLeft(g, 0) == 4 && workLeft(g, 1) == 4);
		g.apply(act(ACT_COMMAND, V, 0));
		CHECK(workLeft(g, 0) == 2 && g.untilNight() == 1 && g.day() == 1);
		CHECK(workLeft(g, 1) == 4); // nothing happens before the night
		g.apply(act(ACT_COMMAND, V, 0));
		CHECK(g.encounter().bugs[0].fixed && workLeft(g, 1) == 5 && g.untilNight() == 2);
		g.apply(act(ACT_COMMAND, G, 0)); // fixed: refused, no time gone
		CHECK(g.day() == 2);
	}
	{ // a wrong command does nothing but rule out; gdb holds even then
		Game g = board(V, V, ATTACK_GROW, ATTACK_GROW);
		g.apply(act(ACT_COMMAND, G, 0));
		CHECK(workLeft(g, 0) == 4 && g.encounter().bugs[0].ruledOut[G] && !g.encounter().bugs[0].revealed);
		CHECK(g.encounter().bugs[0].pinned && !g.encounter().bugs[1].pinned);
		g.apply(act(ACT_COMMAND, G, 1)); // the second time today: no hold
		CHECK(workLeft(g, 0) == 4 && workLeft(g, 1) == 5 && !g.encounter().bugs[0].pinned);
		// valgrind takes the growth back and hits
		g.apply(act(ACT_COMMAND, V, 1));
		CHECK(workLeft(g, 1) == 2 && g.encounter().bugs[1].extra == 0);
	}
	{ // growth stops at 2
		Game g = board(V, V, ATTACK_GROW, ATTACK_GROW);
		for (int i = 0; i < 4; ++i) { g.apply(act(ACT_COMMAND, G, 0)); g.apply(act(ACT_COMMAND, G, 0)); }
		CHECK(workLeft(g, 1) == 6);
	}
	{ // a stolen command: gone from the clock and from the next day
		Game g = board(V, V, ATTACK_STEAL, ATTACK_STEAL);
		g.apply(act(ACT_COMMAND, T, 0));
		CHECK(g.encounter().bugs[0].revealed && g.encounter().bugs[1].revealed); // strace names both
		g.apply(act(ACT_COMMAND, V, 0));
		CHECK(g.day() == 3 && g.untilNight() == 1 && g.record().stolen == 1); // two thieves, one command
		CHECK(g.record().daysFixing + g.record().daysRuling + g.record().stolen == 3);
	}
	{ // a shield soaks up work; valgrind breaks one first
		Game g = board(V, G, ATTACK_GROW, ATTACK_SHIELD, T);
		g.apply(act(ACT_COMMAND, V, 1));
		g.apply(act(ACT_COMMAND, V, 1));
		CHECK(g.encounter().bugs[0].shield == 1);
		Game h = g;
		h.apply(act(ACT_COMMAND, V, 0)); // shield, then growth stays, 2 work
		CHECK(h.encounter().bugs[0].shield == 0 && workLeft(h, 0) == 3);
		h = g;
		h.apply(act(ACT_COMMAND, V, 1)); // spends today's extra elsewhere
		h.apply(act(ACT_COMMAND, V, 0));
		CHECK(workLeft(h, 0) == 5 && h.encounter().bugs[0].shield == 1); // -1, then the night's +1 and +1
		CHECK(!h.canHack(0));
	}
	{ // undoing stops at what the bug opened with
		Game g = board(V, V, ATTACK_GROW, ATTACK_UNDO);
		g.apply(act(ACT_COMMAND, V, 0));
		g.apply(act(ACT_COMMAND, G, 0)); // held: does not grow
		CHECK(workLeft(g, 0) == 3);
		Game h = board(V, V, ATTACK_STEAL, ATTACK_UNDO);
		h.apply(act(ACT_COMMAND, G, 0));
		h.apply(act(ACT_COMMAND, G, 0));
		CHECK(workLeft(h, 0) == 4);
	}
	{ // strace on a bug already known works on the other one too
		Game g = board(V, V, ATTACK_STEAL, ATTACK_STEAL);
		g.apply(act(ACT_COMMAND, V, 0));
		g.apply(act(ACT_COMMAND, T, 0));
		CHECK(workLeft(g, 1) == 3 && !g.encounter().bugs[1].revealed);
	}
	{ // Lv2: 1 more work, and further
		Game g = board(V, V, ATTACK_GROW, ATTACK_GROW, V);
		g.apply(act(ACT_COMMAND, G, 0));
		g.apply(act(ACT_COMMAND, T, 0));
		CHECK(workLeft(g, 1) == 5 && g.progressFor(V) == 3 && g.progressFor(G) == 2);
		g.apply(act(ACT_COMMAND, V, 0));
		CHECK(workLeft(g, 0) == 1 && workLeft(g, 1) == 4); // both cleaned
		Game h = board(V, V, ATTACK_GROW, ATTACK_GROW, G);
		h.apply(act(ACT_COMMAND, G, 0));
		CHECK(h.encounter().bugs[0].pinned && h.encounter().bugs[1].pinned);
		Game k = board(V, V, ATTACK_GROW, ATTACK_GROW, T);
		k.apply(act(ACT_COMMAND, V, 0));
		k.apply(act(ACT_COMMAND, T, 0));
		CHECK(workLeft(k, 1) == 3); // 2 of 4 done, then it grew
	}
	{ // a failed evaluation costs a command, and the night does not wait
		Game g = board(V, V, ATTACK_GROW, ATTACK_GROW);
		g.apply(act(ACT_COMMAND, V, 0));
		g.apply(act(ACT_EVALUATE));
		CHECK(g.day() == 2 && g.untilNight() == 2 && workLeft(g, 1) == 5 && g.record().daysFailed == 1);
	}
	{ // a hack: 2 to go and no shield, once, and free
		Game g = board(V, V, ATTACK_STEAL, ATTACK_GROW);
		CHECK(!g.canHack(0));
		g.apply(act(ACT_COMMAND, V, 0));
		CHECK(g.canHack(0) && !g.canHack(1));
		g.apply(act(ACT_HACK, 0));
		CHECK(g.encounter().bugs[0].fixed && g.day() == 1 && !g.encounter().bonusOpen);
		g.apply(act(ACT_COMMAND, V, 1));
		CHECK(!g.canHack(1)); // one a project
	}
	{ // caught: a command lost, and that bug back with 2 to go
		int caught = 0, cleared = 0;
		for (uint64_t s = 1; s < 60; ++s) {
			Game g = fresh(s);
			g.apply(act(ACT_SELECT_PROJECT, g.projectsRemaining()[0]));
			for (int i = 0; i < 9 && !g.encounter().hackUsed && !g.runOver(); ++i) {
				if (g.canHack(0)) g.apply(act(ACT_HACK, 0));
				else g.apply(act(ACT_COMMAND, typeOf(g, 0), 0));
				if (g.encounter().bonusOpen || g.encounter().bugs[0].fixed) break;
			}
			while (!g.runOver() && !g.encounter().bugs[1].fixed && g.daysLeft() > 1)
				g.apply(act(ACT_COMMAND, typeOf(g, 1), 1));
			if (g.runOver() || !g.hackPending() || !g.encounter().bugs[1].fixed) continue;
			const int day = g.day();
			g.apply(act(ACT_EVALUATE));
			if (g.phase() == PHASE_UPGRADE) { ++cleared; CHECK(g.day() == day); continue; }
			if (g.runOver()) continue;
			++caught;
			CHECK(g.day() == day + 1 + (g.record().stolen ? g.day() - day - 1 : 0));
			CHECK(!g.encounter().bugs[0].fixed && !g.hackPending());
		}
		CHECK(caught > 3 && cleared > 3);
	}
	{ // the bonus part: no attack, a fresh morning, and it earns a free day
		for (uint64_t s = 1; s < 40; ++s) {
			Game g = fresh(s);
			while (!g.runOver() && !g.firstFree()) { // best play always stops for it, or never
				bool moved = false;
				for (const Action &a : g.legalActions()) {
					if (a.kind != ACT_SELECT_PROJECT && a.kind != ACT_COMMAND && a.kind != ACT_UPGRADE) continue;
					if (a.kind == ACT_COMMAND && a.tool != typeOf(g, a.bug)) continue;
					moved = g.apply(a);
					break;
				}
				if (!moved) break;
				if (g.encounter().bonusOpen && !g.encounter().bugs[2].progress) CHECK(g.untilNight() == 2);
			}
			if (!g.firstFree() || g.daysLeft() < 1) continue;
			g.apply(act(ACT_EVALUATE));
			g.apply(act(ACT_UPGRADE, g.stats().level[0] < 3 ? 0 : 1));
			g.apply(act(ACT_SELECT_PROJECT, g.projectsRemaining()[0]));
			const int day = g.day();
			g.apply(act(ACT_COMMAND, typeOf(g, 0), 0));
			CHECK(g.day() == day && g.board().free == 1);
			Game h = g; // failing an evaluation is never on the house
			h.apply(act(ACT_EVALUATE));
			CHECK(h.runOver() || h.day() > day);
			if (!g.encounter().bugs[1].fixed) g.apply(act(ACT_COMMAND, typeOf(g, 1), 1));
			CHECK(g.day() - day <= 1 && g.board().free == 0 && g.encounter().night == 1); // a thief may take one
		}
	}
	{ // attacks say nothing about the type
		int seen[CAT_COUNT][5] = {{0}};
		for (uint64_t s = 1; s <= 6000; ++s) {
			Game g = fresh(s);
			g.apply(act(ACT_SELECT_PROJECT, static_cast<int>(s % 3)));
			for (int b = 0; b < 2; ++b) seen[typeOf(g, b)][g.encounter().bugs[b].traits.attack]++;
		}
		for (int c = 0; c < CAT_COUNT; ++c) {
			int all = 0;
			for (int a = 0; a < 5; ++a) all += seen[c][a];
			CHECK(seen[c][ATTACK_NONE] == 0);
			for (int a = 1; a < 5; ++a) CHECK(seen[c][a] > all * 0.22 && seen[c][a] < all * 0.28);
		}
	}
	{ // today's game has none of this
		Game g;
		g.startRun("jdoe", 5, Config());
		g.dismissBoot();
		g.beginMilestone();
		g.apply(act(ACT_SELECT_PROJECT, 0));
		CHECK(!g.newCombat() && g.encounter().bugs[0].traits.attack == ATTACK_NONE);
	}
}

// --- proof -------------------------------------------------------------------

// The fewest commands to clear the open board, found by playing the game and
// not by combat.cpp's own search.
static int clearByPlay(const Game &start, int limit) {
	std::vector<std::vector<Game> > at(static_cast<size_t>(limit) + 3, std::vector<Game>());
	std::set<uint64_t> seen;
	at[0].push_back(start);
	for (int t = 0; t <= limit; ++t)
		for (size_t i = 0; i < at[t].size(); ++i) {
			const Game g = at[t][i];
			if (g.phase() != PHASE_ENCOUNTER) continue;
			if (g.encounter().bugs[0].fixed && g.encounter().bugs[1].fixed) return t;
			if (!seen.insert(g.board().key()).second) continue;
			for (int b = 0; b < 2; ++b)
				for (int tool = 0; tool < TOOL_COUNT; ++tool) {
					Game h = g;
					if (!h.apply(act(ACT_COMMAND, tool, b))) continue;
					h.clearLog();
					at[static_cast<size_t>(t + h.day() - g.day())].push_back(h);
				}
		}
	return limit + 1;
}

static void prove(uint64_t seed) {
	Game g = fresh(seed);
	CHECK(g.redeals() < g.dealTries());
	CHECK(g.perfectDays() <= g.deadline());
	const int promised = g.perfectDays();
	for (int step = 0; !g.runOver() && step < 80; ++step) {
		CHECK(!g.lost());
		const int want = g.day() + g.commandsToWin();
		CHECK(want == promised);
		if (g.phase() == PHASE_ENCOUNTER && !g.encounter().commandsRun && !g.encounter().bonusOpen && seed % 8 == 0) {
			const int type[2] = {typeOf(g, 0), typeOf(g, 1)};
			const int claim = fastest(g.board(), type, g.stats().level, false, g.config());
			CHECK(clearByPlay(g, claim) == claim);
		}
		int best = 1000;
		Action pick;
		for (const Action &a : g.legalActions()) {
			if (a.kind == ACT_HACK || a.kind == ACT_GIVE_UP) continue;
			Game h = g;
			h.clearLog();
			if (!h.apply(a) || h.phase() == PHASE_BLACKHOLE || h.record().daysFailed) continue;
			const int total = h.day() + h.commandsToWin();
			if (total < best) { best = total; pick = a; }
		}
		CHECK(best == promised); // never better, never worse
		if (best != promised) return;
		g.apply(pick);
	}
	CHECK(g.record().cleared && g.record().days == promised);
}

// --- fuzz --------------------------------------------------------------------

static void fuzz(uint64_t run) {
	Rng rng(mixSeed(run, 0xC0B7));
	Game g = fresh(rng.next());
	const int skill = run % 2 ? 50 + rng.roll(50) : 0;
	bool wasLost = false;
	int step = 0;
	for (; !g.runOver() && step < 400; ++step) {
		const std::vector<Action> legal = g.legalActions();
		CHECK(!legal.empty());
		Action a = legal[rng.roll(static_cast<int>(legal.size()))];
		if (a.kind == ACT_GIVE_UP && rng.roll(20)) continue;
		if (g.phase() == PHASE_ENCOUNTER && rng.roll(100) < skill) {
			a = act(ACT_EVALUATE);
			for (int b = 0; b < g.openBugs(); ++b)
				if (!g.encounter().bugs[b].fixed && g.day() < g.deadline()) a = act(ACT_COMMAND, typeOf(g, b), b);
		}
		const Game before = g;
		if (rng.roll(12) == 0) { // anything, legal or not
			a.kind = static_cast<ActionKind>(rng.roll(7));
			a.bug = rng.roll(7) - 2;
			a.tool = rng.roll(5) - 1;
			a.project = rng.roll(projectCount() + 2) - 1;
			a.skill = rng.roll(CAT_COUNT);
		}
		const bool ok = g.apply(a);
		if (!ok) CHECK(g.day() == before.day() && g.phase() == before.phase() && g.board().key() == before.board().key());
		CHECK(g.day() >= before.day() && g.day() <= g.deadline());
		CHECK(!wasLost || g.lost() || g.runOver()); // no way back from lost
		wasLost = wasLost || g.lost();
		const EncounterState &e = g.encounter();
		if (g.phase() == PHASE_ENCOUNTER) {
			CHECK(e.used >= 0 && e.used < g.config().commandsPerDay);
			for (int b = 0; b < g.openBugs(); ++b) {
				const BugState &s = e.bugs[b];
				CHECK(s.extra >= 0 && s.extra <= g.config().growCap && s.shield >= 0 && s.shield <= g.config().shieldCap);
				CHECK(s.progress >= 0 && s.fixed == (s.progress >= g.needFor(b)));
				CHECK(!s.ruledOut[typeOf(g, b)]);
			}
			// What the player is told is left is never more than what is.
			if (g.day() < g.deadline()) CHECK(g.minCommandsLeft() <= g.commandsToWin());
		}
		if (g.log().size() > 200) g.clearLog();
	}
	CHECK(g.runOver());
	const RunRecord &r = g.record();
	CHECK(r.daysFixing + r.daysRuling + r.daysFailed + r.stolen >= r.days); // the last theft can overshoot
	CHECK(!(wasLost && r.cleared));
	if (r.cleared && !r.hacks) CHECK(r.days >= r.perfectDays);
}

template <class F> static void spread(uint64_t from, long long n, int jobs, F f) {
	std::atomic<long long> next(0);
	std::vector<std::thread> pool;
	for (int j = 0; j < jobs; ++j)
		pool.emplace_back([&] { for (long long i = next++; i < n; i = next++) f(from + static_cast<uint64_t>(i)); });
	for (std::thread &t : pool) t.join();
}

int main(int argc, char **argv) {
	long long proof = 0, runs = 0;
	uint64_t offset = 0;
	int jobs = 1;
	bool byHand = argc == 1;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--rules") byHand = true;
		else if (a == "--proof" && i + 1 < argc) proof = std::atoll(argv[++i]);
		else if (a == "--fuzz" && i + 1 < argc) runs = std::atoll(argv[++i]);
		else if (a == "--seed-offset" && i + 1 < argc) offset = std::strtoull(argv[++i], nullptr, 10);
		else if (a == "--jobs" && i + 1 < argc) jobs = std::atoi(argv[++i]);
		else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
	}
	if (byHand) rules();
	spread(offset + 1, proof, jobs, prove);
	spread(offset + 1, runs, jobs, fuzz);
	std::printf("combat: %lld checks, %lld failed (%lld runs proved, %lld random runs)\n",
	            g_checks.load(), g_fails.load(), proof, runs);
	return g_fails ? 1 : 0;
}
