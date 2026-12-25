// codam-play: the game as text, showing only what a player of the real UI can
// see.  No hidden categories, no perfect line until the run is over.
//
//   codam-play --session run.txt new [--seed N] [--user NAME]   start a run
//   codam-play --session run.txt ACTION...                      play on
//   codam-play [--seed N] [--user NAME] < actions               one-shot / stdin
//
// Actions:  1 2 3   choose a project or upgrade        e   book the evaluation
//           v1 g2 s1   run valgrind / gdb / strace at bug N
//           cv1     the same, and calling it: sure that it is Memory (--daily)
//           x       end a run that can no longer be won
//
// A session file is just the seed, the login and the actions so far, so any
// run can be replayed exactly.

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "../src/core/engine.h"

using namespace codam;

static std::vector<int> upgradeable(const Game &g) {
	std::vector<int> out;
	for (int c = 0; c < CAT_COUNT; ++c)
		if (g.stats().level[c] < g.config().maxLevel) out.push_back(c);
	return out;
}

static void poolLine(int p, int count[CAT_COUNT]) {
	const ProjectDefinition &pd = projectDef(p);
	for (int c = 0; c < CAT_COUNT; ++c) count[c] = 0;
	for (int k = 0; k < pd.bugPoolSize; ++k) count[bugDef(pd.bugPool[k]).category]++;
}

// What the clock counts.
static const char *unit(const Game &g) { return g.newCombat() ? "command" : "day"; }

static const char *tonight(const Game &g, int i) {
	const BugState &b = g.encounter().bugs[i];
	if (b.pinned) return "held: does nothing tonight";
	switch (b.traits.attack) {
		case ATTACK_GROW:   return b.extra >= g.config().growCap ? "cannot grow any more" : "!! tonight: grows by 1";
		case ATTACK_STEAL:  return "!! tonight: takes 1 command from you";
		case ATTACK_SHIELD: return g.encounter().bugs[1 - i].fixed ? "nobody left to shield" : "!! tonight: puts a shield on the other bug";
		case ATTACK_UNDO:   return g.encounter().bugs[1 - i].fixed ? "nobody left to help" : "!! tonight: undoes 1 work on the other bug";
		case ATTACK_NONE:   break;
	}
	return "does nothing at night";
}

static void screen(const Game &g) {
	std::printf("\n------------------------------------------------------------\n");
	if (g.runOver()) {
		const RunRecord &r = g.record();
		if (r.blackholed) {
			std::printf("BLACKHOLED\n%s has been absorbed by the Black Hole.\n", g.user().c_str());
			std::printf("%s %d of %d, with %d project(s) unfinished\n", unit(g), r.days, g.deadline(),
			            static_cast<int>(g.projectsRemaining().size()));
		} else {
			std::printf("RUN COMPLETE  Milestone 1 cleared in %d %ss.\n", r.days, unit(g));
			for (int i = 0; i < r.projectsDone; ++i)
				std::printf("  %-14s %ss %d  best possible %d  grade %d/125\n",
				            projectDef(r.projectOrder[i]).name, unit(g), r.daysPerProject[i],
				            r.perfectPerProject[i], r.gradePerProject[i]);
		}
		std::printf("%ss: %d fixing, %d ruling out, %d failed evaluations; spreading added %d work\n",
		            unit(g), r.daysFixing, r.daysRuling, r.daysFailed, r.spreadWork);
		const EncounterState &e = g.encounter();
		if (r.blackholed && e.project >= 0 && !e.passed)
			for (int i = 0; i < e.bugCount; ++i)
				std::printf("  %s bug %d was %s%s: %s\n", projectDef(e.project).name, i + 1,
				            categoryTag(bugDef(e.bugs[i].def).category), e.bugs[i].fixed ? " (fixed)" : "",
				            bugDef(e.bugs[i].def).symptom);
		std::printf("the best possible line this run was %s %d\n", unit(g), r.perfectDays);
		return;
	}
	std::printf("%s %d/%d   %d left   %d project(s) left\n", unit(g),
	            std::min(g.day() + 1, g.deadline()), g.deadline(), g.daysLeft(),
	            static_cast<int>(g.projectsRemaining().size()));
	if (g.lost()) std::printf("!! THIS RUN CAN NO LONGER BE WON.  x=end it\n");
	std::printf("skills:");
	for (int c = 0; c < CAT_COUNT; ++c)
		std::printf("  %s %s Lv%d (%s does %d)", categoryTag(c), categoryName(c),
		            g.stats().level[c], toolCommand(c), g.progressFor(c));
	std::printf("\n");
	if (g.boostToday() >= 0) std::printf("today %s does %d more (counted above)\n", toolCommand(g.boostToday()), g.config().boostPay);
	std::printf("\n");

	if (g.phase() == PHASE_PROJECT_SELECT) {
		std::printf("Which one do you take on next?  (you cannot see their bugs yet)\n");
		for (size_t i = 0; i < g.projectsRemaining().size(); ++i) {
			const int p = g.projectsRemaining()[i];
			int count[CAT_COUNT];
			poolLine(p, count);
			std::printf("  [%zu] %-14s %s\n      usually:", i + 1, projectDef(p).name,
			            projectDef(p).tagline);
			for (int c = 0; c < CAT_COUNT; ++c)
				std::printf("  %s %d/%d", categoryTag(c), count[c], projectDef(p).bugPoolSize);
			std::printf("\n");
			// The UI's "strong / weak against what this usually holds" hint.
			int best = 0;
			for (int c = 1; c < CAT_COUNT; ++c) if (count[c] > count[best]) best = c;
			if (g.stats().level[best] >= 2)
				std::printf("      your %s is strong against what this usually holds\n", toolCommand(best));
			else
				std::printf("      you are weak against %s right now\n", categoryName(best));
		}
		return;
	}
	if (g.phase() == PHASE_UPGRADE) {
		std::printf("Project passed. Pick what you got better at.\n");
		const std::vector<int> a = upgradeable(g);
		for (size_t i = 0; i < a.size(); ++i) {
			const int c = a[i], lv = g.stats().level[c];
			std::printf("  [%zu] %s %s Lv%d -> Lv%d  (%s)  ", i + 1, categoryTag(c),
			            categoryName(c), lv, lv + 1, toolCommand(c));
			if (lv + 1 == 2 && g.newCombat())
				std::printf("3 work instead of 2, and %s.\n", c == TOOL_VALGRIND ? "it cleans both bugs"
				            : c == TOOL_GDB ? "it holds both bugs" : "it does 2 on the other bug");
			else if (lv + 1 == 2) std::printf("%d progress per day instead of %d.\n", g.baseProgress(c) + 1, g.baseProgress(c));
			else std::printf("every %s bug is named before you start; others are ruled out.\n",
			                 categoryTag(c));
		}
		return;
	}
	if (g.phase() == PHASE_ENCOUNTER) {
		const EncounterState &e = g.encounter();
		if (g.newCombat())
			std::printf("night falls in %d command(s)%s\n", g.untilNight(), g.board().free ? "; make -j: these are free" : "");
		else if (g.firstFree() && !e.commandsRun) std::printf("make -j: the first command here costs no day\n");
		const ProjectDefinition &pd = projectDef(e.project);
		std::printf("~/%s  %s\n", pd.id, pd.name);
		for (int i = 0; i < g.openBugs(); ++i) {
			const BugState &b = e.bugs[i];
			const BugDefinition &bd = bugDef(b.def);
			const int need = g.needFor(i);
			std::printf("  %s %d  %s\n    %s\n", i < e.bugCount ? "BUG" : "BONUS PART (optional), BUG", i + 1,
			            b.fixed ? "FIXED" : b.revealed ? categoryTag(bd.category) : "[???]",
			            bd.symptom);
			if (!b.fixed && !b.revealed) {
				std::printf("    could be");
				for (int c = 0; c < CAT_COUNT; ++c)
					if (!b.ruledOut[c]) std::printf(" %s", categoryTag(c));
				std::printf("\n");
				if (g.knownFirst(i)) std::printf("    known before the first hit: that one does %d more\n", g.config().callPay);
				if (g.canCall(i)) std::printf("    sure? c before the command, as in cv%d: right +%d progress, wrong and it needs %d more\n",
				                              i + 1, g.config().callPay, g.config().callCost);
			}
			if (!b.fixed && b.traits.rate && g.config().telegraphs) {
				const bool capped = b.extra >= g.escalationCap();
				const bool fast = b.traits.rate >= g.escalationCap();
				std::printf("    %s\n", capped ? "!! spreading -- as bad as it gets"
				            : fast ? "!! spreads FAST if you work elsewhere"
				                   : "!! spreads if you work elsewhere");
			}
			if (!b.fixed && b.traits.link != LINK_NONE)
				std::printf("    %s\n", b.traits.link == LINK_HIDES
				            ? "!! hides the other bug: nothing works on it until this is fixed"
				            : "helps the other bug: fixing this gives it 1 progress");
			if (g.newCombat() && !b.fixed && i < e.bugCount) std::printf("    %s\n", tonight(g, i));
			if (b.shield && !b.fixed) std::printf("    shields: %d\n", b.shield);
			std::printf("    progress %d/%d%s\n", std::min(b.progress, need), need, b.hacked ? "  (hacked)" : "");
			if (g.canHack(i))
				std::printf("    h%d=hack it: free now, no bonus part; caught %d in 6: a %s lost and the bug is back\n",
				            i + 1, g.hackOdds(e.project), unit(g));
		}
		std::printf("commands: ");
		for (int t = 0; t < TOOL_COUNT; ++t)
			if (!pd.toolDisabled[t]) std::printf("%c=%s (%s)  ", "vgs"[t], toolCommand(t), toolLabel(t));
		std::printf("+ bug number, e=book the evaluation\n");
		if (g.newCombat())
			std::printf("besides its work, once a day each (Lv2):\n"
			            "  valgrind takes 1 shield or 1 growth off its bug (off both)\n"
			            "  gdb makes its bug do nothing tonight (both)\n"
			            "  strace names every bug, or if its bug is known does 1 work on the other (2)\n"
			            "used today: %s\n", e.lastTool < 0 ? "none" : toolCommand(e.lastTool));
	}
}

static void flushLog(const Game &g, size_t &shown) {
	for (; shown < g.log().size(); ++shown) std::printf("  | %s\n", g.log()[shown].text.c_str());
}

// Returns false (and changes nothing) if the action makes no sense here.
static bool act(Game &g, const std::string &s) {
	Action a;
	if (s.empty()) return false;
	const bool number = s.size() == 1 && s[0] >= '1' && s[0] <= '9';
	const size_t n = number ? static_cast<size_t>(s[0] - '1') : 0;
	if (s == "x") {
		a.kind = ACT_GIVE_UP;
	} else if (g.phase() == PHASE_PROJECT_SELECT) {
		if (!number || n >= g.projectsRemaining().size()) return false;
		a.kind = ACT_SELECT_PROJECT;
		a.project = g.projectsRemaining()[n];
	} else if (g.phase() == PHASE_UPGRADE) {
		const std::vector<int> u = upgradeable(g);
		if (!number || n >= u.size()) return false;
		a.kind = ACT_UPGRADE;
		a.skill = u[n];
	} else if (g.phase() == PHASE_ENCOUNTER) {
		if (s == "e") {
			a.kind = ACT_EVALUATE;
		} else if (s.size() == 2 && s[0] == 'h' && s[1] >= '1' && s[1] <= '9') {
			a.kind = ACT_HACK;
			a.bug = s[1] - '1';
		} else {
			const bool call = s[0] == 'c';
			const std::string k = call ? s.substr(1) : s;
			const char *tools = "vgs", *t = k.empty() ? nullptr : std::strchr(tools, k[0]);
			if (k.size() != 2 || !t || !*t || k[1] < '1' || k[1] > '9') return false;
			a.call = call;
			a.kind = ACT_COMMAND;
			a.tool = static_cast<int>(t - tools);
			a.bug = k[1] - '1';
		}
	} else {
		return false;
	}
	return g.apply(a);
}

int main(int argc, char **argv) {
	std::string session, user = "student";
	uint64_t seed = 0;
	bool haveSeed = false, fresh = false, newCombat = false, daily = false;
	std::vector<std::string> actions;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--session" && i + 1 < argc) session = argv[++i];
		else if (a == "--seed" && i + 1 < argc) { seed = std::strtoull(argv[++i], nullptr, 10); haveSeed = true; }
		else if (a == "--user" && i + 1 < argc) user = argv[++i];
		else if (a == "--new-combat") newCombat = true; // with --session: every time
		else if (a == "--daily") daily = true; // the same
		else if (a == "new") fresh = true;
		else if (a.compare(0, 2, "--") == 0) { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
		else actions.push_back(a);
	}
	const bool fromStdin = session.empty() && actions.empty();

	std::vector<std::string> history;
	if (!session.empty() && !fresh) {
		std::ifstream f(session.c_str());
		if (!(f >> seed >> user)) {
			std::fprintf(stderr, "no session in %s; start one with: codam-play --session %s new\n",
			             session.c_str(), session.c_str());
			return 2;
		}
		haveSeed = true;
		std::string s;
		while (f >> s) history.push_back(s);
	}
	if (!haveSeed)
		seed = static_cast<uint64_t>(
			std::chrono::high_resolution_clock::now().time_since_epoch().count()) % 1000000000ull;

	Game g;
	g.startRun(user, seed, newCombat ? newCombatConfig() : daily ? dailyConfig() : Config());
	g.dismissBoot();
	const std::string intro =
		"MILESTONE 1\nThree projects. One deadline. You pick the order.\n"
		"Every project hides two bugs and shows you the symptoms.\n"
		"Read them. Run the command that finds that kind of bug.\n"
		+ std::string(newCombat ? "Two commands make a day; then night falls and every bug does what it says.\n"
		                          "The right command does 2 work, a wrong one none.  A failed evaluation costs a command.\n"
		                        : "Every command costs one day. So does a failed evaluation.\n") +
		"You have " + std::to_string(g.deadline()) + " " + unit(g) + "s. Clear all three or you blackhole.\n"
		"You survived the Piscine, so one skill is already sharp: " +
		categoryName(g.startingSkill()) + " at Lv2.\n";
	g.beginMilestone();

	size_t shown = 0;
	for (size_t i = 0; i < history.size(); ++i) act(g, history[i]);
	shown = g.log().size();
	if (history.empty()) std::printf("%s", intro.c_str());

	int status = 0;
	auto take = [&](const std::string &s) {
		if (act(g, s)) {
			history.push_back(s);
			std::printf("\n> %s\n", s.c_str());
			flushLog(g, shown);
		} else {
			std::printf("\n> %s\n  (that does nothing here)\n", s.c_str());
			status = 1;
		}
	};

	if (fromStdin) {
		screen(g);
		std::string s;
		while (!g.runOver() && std::cin >> s) {
			take(s);
			screen(g);
		}
	} else {
		for (size_t i = 0; i < actions.size(); ++i) take(actions[i]);
		screen(g);
	}
	if (g.runOver()) std::printf("(seed %llu)\n", static_cast<unsigned long long>(seed));

	if (!session.empty()) {
		std::ofstream f(session.c_str(), std::ios::trunc);
		f << seed << ' ' << user << '\n';
		for (size_t i = 0; i < history.size(); ++i) f << history[i] << ' ';
		f << '\n';
		if (!f) { std::fprintf(stderr, "cannot write %s\n", session.c_str()); return 2; }
	}
	return status;
}
