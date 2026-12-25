// Random-action runs with invariants, meant to be built with ASan + UBSan.
//   fuzz --start N --count M      (run i is fully determined by i)
// Half the runs press anything at all; the rest mostly press the right tool so
// that upgrades, later projects and the summary get exercised too.

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "../src/core/engine.h"

using namespace codam;

static long long g_run = 0;
#define INVARIANT(cond) do { if (!(cond)) { \
	std::printf("fuzz: run %lld step %d: %s:%d  %s\n", g_run, step, __FILE__, __LINE__, #cond); \
	std::exit(1); } } while (0)

struct Snapshot {
	int phase, day, sum, bugs, project, cmds, prog, ext, done, hacks;
	bool operator==(const Snapshot &o) const {
		return phase == o.phase && day == o.day && sum == o.sum && bugs == o.bugs &&
		       project == o.project && cmds == o.cmds && prog == o.prog && ext == o.ext && done == o.done && hacks == o.hacks;
	}
};

static Snapshot snap(const Game &g) {
	Snapshot s = {g.phase(), g.day(), 0, g.encounter().bugCount, g.encounter().project,
	              g.encounter().commandsRun, 0, 0, g.record().projectsDone, g.record().hacks};
	for (int c = 0; c < CAT_COUNT; ++c) s.sum = s.sum * 10 + g.stats().level[c];
	for (int b = 0; b < g.openBugs(); ++b) {
		s.prog = s.prog * 16 + g.encounter().bugs[b].progress;
		s.ext  = s.ext * 16 + g.encounter().bugs[b].extra;
	}
	return s;
}

int main(int argc, char **argv) {
	long long start = 0, count = 1000;
	for (int i = 1; i + 1 < argc; i += 2) {
		const std::string a = argv[i];
		if (a == "--start")      start = std::atoll(argv[i + 1]);
		else if (a == "--count") count = std::atoll(argv[i + 1]);
	}
	long long wins = 0, losses = 0, steps = 0;
	for (g_run = start; g_run < start + count; ++g_run) {
		Rng rng(mixSeed(static_cast<uint64_t>(g_run), 0xF022));
		Config cfg;
		// Mostly the shipped rules; some runs shake the tunables.
		if (g_run % 20 == 0) {
			cfg.milestoneDeadline = 1 + rng.roll(30);
			cfg.telegraphs        = rng.roll(4) != 0;
			cfg.escalationCap     = rng.roll(3);
		} else if (g_run % 100 == 1) {
			cfg.bugsPerBoard = 3;
		}
		const bool stock = (g_run % 20 != 0) && (g_run % 100 != 1);
		const int skill = (g_run % 2) ? 60 + rng.roll(40) : 0; // % of guided moves

		Game g;
		const uint64_t seed = rng.next();
		// Every other pair of runs has gear, any mix of it.
		const Loadout gear(g_run % 4 < 2 ? 0 : static_cast<uint32_t>(Rng(mixSeed(seed, 0x6EA2)).roll(1 << EQ_COUNT)));
		g.startRun("jdoe", seed, cfg, gear);
		int step = 0;
		bool wasLost = false;
		g.dismissBoot();
		g.beginMilestone();
		for (; !g.runOver(); ++step) {
			INVARIANT(step < 2000); // no softlock
			const std::vector<Action> legal = g.legalActions();
			INVARIANT(!legal.empty());
			Action a = legal[rng.roll(static_cast<int>(legal.size()))];
			if (rng.roll(100) < skill && g.phase() == PHASE_ENCOUNTER) {
				a = Action();
				a.kind = ACT_EVALUATE;
				const int upTo = rng.roll(2) ? g.openBugs() : g.encounter().bugCount; // bonus or not
				for (int b = 0; b < upTo; ++b)
					if (!g.encounter().bugs[b].fixed) {
						a.kind = ACT_COMMAND; a.bug = b;
						a.tool = bugDef(g.encounter().bugs[b].def).category;
						if (g.day() >= g.deadline()) a.kind = ACT_EVALUATE;
						break;
					}
			}
			bool wild = false;
			if (rng.roll(10) == 0) { // anything, legal or not (indices in range)
				wild = true;
				a = Action();
				a.kind    = static_cast<ActionKind>(rng.roll(6));
				a.tool    = rng.roll(TOOL_COUNT);
				a.bug     = rng.roll(7) - 2;
				a.project = rng.roll(projectCount() + 2) - 1;
				a.skill   = rng.roll(CAT_COUNT);
			}
			const Snapshot before = snap(g);
			const bool accepted = g.apply(a);
			if (!accepted) INVARIANT(wild && snap(g) == before);

			wasLost = wasLost || g.lost();
			INVARIANT(g.day() + g.minDaysLeft() >= before.day);
			INVARIANT(g.day() >= before.day && g.day() <= g.deadline());
			for (int c = 0; c < CAT_COUNT; ++c)
				INVARIANT(g.stats().level[c] >= 1 && g.stats().level[c] <= cfg.maxLevel);
			INVARIANT(g.upgradesLeft() >= 0);
			INVARIANT(g.record().projectsDone + static_cast<int>(g.projectsRemaining().size()) ==
			          milestone1ProjectCount());
			for (int b = 0; b < g.openBugs(); ++b) {
				const BugState &bs = g.encounter().bugs[b];
				INVARIANT(bs.extra >= 0 && bs.extra <= g.escalationCap());
				INVARIANT(bs.fixed == (bs.progress >= g.needFor(b)));
				INVARIANT(!bs.hacked || (bs.fixed && g.encounter().hackUsed));
				INVARIANT(!g.encounter().hackUsed || !g.encounter().bonusOpen);
				// Elimination never rules out the truth.
				INVARIANT(!bs.ruledOut[bugDef(bs.def).category]);
			}
			INVARIANT((g.phase() == PHASE_RUN_SUMMARY) == g.record().cleared);
			INVARIANT((g.phase() == PHASE_BLACKHOLE) == g.record().blackholed);
			if (g.log().size() > 200) g.clearLog();
		}
		steps += step;
		INVARIANT(g.record().epEarned >= g.record().bugsFixed * cfg.epPerBug + g.record().projectsDone * cfg.epPerProject);
		INVARIANT(g.record().bugsFixed <= 3 * cfg.bugsPerBoard + 3);
		INVARIANT(g.record().daysFixing + g.record().daysRuling + g.record().daysFailed == g.record().days);
		if (g.record().cleared) {
			wins++;
			INVARIANT(!wasLost); // "can no longer be won" is never wrong
			// Nobody beats the perfect line without a hack that got through.
			if (stock && g.record().hacks == g.record().hacksCaught)
				INVARIANT(g.record().days >= g.perfectDays());
		} else {
			losses++;
		}
	}
	std::printf("fuzz: runs %lld..%lld  steps %lld  cleared %lld  blackholed %lld\n",
	            start, start + count - 1, steps, wins, losses);
	return 0;
}
