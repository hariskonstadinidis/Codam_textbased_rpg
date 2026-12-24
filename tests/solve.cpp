// Prints the keys that win a given seed, for driving a real front end:
//   solve SEED [--bonus]   ->  "<skill> <days> k k k ..."
// With --bonus it also does the first project's bonus part.
// Keys are the ones the game reads after "pick your first project".

#include <cstdio>
#include <cstdlib>
#include <string>

#include "../src/core/engine.h"
#include "planner.h"

using namespace codam;

int main(int argc, char **argv) {
	const uint64_t seed = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 1;
	const Config cfg;
	Game g;
	g.startRun("jdoe", seed, cfg);
	g.dismissBoot();
	g.beginMilestone();
	const Game start = g;

	std::map<std::pair<int, int>, BoardPlan> memo;
	auto board = [&](int p, const PlayerStats &st) -> const BoardPlan & {
		const std::pair<int, int> key(p, levelKey(st));
		auto it = memo.find(key);
		if (it != memo.end()) return it->second;
		// Open the project on a private copy and raise it to `st` by hand.
		Game h = start;
		const_cast<Config &>(h.config()).milestoneDeadline = 1000;
		for (int c = 0; c < CAT_COUNT; ++c) const_cast<PlayerStats &>(h.stats()).level[c] = st.level[c];
		Action a; a.kind = ACT_SELECT_PROJECT; a.project = p;
		h.apply(a);
		BoardPlan plan;
		std::vector<int> path;
		searchBoard(h, path, plan);
		return memo[key] = plan;
	};

	const RunPlan plan = planRun(cfg, board, g.stats(), (1u << milestone1ProjectCount()) - 1,
	                             cfg.upgradesOffered);
	std::string keys;
	size_t up = 0;
	for (size_t k = 0; k < plan.projects.size() && !g.runOver(); ++k) {
		const int p = plan.projects[k];
		const BoardPlan bp = board(p, g.stats());
		for (size_t i = 0; i < g.projectsRemaining().size(); ++i)
			if (g.projectsRemaining()[i] == p) keys += " " + std::to_string(i + 1);
		Action a; a.kind = ACT_SELECT_PROJECT; a.project = p;
		g.apply(a);
		for (size_t c = 0; c < bp.order.size(); ++c) {
			a = Action(); a.kind = ACT_COMMAND; a.bug = bp.order[c];
			a.tool = bugDef(g.encounter().bugs[a.bug].def).category;
			keys += " " + std::to_string(a.bug + 1) + " " + std::string(1, "vgs"[a.tool]);
			g.apply(a);
		}
		while (k == 0 && argc > 2 && std::string(argv[2]) == "--bonus" && !g.bonusDone()) {
			a = Action(); a.kind = ACT_COMMAND; a.bug = g.encounter().bugCount;
			a.tool = bugDef(g.encounter().bugs[a.bug].def).category;
			keys += " " + std::to_string(a.bug + 1) + " " + std::string(1, "vgs"[a.tool]);
			if (!g.apply(a)) break;
		}
		a = Action(); a.kind = ACT_EVALUATE;
		keys += " e";
		g.apply(a);
		if (g.phase() == PHASE_UPGRADE) {
			const int skill = plan.skills[up++];
			int slot = 0;
			for (int c = 0; c < skill; ++c)
				if (g.stats().level[c] < cfg.maxLevel) slot++;
			keys += " " + std::to_string(slot + 1);
			a = Action(); a.kind = ACT_UPGRADE; a.skill = skill;
			g.apply(a);
		}
	}
	if (!g.record().cleared) {
		std::fprintf(stderr, "seed %llu cannot be won\n", static_cast<unsigned long long>(seed));
		return 1;
	}
	std::printf("%d %d%s\n", g.startingSkill(), g.record().days, keys.c_str());
	return 0;
}
