// Unit tests for src/core.  Plain checks, no framework.  Run from a scratch
// directory: the save tests write ./saves/.

#include <cstdio>
#include <cstdlib>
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

static Game fresh(uint64_t seed, const Config &cfg = Config()) {
	Game g;
	g.startRun("jdoe", seed, cfg);
	g.dismissBoot();
	g.beginMilestone();
	return g;
}

static int category(const Game &g, int bug) { return bugDef(g.encounter().bugs[bug].def).category; }
static int wrongTool(const Game &g, int bug) { return (category(g, bug) + 1) % CAT_COUNT; }

// Fix every bug on the open board with correct commands.
static void fixBoard(Game &g) {
	for (int b = 0; b < g.encounter().bugCount; ++b)
		while (g.phase() == PHASE_ENCOUNTER && !g.encounter().bugs[b].fixed)
			if (!g.apply(act(ACT_COMMAND, category(g, b), b))) return;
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

static void testCommands() {
	Game g;
	CHECK(findBoard([](const Game &x) {
		return x.stats().level[category(x, 0)] == 1 && !bugDef(x.encounter().bugs[0].def).escalates;
	}, g));
	const int cat = category(g, 0);
	CHECK(g.apply(act(ACT_COMMAND, cat, 0)));
	CHECK(g.day() == 1);
	CHECK(g.encounter().bugs[0].progress == 1);
	CHECK(g.encounter().bugs[0].revealed);

	Game h;
	CHECK(findBoard([](const Game &x) { return x.stats().level[category(x, 0)] == 2; }, h));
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
	CHECK(findBoard([](const Game &x) { return bugDef(x.encounter().bugs[1].def).escalates; }, g));
	const int base = g.needFor(1);
	const int rate = bugEscalationRate(g.config(), bugDef(g.encounter().bugs[1].def));
	CHECK(g.apply(act(ACT_COMMAND, wrongTool(g, 0), 0)));
	CHECK(g.needFor(1) == base + std::min(rate, g.config().escalationCap));
	for (int i = 0; i < 6 && g.day() < g.deadline() - 1; ++i)
		g.apply(act(ACT_COMMAND, wrongTool(g, 0), 0));
	CHECK(g.needFor(1) == base + g.config().escalationCap);

	Config off;
	off.telegraphs = false;
	Game h;
	CHECK(findBoard([](const Game &x) { return bugDef(x.encounter().bugs[1].def).escalates; }, h, off));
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

	// Clean pass: 125, free.  Dirty pass: 100.
	Game h = fresh(5);
	h.apply(act(ACT_SELECT_PROJECT));
	fixBoard(h);
	const int day = h.day();
	CHECK(h.apply(act(ACT_EVALUATE)));
	CHECK(h.day() == day);
	CHECK(h.record().gradePerProject[0] == 125);
	CHECK(h.phase() == PHASE_UPGRADE);

	Game i = fresh(5);
	i.apply(act(ACT_SELECT_PROJECT));
	i.apply(act(ACT_COMMAND, wrongTool(i, 0), 0));
	fixBoard(i);
	CHECK(i.apply(act(ACT_EVALUATE)));
	CHECK(i.record().gradePerProject[0] == 100);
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
	CHECK(loadSave("unit_a", ra));
	CHECK(loadSave("unit_b", rb));
	CHECK(ra.runs == 3 && ra.clears == 2 && ra.bestScore == 9 && ra.lastLogin == a.lastLogin);
	CHECK(rb.runs == 1 && rb.clears == 0 && rb.blackholed == 1); // logins stay separate
	CHECK(!loadSave("unit_nobody", none));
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
	testSaves();
	std::printf("unit: %d checks, %d failed\n", g_checks, g_fails);
	return g_fails ? 1 : 0;
}
