// Unit tests for src/core.  Plain checks, no framework.  Run from a scratch
// directory: the save tests write ./saves/.

#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../src/core/engine.h"
#include "../src/core/save.h"
#include "../src/ui/cellgrid.h"

using namespace codam;

static int g_checks = 0, g_fails = 0;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_fails; \
	std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static Action act(ActionKind k, int tool = 0, int bug = 0, int project = 0, int skill = 0) {
	Action a;
	a.kind = k; a.tool = tool; a.bug = bug; a.project = project; a.skill = skill;
	return a;
}

static Game fresh(uint64_t seed, const Config &cfg = Config(), const Loadout &gear = Loadout()) {
	Game g;
	g.startRun("jdoe", seed, cfg, gear);
	g.dismissBoot();
	g.beginMilestone();
	return g;
}

static int category(const Game &g, int bug) { return bugDef(g.encounter().bugs[bug].def).category; }
static int wrongTool(const Game &g, int bug) { return (category(g, bug) + 1) % CAT_COUNT; }

// Fix every bug on the open board with correct commands.
static void fixBoard(Game &g) {
	for (bool again = true; again && g.phase() == PHASE_ENCOUNTER;) {
		again = false;
		for (int b = 0; b < g.encounter().bugCount && !again; ++b)
			if (!g.encounter().bugs[b].fixed && g.hiddenBy(b) < 0)
				again = g.apply(act(ACT_COMMAND, category(g, b), b));
	}
}

// First seed for which `pred(game in encounter)` holds, opening `project`.
template <class Pred>
static bool findBoard(Pred pred, Game &out, const Config &cfg = Config()) {
	for (uint64_t s = 1; s < 5000; ++s)
		for (int p = 0; p < milestone1ProjectCount(); ++p) {
			Game g = fresh(s, cfg);
			g.apply(act(ACT_SELECT_PROJECT, 0, 0, p));
			if (pred(g)) { out = g; return true; }
		}
	return false;
}

static void testContent() {
	std::set<std::string> ids;
	for (int i = 0; i < bugCount(); ++i) {
		const BugDefinition &bd = bugDef(i);
		CHECK(ids.insert(bd.id).second);
		CHECK(bd.category >= 0 && bd.category < CAT_COUNT);
		if (bd.readability == READ_AMBIGUOUS) CHECK(bd.decoy != bd.category);
		else                                  CHECK(bd.decoy == bd.category);
		CHECK(bd.symptom && bd.onHit && bd.onFix);
		// The symptom must fit a two-bug panel (46 columns, 5 rows), uncut.
		std::vector<std::string> rows;
		CellGrid::wrap(bd.symptom, 46, rows);
		CHECK(rows.size() <= 5);
		for (size_t r = 0; r < rows.size(); ++r) CHECK(CellGrid::visualWidth(rows[r]) <= 46);
	}
	// What a project is "mostly" made of must also hold for the bugs a beginner
	// cannot read, or going by it would cost them days.
	for (int p = 0; p < milestone1ProjectCount(); ++p) {
		const ProjectDefinition &pd = projectDef(p);
		int all[CAT_COUNT] = {0}, hard[CAT_COUNT] = {0}, hards = 0;
		for (int i = 0; i < pd.bugPoolSize; ++i) {
			const BugDefinition &bd = bugDef(pd.bugPool[i]);
			all[bd.category]++;
			if (bd.readability != READ_PLAIN) { hard[bd.category]++; ++hards; }
		}
		for (int c = 0; c < CAT_COUNT; ++c) CHECK(hard[c] * pd.bugPoolSize == all[c] * hards);
	}
	for (int p = 0; p < projectCount(); ++p) {
		const ProjectDefinition &pd = projectDef(p);
		CHECK(pd.bugPoolSize >= Config().bugsPerBoard);
		for (int i = 0; i < pd.bugPoolSize; ++i) {
			CHECK(pd.bugPool[i] >= 0 && pd.bugPool[i] < bugCount());
			// A project with a dead tool must not hold bugs only that tool fixes.
			CHECK(!pd.toolDisabled[bugDef(pd.bugPool[i]).category]);
		}
	}
}

static void testStartRun() {
	std::set<std::string> boards;
	for (uint64_t s = 0; s < 200; ++s) {
		Game g, h;
		g.startRun("jdoe", s, Config());
		h.startRun("jdoe", s, Config());
		CHECK(g.phase() == PHASE_BOOT);
		CHECK(g.day() == 0);
		CHECK(g.startingSkill() == h.startingSkill());
		CHECK(g.perfectDays() == h.perfectDays());
		int sum = 0;
		for (int c = 0; c < CAT_COUNT; ++c) sum += g.stats().level[c];
		CHECK(sum == CAT_COUNT + 1);
		CHECK(g.stats().level[g.startingSkill()] == 2);
		std::string key;
		for (int p = 0; p < milestone1ProjectCount(); ++p) {
			CHECK(g.drawnBug(p, 0) != g.drawnBug(p, 1));
			for (int b = 0; b < 2; ++b) {
				CHECK(g.drawnBug(p, b) == h.drawnBug(p, b));
				const ProjectDefinition &pd = projectDef(p);
				bool in = false;
				for (int i = 0; i < pd.bugPoolSize; ++i) in = in || pd.bugPool[i] == g.drawnBug(p, b);
				CHECK(in);
				key += std::to_string(g.drawnBug(p, b)) + ",";
			}
		}
		boards.insert(key);
	}
	CHECK(boards.size() > 100); // seeds really vary the deal
}

static void testPhases() {
	Game g;
	g.startRun("jdoe", 3, Config());
	CHECK(!g.apply(act(ACT_SELECT_PROJECT)));
	CHECK(!g.apply(act(ACT_COMMAND)));
	CHECK(!g.apply(act(ACT_EVALUATE)));
	CHECK(!g.apply(act(ACT_UPGRADE)));
	g.beginMilestone();
	CHECK(g.phase() == PHASE_BOOT); // cannot skip boot
	g.dismissBoot();
	CHECK(g.phase() == PHASE_MILESTONE_START);
	g.beginMilestone();
	CHECK(g.phase() == PHASE_PROJECT_SELECT);
	CHECK(g.legalActions().size() == static_cast<size_t>(milestone1ProjectCount()));
	CHECK(!g.apply(act(ACT_SELECT_PROJECT, 0, 0, 3))); // born2beroot is not in M1
	CHECK(g.apply(act(ACT_SELECT_PROJECT, 0, 0, 0)));
	CHECK(g.phase() == PHASE_ENCOUNTER);
	CHECK(!g.apply(act(ACT_SELECT_PROJECT, 0, 0, 1)));
	CHECK(!g.apply(act(ACT_COMMAND, 0, 2))); // no third bug
}

static bool linked(const Game &g) {
	return g.encounter().bugs[0].traits.link != LINK_NONE || g.encounter().bugs[1].traits.link != LINK_NONE;
}

static void testCommands() {
	Game g;
	CHECK(findBoard([](const Game &x) {
		return x.stats().level[category(x, 0)] == 1 && !x.encounter().bugs[0].traits.rate && !linked(x);
	}, g));
	const int cat = category(g, 0);
	CHECK(g.apply(act(ACT_COMMAND, cat, 0)));
	CHECK(g.day() == 1);
	CHECK(g.encounter().bugs[0].progress == 1);
	CHECK(g.encounter().bugs[0].revealed);

	Game h;
	CHECK(findBoard([](const Game &x) { return x.stats().level[category(x, 0)] == 2 && !linked(x); }, h));
	while (!h.encounter().bugs[0].fixed) CHECK(h.apply(act(ACT_COMMAND, category(h, 0), 0)));
	CHECK(!h.apply(act(ACT_COMMAND, category(h, 0), 0))); // a dead bug takes no commands

	// Two misses name the category by elimination.
	Game m = fresh(9);
	m.apply(act(ACT_SELECT_PROJECT));
	const int c0 = category(m, 0);
	CHECK(m.apply(act(ACT_COMMAND, (c0 + 1) % 3, 0)));
	CHECK(m.encounter().bugs[0].ruledOut[(c0 + 1) % 3]);
	CHECK(!m.encounter().bugs[0].revealed);
	CHECK(m.apply(act(ACT_COMMAND, (c0 + 2) % 3, 0)));
	CHECK(m.encounter().bugs[0].revealed);
	CHECK(m.encounter().wrongCommands == 2);
	CHECK(m.day() == 2);
}

static void testEscalation() {
	Game g;
	CHECK(findBoard([](const Game &x) { return x.encounter().bugs[1].traits.rate > 0; }, g));
	const int base = g.needFor(1);
	const int rate = g.encounter().bugs[1].traits.rate;
	CHECK(g.apply(act(ACT_COMMAND, wrongTool(g, 0), 0)));
	CHECK(g.needFor(1) == base + std::min(rate, g.config().escalationCap));
	for (int i = 0; i < 6 && g.day() < g.deadline() - 1; ++i)
		g.apply(act(ACT_COMMAND, wrongTool(g, 0), 0));
	CHECK(g.needFor(1) == base + g.config().escalationCap);

	Config off;
	off.telegraphs = false;
	Game h;
	CHECK(findBoard([](const Game &x) { return x.encounter().bugs[1].traits.rate > 0; }, h, off));
	const int before = h.needFor(1);
	h.apply(act(ACT_COMMAND, wrongTool(h, 0), 0));
	CHECK(h.needFor(1) == before);
}

static void testEvaluate() {
	// The -42 gag is free and changes nothing.
	Game g = fresh(5);
	g.apply(act(ACT_SELECT_PROJECT));
	for (int i = 0; i < 30; ++i) CHECK(g.apply(act(ACT_EVALUATE)));
	CHECK(g.day() == 0);
	CHECK(g.phase() == PHASE_ENCOUNTER);
	CHECK(g.record().cheatSeen);

	// A failed evaluation costs a day.
	g.apply(act(ACT_COMMAND, wrongTool(g, 0), 0));
	const int d = g.day();
	CHECK(g.apply(act(ACT_EVALUATE)));
	CHECK(g.day() == d + g.config().evalCostOnFail);
	CHECK(g.phase() == PHASE_ENCOUNTER);

	// Handing in the two parts is free and worth 100.
	Game h = fresh(5);
	h.apply(act(ACT_SELECT_PROJECT));
	fixBoard(h);
	const int day = h.day();
	CHECK(h.apply(act(ACT_EVALUATE)));
	CHECK(h.day() == day);
	CHECK(h.record().gradePerProject[0] == 100);
	CHECK(h.phase() == PHASE_UPGRADE);

}

static void testLinks() {
	const auto has = [](Link l) {
		return [l](const Game &x) { return x.encounter().bugs[0].traits.link == l && category(x, 0) != category(x, 1); };
	};
	// Hidden: the right command names the bug and does nothing else.
	Game g;
	CHECK(findBoard(has(LINK_HIDES), g));
	CHECK(g.hiddenBy(1) == 0 && g.hiddenBy(0) == -1);
	CHECK(g.apply(act(ACT_COMMAND, category(g, 1), 1)));
	CHECK(g.encounter().bugs[1].revealed && g.encounter().bugs[1].progress == 0 && g.day() == 1);
	while (!g.encounter().bugs[0].fixed) CHECK(g.apply(act(ACT_COMMAND, category(g, 0), 0)));
	CHECK(g.hiddenBy(1) == -1);
	CHECK(g.apply(act(ACT_COMMAND, category(g, 1), 1)));
	CHECK(g.encounter().bugs[1].progress > 0);
	// Helped: fixing it does 1 to the other, whatever that one is.
	Game h;
	CHECK(findBoard(has(LINK_HELPS), h));
	while (!h.encounter().bugs[0].fixed) CHECK(h.apply(act(ACT_COMMAND, category(h, 0), 0)));
	CHECK(h.encounter().bugs[1].progress == 1 && !h.encounter().bugs[1].fixed);
	// About the promised share of projects, both kinds, saying nothing of the type.
	int n = 0, kind[3] = {0, 0, 0}, mem = 0, all = 0;
	for (uint64_t s = 0; s < 3000; ++s) {
		Game x;
		x.startRun("jdoe", s, Config());
		for (int p = 0; p < milestone1ProjectCount(); ++p) {
			const Link a = x.drawnTraits(p, 0).link, b = x.drawnTraits(p, 1).link;
			CHECK(a == LINK_NONE || b == LINK_NONE);
			++n;
			kind[a != LINK_NONE ? a : b]++;
			if (a != LINK_NONE) { ++all; if (bugDef(x.drawnBug(p, 0)).category == CAT_MEM) ++mem; }
		}
	}
	CHECK(std::abs(kind[LINK_NONE] * 100 / n - (100 - Config().linkPercent)) <= 2);
	CHECK(std::abs(kind[LINK_HIDES] - kind[LINK_HELPS]) < n / 20);
	CHECK(std::abs(mem * 100 / all - 33) <= 4);
}

static void testBonus() {
	Config roomy;
	roomy.milestoneDeadline = 100;
	Game g = fresh(5, roomy);
	g.apply(act(ACT_SELECT_PROJECT));
	CHECK(!g.apply(act(ACT_COMMAND, 0, 2))); // not before the board is clear
	fixBoard(g);
	CHECK(g.encounter().bonusOpen && g.openBugs() == 3 && !g.bonusDone());
	CHECK(g.encounter().bugs[2].def != g.encounter().bugs[0].def && g.encounter().bugs[2].def != g.encounter().bugs[1].def);

	// Started and left: still 100, and nothing is earned.
	Game left = g;
	CHECK(left.apply(act(ACT_COMMAND, wrongTool(left, 2), 2)));
	CHECK(left.apply(act(ACT_EVALUATE)));
	CHECK(left.record().gradePerProject[0] == 100 && !left.firstFree());

	// Done: 125, and one free command in each later project.
	const int from = g.day();
	const int days = g.bonusDaysFor(g.encounter().project, g.stats());
	while (!g.bonusDone()) CHECK(g.apply(act(ACT_COMMAND, category(g, 2), 2)));
	CHECK(g.day() == from + days);
	CHECK(!g.apply(act(ACT_COMMAND, 0, 2)));
	CHECK(g.firstFree());
	CHECK(g.apply(act(ACT_EVALUATE)));
	CHECK(g.record().gradePerProject[0] == 125 && g.record().bonusParts == 1);
	CHECK(g.record().daysPerProject[0] >= g.record().perfectPerProject[0]);
	for (int p = 1; p < 3; ++p) {
		g.apply(g.legalActions()[0]); // the upgrade
		g.apply(g.legalActions()[0]); // the next project
		const int day = g.day();
		CHECK(g.apply(act(ACT_COMMAND, wrongTool(g, 0), 0)) && g.day() == day);
		CHECK(g.apply(act(ACT_COMMAND, wrongTool(g, 0), 0)) && g.day() == day + 1);
		fixBoard(g);
		CHECK(g.apply(act(ACT_EVALUATE)));
	}
	const RunRecord &r = g.record();
	CHECK(r.cleared && r.daysFixing + r.daysRuling + r.daysFailed == r.days);
}

// Plays a whole run with correct tools, taking the first upgrade offered.
static Game playClean(uint64_t seed, const Config &cfg) {
	Game g = fresh(seed, cfg);
	for (int guard = 0; guard < 20 && !g.runOver(); ++guard) {
		if (g.phase() == PHASE_PROJECT_SELECT) g.apply(g.legalActions()[0]);
		else if (g.phase() == PHASE_UPGRADE)   g.apply(g.legalActions()[0]);
		else { fixBoard(g); if (g.phase() == PHASE_ENCOUNTER) g.apply(act(ACT_EVALUATE)); }
	}
	return g;
}

static void testRunAndDeadline() {
	Config roomy;
	roomy.milestoneDeadline = 100;
	Game g = playClean(11, roomy);
	CHECK(g.phase() == PHASE_RUN_SUMMARY);
	CHECK(g.record().cleared && !g.record().blackholed);
	CHECK(g.record().projectsDone == 3);
	CHECK(g.upgradesLeft() == 0);
	CHECK(g.record().days >= g.perfectDays());
	int sum = 0;
	for (int c = 0; c < CAT_COUNT; ++c) sum += g.stats().level[c];
	CHECK(sum == 6); // 3 base + starting skill + two upgrades, no third

	// Exactly enough days: the last pass is free, so it still clears.
	Config exact = roomy;
	exact.milestoneDeadline = g.record().days;
	Game h = playClean(11, exact);
	CHECK(h.phase() == PHASE_RUN_SUMMARY);
	CHECK(h.day() == exact.milestoneDeadline);

	// One day short: blackholed, and nothing more is accepted.
	Config shortBy = roomy;
	shortBy.milestoneDeadline = g.record().days - 1;
	Game i = playClean(11, shortBy);
	CHECK(i.phase() == PHASE_BLACKHOLE);
	CHECK(i.record().blackholed && !i.record().cleared);
	CHECK(i.day() == shortBy.milestoneDeadline);
	CHECK(i.legalActions().empty());
	CHECK(!i.apply(act(ACT_EVALUATE)));
}

static void testUpgrades() {
	Game g = fresh(5);
	g.apply(act(ACT_SELECT_PROJECT));
	fixBoard(g);
	g.apply(act(ACT_EVALUATE));
	CHECK(g.phase() == PHASE_UPGRADE);
	const int sk = g.startingSkill();
	CHECK(g.apply(act(ACT_UPGRADE, 0, 0, 0, sk))); // Lv3
	CHECK(g.stats().level[sk] == 3);
	CHECK(g.progressFor(sk) == g.config().progressAtLv2);
	g.apply(g.legalActions()[0]); // open the next project
	// Lv3 passive: every bug is either named or has that category ruled out.
	for (int b = 0; b < g.encounter().bugCount; ++b) {
		const BugState &bs = g.encounter().bugs[b];
		if (category(g, b) == sk) CHECK(bs.revealed);
		else                      CHECK(bs.ruledOut[sk]);
	}
	fixBoard(g);
	g.apply(act(ACT_EVALUATE));
	if (g.phase() == PHASE_UPGRADE) CHECK(!g.apply(act(ACT_UPGRADE, 0, 0, 0, sk)));
}

// The labels a player sees must not say what kind of bug it is.
static void testTraits() {
	std::map<std::string, std::vector<int> > seen; // project + label -> categories
	int redealt = 0;
	const int runs = 6000;
	for (uint64_t s = 0; s < runs; ++s) {
		Game g, h;
		g.startRun("jdoe", s, Config());
		h.startRun("jdoe", s, Config());
		if (g.redeals()) ++redealt;
		if (g.perfectDays() > g.deadline()) CHECK(false); // every deal can be won
		for (int p = 0; p < milestone1ProjectCount(); ++p)
			for (int b = 0; b < 2; ++b) {
				const BugTraits &t = g.drawnTraits(p, b), &u = h.drawnTraits(p, b);
				if (t.need != u.need || t.rate != u.rate) CHECK(false); // a seed is a run
				std::vector<int> &n = seen[std::to_string(p) + "/" + std::to_string(t.need) + "/" + std::to_string(t.rate)];
				n.resize(CAT_COUNT);
				n[bugDef(g.drawnBug(p, b)).category]++;
			}
	}
	CHECK(seen.size() == 12); // calm, slow, fast and long, in all three projects
	for (std::map<std::string, std::vector<int> >::const_iterator it = seen.begin(); it != seen.end(); ++it) {
		int pool[CAT_COUNT] = {0, 0, 0}, total = 0;
		const ProjectDefinition &pd = projectDef(it->first[0] - '0');
		for (int i = 0; i < pd.bugPoolSize; ++i) pool[bugDef(pd.bugPool[i]).category]++;
		for (int c = 0; c < CAT_COUNT; ++c) total += it->second[c];
		for (int c = 0; c < CAT_COUNT; ++c) // the same mix as the project itself
			CHECK(std::abs(static_cast<double>(it->second[c]) / total -
			               static_cast<double>(pool[c]) / pd.bugPoolSize) < 0.07);
	}
	CHECK(redealt < runs / 100);

	// A deadline nothing fits still deals, with bugs that never spread.
	Config tight;
	tight.milestoneDeadline = 2;
	Game g;
	g.startRun("jdoe", 1, tight);
	for (int p = 0; p < milestone1ProjectCount(); ++p)
		for (int b = 0; b < 2; ++b)
			CHECK(g.drawnTraits(p, b).rate == 0 && g.drawnTraits(p, b).need == tight.progressToFix);
}

static void testValgrindHint() {
	// Aimed at one bug, it names the other if that is Memory...
	Game g;
	CHECK(findBoard([](const Game &x) { return category(x, 0) != CAT_MEM && category(x, 1) == CAT_MEM; }, g));
	const int need = g.needFor(1);
	CHECK(g.apply(act(ACT_COMMAND, TOOL_VALGRIND, 0)));
	CHECK(g.encounter().bugs[0].ruledOut[CAT_MEM] && g.encounter().bugs[1].revealed);
	CHECK(g.encounter().bugs[1].progress == 0 && g.needFor(1) >= need); // a hint, not a fix
	CHECK(g.encounter().wrongCommands == 1 && g.day() == 1);
	// ...and rules it out if not, on a hit as well as a miss.
	Game h;
	CHECK(findBoard([](const Game &x) { return category(x, 0) == CAT_MEM && category(x, 1) != CAT_MEM; }, h));
	Game quiet = h;
	CHECK(h.apply(act(ACT_COMMAND, TOOL_VALGRIND, 0)));
	CHECK(h.encounter().bugs[1].ruledOut[CAT_MEM] && !h.encounter().bugs[1].revealed);
	// With one more type out of the way, elimination names it.
	Game m;
	CHECK(findBoard([](const Game &x) { return category(x, 0) == CAT_RUN && category(x, 1) == CAT_RUN; }, m));
	m.apply(act(ACT_COMMAND, TOOL_STRACE, 1));
	CHECK(!m.encounter().bugs[1].revealed);
	m.apply(act(ACT_COMMAND, TOOL_VALGRIND, 0));
	CHECK(m.encounter().bugs[1].revealed);
	// The other commands say nothing about it.
	quiet.apply(act(ACT_COMMAND, TOOL_GDB, 0));
	for (int c = 0; c < CAT_COUNT; ++c) CHECK(!quiet.encounter().bugs[1].ruledOut[c]);
	Config off;
	off.valgrindHints = false;
	Game n;
	CHECK(findBoard([](const Game &x) { return category(x, 0) != CAT_MEM && category(x, 1) == CAT_MEM; }, n, off));
	n.apply(act(ACT_COMMAND, TOOL_VALGRIND, 0));
	CHECK(!n.encounter().bugs[1].revealed);
}

static void testLostRun() {
	Game g = fresh(5);
	CHECK(g.minDaysLeft() == 2 && !g.lost());       // two bugs each, a day each, make -j and a hack a project
	Config honest;
	honest.hacks = false;
	CHECK(fresh(5, honest).minDaysLeft() == 5);
	CHECK(!g.apply(act(ACT_GIVE_UP)));              // not while it can be won
	g.apply(act(ACT_SELECT_PROJECT));
	g.apply(act(ACT_COMMAND, wrongTool(g, 0), 0));
	int guard = 0;
	while (!g.lost() && ++guard < 20) {
		CHECK(g.day() + g.minDaysLeft() <= g.deadline());
		CHECK(!g.apply(act(ACT_GIVE_UP)));
		g.apply(act(ACT_EVALUATE));
	}
	CHECK(g.lost() && !g.runOver() && g.day() < g.deadline());
	bool said = false, offered = false;
	for (size_t i = 0; i < g.log().size(); ++i)
		said = said || g.log()[i].text.find("no longer be won") != std::string::npos;
	const std::vector<Action> legal = g.legalActions();
	for (size_t i = 0; i < legal.size(); ++i) offered = offered || legal[i].kind == ACT_GIVE_UP;
	CHECK(said && offered);
	const int day = g.day();
	CHECK(g.apply(act(ACT_GIVE_UP)));
	CHECK(g.phase() == PHASE_BLACKHOLE && g.record().blackholed && g.record().gaveUp);
	CHECK(g.record().days == day);
	CHECK(g.record().daysRuling == 1 && g.record().daysFailed == day - 1 && g.record().daysFixing == 0);
	CHECK(!g.apply(act(ACT_GIVE_UP)));
	SaveRecord r;
	applyRun(r, g.record());
	CHECK(r.runs == 1 && r.blackholed == 1); // it counts, so quitting hides nothing
}

// Works on `bug` with the right command until one progress is left.
static bool toLast(Game &g, int bug) {
	for (int i = 0; i < 6 && g.phase() == PHASE_ENCOUNTER && !g.canHack(bug); ++i)
		if (!g.apply(act(ACT_COMMAND, category(g, bug), bug))) return false;
	return g.canHack(bug);
}

static bool said(const Game &g, const char *what) {
	for (size_t i = g.lastActionStart(); i < g.log().size(); ++i)
		if (g.log()[i].text.find(what) != std::string::npos) return true;
	return false;
}

static void testHack() {
	int through = 0, caught = 0, lastDay = 0, lastDayLost = 0;
	int odds[7] = {0}, strict[7] = {0};
	for (uint64_t seed = 1; seed <= 600; ++seed) {
		Game g = fresh(seed);
		const int project = static_cast<int>(seed % 3);
		CHECK(g.apply(act(ACT_SELECT_PROJECT, 0, 0, project)));
		CHECK(said(g, "The evaluator for this one reads the code"));
		CHECK(!g.canHack(0) && !g.apply(act(ACT_HACK, 0, 0)));   // nothing done on it yet
		CHECK(!g.apply(act(ACT_HACK, 0, 2)) && !g.apply(act(ACT_HACK, 0, -1)));
			size_t told = 0;
		// Fix one bug, leave the other a progress short, hack that.
		const int first = g.hiddenBy(0) == 1 ? 1 : 0, second = 1 - first;
		for (int i = 0; i < 8 && !g.encounter().bugs[first].fixed; ++i)
			g.apply(act(ACT_COMMAND, category(g, first), first));
		if (g.encounter().bugs[second].fixed || !toLast(g, second)) continue;
		for (size_t i = 0; i < g.log().size(); ++i) // the price comes before the offer, once
			told += g.log()[i].text.find("a dirty hack covers it") != std::string::npos;
		CHECK(told == 1);
		const int day = g.day(), cmds = g.encounter().commandsRun;
		CHECK(g.apply(act(ACT_HACK, 0, second)));
		CHECK(g.day() == day && g.encounter().commandsRun == cmds);
		CHECK(g.encounter().bugs[second].fixed && g.hackPending() && g.record().hacks == 1);
		CHECK(!g.encounter().bonusOpen);                         // it gives up the bonus
		CHECK(!g.apply(act(ACT_HACK, 0, second)));               // one a project
		odds[g.hackOdds(project)]++;
		Game again = g;                                          // the outcome is already settled
		CHECK(g.apply(act(ACT_EVALUATE)));
		CHECK(again.apply(act(ACT_EVALUATE)) && again.phase() == g.phase() && again.day() == g.day());
		if (g.encounter().passed) {
			through++;
			CHECK(g.day() == day && g.record().gradePerProject[0] == 100 && g.record().hacksCaught == 0);
			continue;
		}
		caught++;
		strict[g.hackOdds(project)]++;
		CHECK(g.day() == day + 1 && g.record().daysFailed == 1 && g.record().hacksCaught == 1);
		if (g.runOver()) continue;
		const BugState &b = g.encounter().bugs[second];
		CHECK(!b.fixed && !b.hacked && b.revealed && g.needFor(second) - b.progress == 1);
		CHECK(!g.canHack(second));
		CHECK(g.apply(act(ACT_COMMAND, category(g, second), second)));
		CHECK(b.fixed && !g.encounter().bonusOpen);
		if (g.phase() == PHASE_ENCOUNTER) {
			CHECK(g.apply(act(ACT_EVALUATE)) && g.encounter().passed);
			CHECK(g.day() == day + 2);                           // caught costs two days in all
		}
	}
	CHECK(through > 100 && caught > 100);
	for (int o = 2; o <= 4; ++o) { // the odds on screen are the odds dealt
		CHECK(odds[o] > 60);
		CHECK(std::abs(6.0 * strict[o] / odds[o] - o) < 1.0);
	}

	// Out of days on the last project, one progress short: the hack is the
	// last chance, and being caught is the end.
	for (uint64_t seed = 1; seed <= 400; ++seed) {
		Game g = fresh(seed);
		while (g.phase() != PHASE_BLACKHOLE && g.projectsRemaining().size() > 1) {
			if (g.phase() == PHASE_UPGRADE) g.apply(act(ACT_UPGRADE, 0, 0, 0, g.stats().level[0] < 3 ? 0 : 1));
			else if (g.phase() == PHASE_PROJECT_SELECT) g.apply(act(ACT_SELECT_PROJECT, 0, 0, g.projectsRemaining()[0]));
			else { fixBoard(g); g.apply(act(ACT_EVALUATE)); }
		}
		if (g.phase() == PHASE_UPGRADE) g.apply(act(ACT_UPGRADE, 0, 0, 0, g.stats().level[1] < 3 ? 1 : 2));
		if (g.runOver()) continue;
		g.apply(act(ACT_SELECT_PROJECT, 0, 0, g.projectsRemaining()[0]));
		const int first = g.hiddenBy(0) == 1 ? 1 : 0, second = 1 - first;
		for (int i = 0; i < 8 && g.phase() == PHASE_ENCOUNTER && !g.encounter().bugs[first].fixed; ++i)
			g.apply(act(ACT_COMMAND, category(g, first), first));
		if (g.runOver() || g.encounter().bugs[second].fixed || !toLast(g, second)) continue;
		while (g.day() < g.deadline()) g.apply(act(ACT_EVALUATE)); // burn what is left
		CHECK(g.phase() == PHASE_ENCOUNTER && !g.lost());
		CHECK(!g.apply(act(ACT_COMMAND, category(g, second), second)));
		Game early = g;
		CHECK(early.apply(act(ACT_EVALUATE)) && early.phase() == PHASE_BLACKHOLE);
		CHECK(g.apply(act(ACT_HACK, 0, second)) && g.phase() == PHASE_ENCOUNTER);
		CHECK(g.apply(act(ACT_EVALUATE)) && g.runOver() && g.day() == g.deadline());
		(g.record().cleared ? lastDay : lastDayLost)++;
	}
	CHECK(lastDay > 5 && lastDayLost > 5);

	Config off;
	off.hacks = false;
	Game n = fresh(3, off);
	n.apply(act(ACT_SELECT_PROJECT));
	CHECK(!toLast(n, 0) && !toLast(n, 1));
}

static void testSaves() {
	CHECK(sanitiseUser("../../etc/passwd") == "etcpasswd");
	CHECK(sanitiseUser("") == "student");
	CHECK(sanitiseUser("../.") == "student");
	CHECK(sanitiseUser(std::string(80, 'a')).size() == 32);

	SaveRecord a, b;
	RunRecord win;  win.cleared = true; win.days = 9; win.bestGrade = 125;
	RunRecord loss; loss.blackholed = true; loss.days = 12;
	applyRun(a, win);
	applyRun(a, loss);
	win.days = 11;
	applyRun(a, win);
	CHECK(a.runs == 3 && a.clears == 2 && a.blackholed == 1);
	CHECK(a.bestScore == 9 && a.bestGrade == 125);
	CHECK(!a.lastLogin.empty());
	CHECK(storeSave("unit_a", a));
	applyRun(b, loss);
	CHECK(storeSave("unit_b", b));
	SaveRecord ra, rb, none;
	SaveRecord apart;
	CHECK(!loadSave("unit_a", apart, kNewCombat)); // the separate version has its own
	CHECK(storeSave("unit_a", b, kNewCombat));
	CHECK(loadSave("unit_a", ra));
	CHECK(loadSave("unit_b", rb));
	CHECK(ra.runs == 3 && ra.clears == 2 && ra.bestScore == 9 && ra.lastLogin == a.lastLogin);
	CHECK(rb.runs == 1 && rb.clears == 0 && rb.blackholed == 1); // logins stay separate
	CHECK(!loadSave("unit_nobody", none));
}

static Loadout only(int eq) { return Loadout(1u << eq); }

static void testGear() {
	const Config cfg;
	CHECK(Loadout(0xFFFFFFFFu).mask == Loadout::ALL && Loadout::ALL == 0x3F);
	CHECK(Loadout(0x3F).count() == 6 && !Loadout().has(EQ_COFFEE) && !Loadout(0x3F).has(EQ_COUNT));
	static const int kCost[EQ_COUNT] = {30, 50, 70, 100, 130, 180};
	for (int i = 0; i < EQ_COUNT; ++i) {
		CHECK(equipmentDef(i).id == i && equipmentDef(i).cost == kCost[i]);
		CHECK(CellGrid::visualWidth(equipmentDef(i).brief) <= 25);   // a card on the smallest phone
		CHECK(CellGrid::visualWidth(equipmentDef(i).flavor) <= 70);  // a line on a desk
		CHECK(CellGrid::visualWidth(equipmentDef(i).name) <= 31);
	}

	// The same seed is the same run, whatever is worn, and never a longer one.
	for (uint64_t s = 1; s <= 200; ++s) {
		const Game bare = fresh(s);
		for (uint32_t m = 1; m < 64; m = m * 2 + 1) {
			const Game g = fresh(s, cfg, Loadout(m));
			bool same = g.redeals() == bare.redeals() && g.startingSkill() == bare.startingSkill();
			for (int p = 0; p < 3; ++p) {
				same = same && g.hackOdds(p) == bare.hackOdds(p);
				for (int b = 0; b < 3; ++b) same = same && g.drawnBug(p, b) == bare.drawnBug(p, b);
				for (int b = 0; b < 2; ++b)
					same = same && g.drawnTraits(p, b).need == bare.drawnTraits(p, b).need &&
					       g.drawnTraits(p, b).rate == bare.drawnTraits(p, b).rate &&
					       g.drawnTraits(p, b).link == bare.drawnTraits(p, b).link;
			}
			CHECK(same && g.perfectDays() <= bare.perfectDays());
		}
	}

	Game g = fresh(5, cfg, only(EQ_COFFEE));
	CHECK(g.deadline() == 13 && g.daysLeft() == 13 && fresh(5).deadline() == 11);
	g.apply(act(ACT_SELECT_PROJECT));
	g.apply(act(ACT_COMMAND, wrongTool(g, 0), 0));
	while (g.phase() == PHASE_ENCOUNTER) g.apply(act(ACT_EVALUATE)); // the last two days are real
	CHECK(g.phase() == PHASE_BLACKHOLE && g.day() == 13);

	int ducked = 0, named = 0;
	for (uint64_t s = 1; s <= 100; ++s) {
		Game a = fresh(s, cfg, only(EQ_DUCK)), b = fresh(s, cfg, only(EQ_DUCK));
		a.apply(act(ACT_SELECT_PROJECT)); b.apply(act(ACT_SELECT_PROJECT));
		int out = 0;
		for (int c = 0; c < CAT_COUNT; ++c) {
			out += a.encounter().bugs[0].ruledOut[c];
			CHECK(a.encounter().bugs[0].ruledOut[c] == b.encounter().bugs[0].ruledOut[c]);
			CHECK(!a.encounter().bugs[1].ruledOut[c]);
		}
		CHECK(out == 1 && !a.encounter().bugs[0].ruledOut[category(a, 0)] && a.day() == 0);
		++ducked;
		// With Lv3 having ruled one out already, the duck settles it.
		for (int p = 0; p < 2 && !a.runOver(); ++p) {
			fixBoard(a); a.apply(act(ACT_EVALUATE));
			if (a.phase() != PHASE_UPGRADE) break;
			a.apply(act(ACT_UPGRADE, 0, 0, 0, a.startingSkill()));
			if (a.phase() != PHASE_PROJECT_SELECT) break;
			a.apply(act(ACT_SELECT_PROJECT, 0, 0, a.projectsRemaining()[0]));
			CHECK(a.encounter().bugs[0].revealed);
			++named;
			break;
		}
	}
	CHECK(ducked == 100 && named > 80);

	CHECK(fresh(5, cfg, only(EQ_HEADPHONES)).escalationCap() == 1 && fresh(5).escalationCap() == 2);
	int quiet = 0;
	for (uint64_t s = 1; s <= 300; ++s) {
		Game q = fresh(s, cfg, only(EQ_HEADPHONES));
		q.apply(act(ACT_SELECT_PROJECT));
		if (!q.encounter().bugs[1].traits.rate) continue;
		for (int i = 0; i < 3 && !q.encounter().bugs[0].fixed; ++i) q.apply(act(ACT_COMMAND, wrongTool(q, 0), 0));
		CHECK(q.encounter().bugs[1].extra == 1);
		++quiet;
	}
	CHECK(quiet > 20);

	std::set<int> pairs;
	for (uint64_t s = 1; s <= 100; ++s) {
		const Game z = fresh(s, cfg, only(EQ_ZSHRC));
		const int a = z.startingSkill(), b = z.secondStartingSkill();
		CHECK(b >= 0 && b < CAT_COUNT && a != b && z.stats().level[a] == 2 && z.stats().level[b] == 2);
		CHECK(z.stats().level[3 - a - b] == 1 && b == fresh(s, cfg, only(EQ_ZSHRC)).secondStartingSkill());
		pairs.insert(a * 3 + b);
	}
	CHECK(pairs.size() == 6 && fresh(1).secondStartingSkill() == -1);

	int spared = 0;
	for (uint64_t s = 1; s <= 200; ++s) {
		Game m = fresh(s, cfg, only(EQ_MONITOR));
		m.apply(act(ACT_SELECT_PROJECT));
		CHECK(m.freeMissReady());
		m.apply(act(ACT_COMMAND, category(m, 0), 0)); // a hit costs its day and keeps the free miss
		CHECK(m.day() == 1 && m.freeMissReady());
		if (m.encounter().bugs[1].fixed || m.encounter().bugs[0].fixed) continue;
		const int day = m.day(), extra = m.encounter().bugs[0].extra;
		const int wrong = wrongTool(m, 1);
		m.apply(act(ACT_COMMAND, wrong, 1));
		CHECK(m.day() == day && m.encounter().bugs[0].extra == extra && !m.freeMissReady());
		CHECK(m.encounter().bugs[1].ruledOut[wrong]);
		m.apply(act(ACT_COMMAND, wrong, 1)); // the second one does cost
		CHECK(m.day() == day + 1);
		if (m.encounter().bugs[0].traits.rate && extra < 2) { CHECK(m.encounter().bugs[0].extra > extra); ++spared; }
	}
	CHECK(spared > 10);

	const Game hard = fresh(5, cfg, only(EQ_SANITIZER));
	for (int c = 0; c < CAT_COUNT; ++c) CHECK(hard.progressFor(c) == fresh(5).progressFor(c) + 1);

	// Eval Points: by hand for a full clear, and for a run lost on the way.
	Game w = fresh(5);
	int days = 0;
	while (!w.runOver()) {
		if (w.phase() == PHASE_PROJECT_SELECT) w.apply(act(ACT_SELECT_PROJECT, 0, 0, w.projectsRemaining()[0]));
		else if (w.phase() == PHASE_UPGRADE) w.apply(w.legalActions()[0]);
		else { fixBoard(w); w.apply(act(ACT_EVALUATE)); }
		days = w.day();
	}
	CHECK(w.record().cleared && w.record().bugsFixed == 6 && w.record().epEarned == 6 * 3 + 3 * 10 + 20 + (11 - days) * 4);
	Game roomy;
	Config far; far.milestoneDeadline = 30;
	roomy = fresh(5, far);
	roomy.apply(act(ACT_SELECT_PROJECT));
	fixBoard(roomy);
	const int bonus = roomy.encounter().bugCount;
	while (!roomy.bonusDone()) CHECK(roomy.apply(act(ACT_COMMAND, category(roomy, bonus), bonus)));
	roomy.apply(act(ACT_EVALUATE));
	roomy.apply(roomy.legalActions()[0]);
	roomy.apply(act(ACT_SELECT_PROJECT, 0, 0, roomy.projectsRemaining()[0]));
	roomy.apply(act(ACT_COMMAND, wrongTool(roomy, 0), 0));
	while (!roomy.runOver()) roomy.apply(act(ACT_EVALUATE));
	CHECK(roomy.record().blackholed && roomy.record().epEarned == 3 * 3 + 10 + 5);

	// The new combat has no gear and pays nothing.
	Game n;
	n.startRun("jdoe", 5, newCombatConfig(), Loadout(0x3F));
	CHECK(n.loadout().mask == 0 && n.deadline() == 11);

	// The locker.
	SaveRecord rec;
	RunRecord run; run.blackholed = true; run.epEarned = 81;
	applyRun(rec, run);
	CHECK(rec.evalPoints == 81 && rec.totalEpEarned == 81 && canAffordAnyEquipment(rec));
	CHECK(!buyEquipment(rec, EQ_ZSHRC) && !buyEquipment(rec, -1) && !buyEquipment(rec, EQ_COUNT));
	CHECK(!toggleEquipment(rec, EQ_DUCK) && rec.evalPoints == 81);
	CHECK(buyEquipment(rec, EQ_DUCK) && rec.evalPoints == 31 && loadoutOf(rec).mask == 2);
	CHECK(!buyEquipment(rec, EQ_DUCK) && rec.evalPoints == 31);
	CHECK(buyEquipment(rec, EQ_COFFEE) && rec.evalPoints == 1 && !canAffordAnyEquipment(rec));
	CHECK(toggleEquipment(rec, EQ_DUCK) && loadoutOf(rec).mask == 1 && ownsEquipment(rec, EQ_DUCK));
	CHECK(storeSave("unit_gear", rec));
	SaveRecord back;
	CHECK(loadSave("unit_gear", back) && back.evalPoints == 1 && back.totalEpEarned == 81);
	CHECK(back.gearOwned == 3 && back.gearEquipped == 1 && back.lastLogin == rec.lastLogin);

	// A save from before there was gear still loads; one that lies is cut down.
	const auto write = [](const char *text) { FILE *f = std::fopen("saves/unit_old.sav", "w"); std::fputs(text, f); std::fclose(f); };
	write("runs=7\nclears=1\nblackholed=6\nbest_score=9\nbest_grade=125\ncheat_seen=1\nlast_login=Mon\n");
	CHECK(loadSave("unit_old", back) && back.runs == 7 && back.bestScore == 9 && back.lastLogin == "Mon");
	CHECK(back.evalPoints == 0 && back.gearOwned == 0 && loadoutOf(back).mask == 0);
	write("runs=1\neval_points=-5\ngear_owned=1\ngear_equipped=255\n");
	CHECK(loadSave("unit_old", back) && back.evalPoints == 0 && loadoutOf(back).mask == 1);
}

int main() {
	testContent();
	testStartRun();
	testPhases();
	testCommands();
	testEscalation();
	testEvaluate();
	testRunAndDeadline();
	testUpgrades();
	testLinks();
	testBonus();
	testTraits();
	testValgrindHint();
	testLostRun();
	testHack();
	testSaves();
	testGear();
	std::printf("unit: %d checks, %d failed\n", g_checks, g_fails);
	return g_fails ? 1 : 0;
}
