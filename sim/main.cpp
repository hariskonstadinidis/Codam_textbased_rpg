// ============================================================================
//  Headless simulation harness.  (spec 12, steps 1 and 2)
//
//  Plays thousands of runs with scripted strategies and reports the numbers
//  that tell us whether this is a game or a quiz.  Every design claim in
//  TUNING.md has to come out of here, not out of an argument.
// ============================================================================

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "../src/core/engine.h"
#include "../src/core/save.h"
#include "duel.h"
#include "solver.h"

using namespace codam;

// ---------------------------------------------------------------------------
//  What a player believes about a bug right now.
// ---------------------------------------------------------------------------

struct Prior { double p[CAT_COUNT]; };

// readsSymptoms models the soft advantage (spec 5): a programmer reads a clean
// symptom and knows the category; on a deliberately ambiguous one even they
// are down to two candidates.  Everyone else starts from "could be anything".
static Prior priorFor(const Game &g, int bugIdx, bool readsSymptoms) {
	const BugState &b = g.encounter().bugs[bugIdx];
	const BugDefinition &bd = bugDef(b.def);
	Prior pr;
	if (b.revealed) {
		for (int c = 0; c < CAT_COUNT; ++c) pr.p[c] = (c == bd.category) ? 1.0 : 0.0;
		return pr;
	}
	for (int c = 0; c < CAT_COUNT; ++c) pr.p[c] = 0.0;
	if (bd.readability == READ_PLAIN) {
		// Everyone reads these.  The symptom and the button share a vocabulary.
		pr.p[bd.category] = 1.0;
	} else if (bd.readability == READ_TECHNICAL) {
		if (readsSymptoms) pr.p[bd.category] = 1.0;
		else for (int c = 0; c < CAT_COUNT; ++c) pr.p[c] = 1.0 / CAT_COUNT;
	} else { // READ_AMBIGUOUS
		if (readsSymptoms) {
			pr.p[bd.category] = 0.5;
			pr.p[bd.decoy]    = 0.5;
		} else {
			for (int c = 0; c < CAT_COUNT; ++c) pr.p[c] = 1.0 / CAT_COUNT;
		}
	}
	double sum = 0.0;
	for (int c = 0; c < CAT_COUNT; ++c) {
		if (b.ruledOut[c]) pr.p[c] = 0.0;
		sum += pr.p[c];
	}
	if (sum <= 0.0) { for (int c = 0; c < CAT_COUNT; ++c) pr.p[c] = 1.0 / CAT_COUNT; sum = 1.0; }
	for (int c = 0; c < CAT_COUNT; ++c) pr.p[c] /= sum;
	return pr;
}

static double entropy(const Prior &pr) {
	double h = 0.0;
	for (int c = 0; c < CAT_COUNT; ++c)
		if (pr.p[c] > 0.0) h -= pr.p[c] * std::log2(pr.p[c]);
	return h;
}

// Expected progress, capped at what the bug still needs -- overkill is waste.
static double actionValue(const Game &g, int bugIdx, int tool, const Prior &pr, bool call = false) {
	const BugState &b = g.encounter().bugs[bugIdx];
	const int need = g.needFor(bugIdx) - b.progress;
	const int gain = g.hiddenBy(bugIdx) >= 0 ? 0 : std::min(g.progressFor(toolCategory(tool)) + (call || g.knownFirst(bugIdx) ? g.config().callPay : 0), need);
	double v = pr.p[toolCategory(tool)] * gain;
	if (call) v -= (1.0 - pr.p[toolCategory(tool)]) * g.config().callCost;
	if (gain >= need) v += 0.01 * pr.p[toolCategory(tool)]; // closing beats chipping
	return v;
}

// How much the turn teaches you, whether or not it lands.
static double actionInfo(const Game &g, int bugIdx, int tool, const Prior &pr) {
	(void)g;
	const int c = toolCategory(tool);
	const double hit = pr.p[c];
	if (hit >= 0.999 || hit <= 0.001) return 0.0;
	Prior miss = pr;
	miss.p[c] = 0.0;
	double s = 0.0;
	for (int k = 0; k < CAT_COUNT; ++k) s += miss.p[k];
	for (int k = 0; k < CAT_COUNT; ++k) miss.p[k] /= s;
	return entropy(pr) - (1.0 - hit) * entropy(miss);
}

// ---------------------------------------------------------------------------
//  Per-turn decision quality.  (spec 12: "if most turns have one obvious move,
//  the game is a quiz, not an RPG")
// ---------------------------------------------------------------------------

// A turn is measured by regret: how many days the best button saves over the
// next-best one.  Big margin -> one right answer, the turn is a quiz.  Zero
// margin -> the buttons are interchangeable, the turn is a coin flip.  A small
// nonzero margin is the only thing that is actually a decision.
struct TurnClass {
	double margin;
	int    tiedAtBest;
	bool   tie;      // several buttons are exactly equally good
	bool   close;    // a real decision: cheap to get wrong, not free
	bool   obvious;  // one button is clearly right
};

static const double kCloseBand = 0.35; // days

// What every button is worth from here.  It depends on the setup and the state
// alone, and the same boards come up thousands of times, so it is remembered
// (per thread).
static const std::vector<ActionValue> &solved(const SolverSetup &setup, const StateVec &r, const StateVec &e,
                                              const StateVec &m) {
	std::string key;
	auto put = [&key](const void *p, size_t n) { key.append(static_cast<const char *>(p), n); };
	put(&setup.bugCount, sizeof(setup.bugCount));
	for (int b = 0; b < setup.bugCount; ++b) {
		put(setup.q[b], sizeof(setup.q[b]));
		const int v[7] = {setup.need[b], setup.escalationRate[b], setup.escalated[b], r[b], e[b], m[b],
		                  setup.link[b]};
		put(v, sizeof(v));
	}
	put(setup.gain, sizeof(setup.gain));
	const int rest[] = {setup.cap, setup.telegraphs, setup.hints, setup.boost, setup.boostPay, setup.callPay, setup.callCost};
	put(rest, sizeof(rest));
	static thread_local std::unordered_map<std::string, std::vector<ActionValue> > seen;
	const auto hit = seen.find(key);
	if (hit != seen.end()) return hit->second;
	EncounterSolver solver(setup);
	std::vector<ActionValue> av;
	solver.actions(r, e, m, av);
	return seen[key] = av;
}

static TurnClass measureTurn(const Game &g, bool readsSymptoms, bool trusts) {
	SolverSetup setup = setupFor(g, readsSymptoms, trusts);
	StateVec r, e, m;
	initialState(g, setup, r, e, m);
	const std::vector<ActionValue> &av = solved(setup, r, e, m);

	TurnClass tc = {0.0, 0, false, false, false};
	if (av.empty()) return tc;
	double best = 1e18, second = 1e18;
	for (size_t i = 0; i < av.size(); ++i) best = std::min(best, av[i].days);
	for (size_t i = 0; i < av.size(); ++i) {
		if (av[i].days <= best + 1e-9) { tc.tiedAtBest++; continue; }
		second = std::min(second, av[i].days);
	}
	tc.margin = (second > 1e17) ? 0.0 : (second - best);
	// Several buttons that are exactly equally good is a coin flip however far
	// away the next distinct option sits -- the player cannot choose wrongly.
	if (tc.tiedAtBest > 1)           tc.tie = true;
	else if (tc.margin < kCloseBand) tc.close = true;
	else                             tc.obvious = true;
	return tc;
}

// ---------------------------------------------------------------------------
//  Strategies
// ---------------------------------------------------------------------------

// Two axes, deliberately: what the player KNOWS (can they read a technical
// symptom?) and how much CARE they take (do they plan the order, or just press
// the strongest button?).  Everything the brief asks about falls out of the
// 2x2:  lay/coder measures whether knowledge is a gate;  greedy/expert
// measures whether thinking is rewarded.
enum StratId {
	S_RANDOM,      // presses anything
	S_STUBBORN,    // never changes command after a miss
	S_ONENOTE,     // always its single strongest tool, forever
	S_LAY,         // plain symptoms only, plays greedily
	S_LAYEXPERT,   // plain symptoms only, plays the encounter optimally
	S_LAYTRUST,    // the same, but goes by what the project is mostly made of
	S_CODER,       // reads every symptom, plays greedily
	S_CODEEXPERT,  // reads every symptom, plays the encounter optimally
	S_CODEEXPERT_STACK, // TEMPORARY (trait 4 A/B, see GAME_DESIGN_AUDIT.md):
	                    // coder-expert, but forces the second upgrade to
	                    // stack the first skill to Lv3 instead of spreading.
	S_LAYEXPERT_STACK,  // same forced stack, but for the less-informed player
	                    // (lay-expert), who benefits more from Lv3's passive.
	S_LAYHONEST,   // lay-expert that never hacks
	S_LAYHACKER,   // lay-expert that hacks whenever it can
	S_LAYSHY,      // daily rules: lay-expert that never calls a type
	S_LAYSURE,     // lay-expert that always calls one
	S_PERFECT,     // knows every category outright
	S_COUNT
};

static const char *kStratName[S_COUNT] = {
	"random", "stubborn", "one-note", "lay", "lay-expert", "lay-trusting",
	"coder", "coder-expert", "coder-expert-stack", "lay-expert-stack", "lay-honest", "lay-hacker", "lay-shy", "lay-sure", "perfect"
};

// Everyone who plans.
static bool isExpert(StratId s) {
	return s == S_LAYEXPERT || s == S_LAYTRUST || s == S_CODEEXPERT || s == S_LAYHONEST ||
	       s == S_LAYHACKER || s == S_LAYSHY || s == S_LAYSURE || s == S_LAYEXPERT_STACK || s == S_CODEEXPERT_STACK;
}

static bool readsSymptoms(StratId s) {
	return s == S_CODER || s == S_CODEEXPERT || s == S_CODEEXPERT_STACK || s == S_PERFECT;
}

static bool forcesStack(StratId s) {
	return s == S_CODEEXPERT_STACK || s == S_LAYEXPERT_STACK;
}

struct StratMemory {
	int lockedBug  = -1;   // stubborn only
	int lockedTool = -1;
	int firstUpgrade = -1; // S_CODEEXPERT_STACK only
	std::shared_ptr<const DuelSolver> duel; // new combat: the board being played
	int duelProject = -1;
	bool duelBonus = false;
};

// How much of a project's pool sits in each category -- the only thing you
// know about a project before you open it.  ("Libft is memory-leaning".)
static void poolWeights(int project, double w[CAT_COUNT]) {
	const ProjectDefinition &pd = projectDef(project);
	for (int c = 0; c < CAT_COUNT; ++c) w[c] = 0.0;
	for (int i = 0; i < pd.bugPoolSize; ++i) w[bugDef(pd.bugPool[i]).category] += 1.0;
	for (int c = 0; c < CAT_COUNT; ++c) w[c] /= pd.bugPoolSize;
}

static Action pickCommandByValue(const Game &g, bool readsSymptoms) {
	Action best; best.kind = ACT_COMMAND; best.bug = 0; best.tool = 0;
	double bestV = -1.0;
	for (int b = 0; b < g.encounter().bugCount; ++b) {
		if (g.encounter().bugs[b].fixed) continue;
		Prior pr = priorFor(g, b, readsSymptoms);
		for (int t = 0; t < TOOL_COUNT; ++t) {
			if (projectDef(g.encounter().project).toolDisabled[t]) continue;
			for (int call = 0; call <= (g.canCall(b) ? 1 : 0); ++call) {
				double v = actionValue(g, b, t, pr, call != 0);
				// Break exact ties toward the option that teaches you more.
				v += 1e-4 * actionInfo(g, b, t, pr);
				if (v > bestV) { bestV = v; best.bug = b; best.tool = t; best.call = call != 0; }
			}
		}
	}
	return best;
}

// Plays the encounter exactly as well as it can be played given only what a
// player is allowed to know.  The gap between this and `informed` is the room
// the game leaves for skill.
enum Calling { CALL_WEIGHED, CALL_NEVER, CALL_ALWAYS };
static Action solverCommand(const Game &g, bool readsSymptoms, bool omniscient = false,
                            bool trusts = false, Calling how = CALL_WEIGHED) {
	SolverSetup setup = setupFor(g, readsSymptoms, trusts);
	if (omniscient) {
		// Collapse the prior onto the truth: the perfect player knows.
		const EncounterState &ee = g.encounter();
		for (int b = 0; b < ee.bugCount; ++b) {
			for (int c = 0; c < CAT_COUNT; ++c) setup.q[b][c] = 0.0;
			setup.q[b][bugDef(ee.bugs[b].def).category] = 1.0;
		}
	}
	StateVec r, e, m;
	initialState(g, setup, r, e, m);

	const std::vector<ActionValue> &av = solved(setup, r, e, m);
	Action a; a.kind = ACT_COMMAND; a.bug = 0; a.tool = 0;
	double best = 1e18;
	for (size_t i = 0; i < av.size(); ++i) {
		if (how == CALL_NEVER && av[i].call) continue;
		if (how == CALL_ALWAYS && !av[i].call && g.canCall(av[i].bug)) continue;
		if (av[i].days < best) { best = av[i].days; a.bug = av[i].bug; a.tool = av[i].tool; a.call = av[i].call; }
	}
	return a;
}

static Action pass() { Action a; a.kind = ACT_EVALUATE; return a; }

// Fewest days for the projects in `mask` once the current one is handed in.
static int afterPass(const Game &g, unsigned mask, bool firstFree) {
	if (!mask) return 0;
	int best = 1 << 20;
	if (g.upgradesLeft() > 0)
		for (int s = 0; s < CAT_COUNT; ++s) {
			if (g.stats().level[s] >= g.config().maxLevel) continue;
			PlayerStats st = g.stats(); st.level[s]++;
			best = std::min(best, g.bestLine(st, mask, g.upgradesLeft() - 1, firstFree, g.hasBonus()));
		}
	else best = g.bestLine(g.stats(), mask, 0, firstFree, g.hasBonus());
	return best;
}

static Action perfectAction(const Game &g) {
	Action a;
	if (g.phase() == PHASE_PROJECT_SELECT) {
		// Take the project that begins the cheapest complete line.
		unsigned mask = 0;
		for (size_t i = 0; i < g.projectsRemaining().size(); ++i)
			mask |= (1u << g.projectsRemaining()[i]);
		int bestP = g.projectsRemaining()[0], bestD = 1 << 20;
		for (size_t i = 0; i < g.projectsRemaining().size(); ++i) {
			const int p = g.projectsRemaining()[i];
			const unsigned rest = mask & ~(1u << p);
			int d = afterPass(g, rest, g.firstFree());
			if (rest && !g.firstFree() && g.hasBonus())
				d = std::min(d, g.bonusDaysFor(p, g.stats()) + afterPass(g, rest, true));
			d += g.idealDaysFor(p, g.stats());
			if (d < bestD) { bestD = d; bestP = p; }
		}
		a.kind = ACT_SELECT_PROJECT; a.project = bestP;
		return a;
	}
	if (g.phase() == PHASE_UPGRADE) {
		unsigned mask = 0;
		for (size_t i = 0; i < g.projectsRemaining().size(); ++i)
			mask |= (1u << g.projectsRemaining()[i]);
		int bestS = -1, bestD = 1 << 20;
		for (int s = 0; s < CAT_COUNT; ++s) {
			if (g.stats().level[s] >= g.config().maxLevel) continue;
			PlayerStats st = g.stats(); st.level[s]++;
			int d = g.bestLine(st, mask, g.upgradesLeft() - 1, g.firstFree(), g.hasBonus());
			if (d < bestD) { bestD = d; bestS = s; }
		}
		a.kind = ACT_UPGRADE; a.skill = (bestS < 0 ? 0 : bestS);
		return a;
	}
	// Encounter: full knowledge, but escalation means the order still matters,
	// so solve it rather than assuming.
	bool anyOpen = false;
	for (int b = 0; b < g.encounter().bugCount; ++b)
		if (!g.encounter().bugs[b].fixed) anyOpen = true;
	if (anyOpen) return solverCommand(g, true, true);
	if (g.encounter().bonusOpen && !g.bonusDone() && !g.firstFree() && g.projectsRemaining().size() > 1) {
		const int at = g.encounter().bugCount;
		const BugState &b = g.encounter().bugs[at];
		const int cat = bugDef(b.def).category, gain = g.progressFor(cat);
		unsigned rest = 0;
		for (size_t i = 0; i < g.projectsRemaining().size(); ++i)
			if (g.projectsRemaining()[i] != g.encounter().project) rest |= 1u << g.projectsRemaining()[i];
		const int cost = (g.needFor(at) - b.progress + gain - 1) / gain;
		if (cost + afterPass(g, rest, true) < afterPass(g, rest, false)) {
			a.kind = ACT_COMMAND; a.bug = at; a.tool = cat;
			return a;
		}
	}
	return pass();
}

// The bonus part is worth it when it should take fewer days than it saves,
// one for every project still to come.
static Action bonusOrPass(const Game &g, bool readsSymptoms, bool trusts) {
	const int later = static_cast<int>(g.projectsRemaining().size()) - 1;
	if (!g.encounter().bonusOpen || g.bonusDone() || g.firstFree() || later < 1) return pass();
	const SolverSetup setup = setupFor(g, readsSymptoms, trusts, true);
	StateVec r, e, m;
	initialState(g, setup, r, e, m, true);
	const std::vector<ActionValue> &av = solved(setup, r, e, m);
	Action a; a.kind = ACT_COMMAND; a.bug = g.encounter().bugCount;
	double best = 1e18;
	for (size_t i = 0; i < av.size(); ++i)
		if (av[i].days < best) { best = av[i].days; a.tool = av[i].tool; a.call = av[i].call; }
	return best < later - 1e-9 ? a : pass();
}

// Expected days to clear the board from here by honest work.  Remembered.
static double daysToClear(const Game &g, bool readsSymptoms, bool trusts) {
	SolverSetup setup = setupFor(g, readsSymptoms, trusts);
	StateVec r, e, m;
	initialState(g, setup, r, e, m);
	const std::vector<ActionValue> &av = solved(setup, r, e, m);
	double best = av.empty() ? 0.0 : 1e18;
	for (size_t i = 0; i < av.size(); ++i) best = std::min(best, av[i].days);
	return best;
}

// Which bug to hack now, or -1.  Weighs the days saved against the odds of
// losing two (the failed evaluation and the fix), and against a bonus part
// given up.  With no days left there is nothing to weigh.
static int hackChoice(const Game &g, bool readsSymptoms, bool trusts, bool always) {
	const EncounterState &e = g.encounter();
	bool any = false;
	for (int b = 0; b < e.bugCount; ++b) any = any || g.canHack(b);
	if (!any) return -1;
	const double now = daysToClear(g, readsSymptoms, trusts);
	const double caught = 2.0 * g.hackOdds(e.project) / 6.0;
	const int later = static_cast<int>(g.projectsRemaining().size()) - 1;
	const double bonus = g.firstFree() || !g.hasBonus() ? 0.0 : std::max(0.0, later - 1.7);
	int pick = -1;
	double bestEv = always || g.daysLeft() <= 0 || (later == 0 && now > g.daysLeft() + 1e-9)
	              ? -1e18 : 1e-9;
	for (int b = 0; b < e.bugCount; ++b) {
		if (!g.canHack(b)) continue;
		Game h = g;
		Action a; a.kind = ACT_HACK; a.bug = b;
		h.apply(a);
		const double ev = now - daysToClear(h, readsSymptoms, trusts) - caught - bonus;
		if (ev > bestEv) { bestEv = ev; pick = b; }
	}
	return pick;
}

// ---------------------------------------------------------------------------
//  The new combat
// ---------------------------------------------------------------------------

static bool trustsMix(StratId s) { return s == S_LAYTRUST; }

// What this player takes each symptom to mean, before trying anything.
static Belief beliefFor(const Game &g, bool readsSymptoms, bool trusts) {
	const EncounterState &e = g.encounter();
	Belief q;
	for (int i = 0; i < 2; ++i) {
		for (int c = 0; c < CAT_COUNT; ++c) q.q[i][c] = c ? 0.0 : 1.0;
		if (e.bonusOpen && i) continue;
		const BugDefinition &bd = bugDef(e.bugs[e.bonusOpen ? e.bugCount : i].def);
		for (int c = 0; c < CAT_COUNT; ++c) q.q[i][c] = 0.0;
		if (bd.readability == READ_PLAIN || (readsSymptoms && bd.readability == READ_TECHNICAL)) {
			q.q[i][bd.category] = 1.0;
		} else if (readsSymptoms) {
			q.q[i][bd.category] += 0.5;
			q.q[i][bd.decoy]    += 0.5;
		} else if (trusts) {
			poolWeights(e.project, q.q[i]);
		} else {
			for (int c = 0; c < CAT_COUNT; ++c) q.q[i][c] = 1.0 / CAT_COUNT;
		}
	}
	return q;
}

static std::shared_ptr<const DuelSolver> makeDuel(const Game &g, const DuelBoard &b, bool readsSymptoms, bool trusts) {
	const Belief q = beliefFor(g, readsSymptoms, trusts);
	const Config &c = g.config();
	std::string key;
	auto put = [&key](const void *p, size_t n) { key.append(static_cast<const char *>(p), n); };
	const uint64_t k = b.key();
	put(&k, sizeof(k));
	put(q.q, sizeof(q.q));
	for (int l = 0; l < CAT_COUNT; ++l) key += g.stats().level[l] >= 2 ? '2' : '1';
	// Shared by every thread; the rules do not change while the program runs.
	static std::mutex lock;
	static std::unordered_map<std::string, std::shared_ptr<const DuelSolver> > seen;
	{
		std::lock_guard<std::mutex> hold(lock);
		const auto hit = seen.find(key);
		if (hit != seen.end()) return hit->second;
	}
	const std::shared_ptr<const DuelSolver> made = std::make_shared<DuelSolver>(b, q, g.stats().level, c);
	std::lock_guard<std::mutex> hold(lock);
	return seen[key] = made;
}

static const DuelSolver &duelFor(const Game &g, StratId s, StratMemory &mem) {
	const EncounterState &e = g.encounter();
	std::vector<DuelSolver::Move> any;
	const DuelBoard b = g.board();
	if (!mem.duel || mem.duelProject != e.project || mem.duelBonus != e.bonusOpen || !mem.duel->moves(b, any)) {
		mem.duel = makeDuel(g, b, readsSymptoms(s), trustsMix(s));
		mem.duelProject = e.project;
		mem.duelBonus = e.bonusOpen;
	}
	return *mem.duel;
}

static TurnClass measureDuel(const Game &g, StratId s, StratMemory &mem) {
	std::vector<DuelSolver::Move> v;
	duelFor(g, s, mem).moves(g.board(), v);
	double best = 1e18, second = 1e18;
	TurnClass tc = {0.0, 0, false, false, false};
	for (const auto &m : v) best = std::min(best, m.value);
	for (const auto &m : v)
		if (m.value <= best + 1e-7) ++tc.tiedAtBest;
		else second = std::min(second, m.value);
	tc.margin = second > 1e17 ? 0.0 : (second - best) / g.config().commandsPerDay;
	if (tc.tiedAtBest > 1)           tc.tie = true;
	else if (tc.margin < kCloseBand) tc.close = true;
	else                             tc.obvious = true;
	return tc;
}

static Action perfectDuel(const Game &g) {
	Action pick = pass();
	int best = 1 << 20;
	Game base = g;
	base.clearLog();
	for (const Action &a : g.legalActions()) {
		if (a.kind == ACT_HACK || a.kind == ACT_GIVE_UP) continue;
		if (a.kind == ACT_EVALUATE && !g.encounter().bonusOpen) continue;
		Game h = base;
		if (!h.apply(a) || h.phase() == PHASE_BLACKHOLE) continue;
		const int total = h.day() + h.commandsToWin();
		if (total < best) { best = total; pick = a; }
	}
	return pick;
}

// What to do on an open board.  Values are in commands.
static Action duelAction(StratId s, const Game &g, StratMemory &mem) {
	const EncounterState &e = g.encounter();
	const Config &c = g.config();
	const int left = g.daysLeft();
	const int later = static_cast<int>(g.projectsRemaining().size()) - 1;
	const DuelBoard b = g.board();
	const bool saves = !g.firstFree() && g.hasBonus() && later > 0;
	const double worth = saves ? later * c.bonusFreeCommands : 0.0;

	if (isExpert(s) && s != S_LAYHONEST) {
		bool any = false;
		for (int i = 0; i < e.bugCount; ++i) any = any || g.canHack(i);
		if (any) {
			const double now = duelFor(g, s, mem).expected(b);
			const double caught = (c.failCommands + 1.0) * g.hackOdds(e.project) / 6.0;
			const double bonus = std::max(0.0, worth - 2.5);
			int pick = -1;
			double bestEv = s == S_LAYHACKER || left <= 0 || (!later && now > left + 1e-9) ? -1e18 : 1e-9;
			for (int i = 0; i < e.bugCount; ++i) {
				if (!g.canHack(i)) continue;
				DuelBoard h = b;
				h.foe[i].work = 0;
				const double after = h.done() ? 0.0
					: makeDuel(g, h, readsSymptoms(s), trustsMix(s))->expected(h);
				const double ev = now - after - caught - bonus;
				if (ev > bestEv) { bestEv = ev; pick = i; }
			}
			if (pick >= 0) { Action a; a.kind = ACT_HACK; a.bug = pick; return a; }
		}
	}
	const int first = e.bonusOpen ? e.bugCount : 0;
	if (b.done()) return pass();
	if (e.bonusOpen) {
		if (!isExpert(s) || !saves) return pass();
		if (duelFor(g, s, mem).expected(b) >= worth - 1e-9) return pass();
	}
	Action a; a.kind = ACT_COMMAND;
	if (isExpert(s)) {
		std::vector<DuelSolver::Move> v;
		duelFor(g, s, mem).moves(b, v);
		double best = 1e18;
		for (const auto &m : v) if (m.value < best - 1e-9) { best = m.value; a.bug = first + m.bug; a.tool = m.tool; }
		return a;
	}
	// Greedy: the most work right now, going by the symptom.
	const Belief q = beliefFor(g, readsSymptoms(s), false);
	double best = -1.0;
	for (int i = 0; i < 2; ++i) {
		if (b.foe[i].work <= 0) continue;
		double all = 0.0;
		for (int t = 0; t < CAT_COUNT; ++t) if (b.foe[i].mask >> t & 1) all += q.q[i][t];
		for (int t = 0; t < TOOL_COUNT; ++t) {
			const bool can = b.foe[i].mask >> t & 1;
			const double p = !can ? 0.0 : all > 0.0 ? q.q[i][t] / all : 0.5;
			const double v = p * std::min(b.foe[i].work, g.stats().level[t] >= 2 ? c.hitRight + c.skillHit : c.hitRight);
			if (v > best + 1e-9) { best = v; a.bug = first + i; a.tool = t; }
		}
	}
	return a;
}

static Action chooseAction(StratId s, const Game &g, Rng &rng, StratMemory &mem) {
	std::vector<Action> legal = g.legalActions();

	if (s == S_PERFECT) return g.config().newCombat ? perfectDuel(g) : g.daily() ? g.perfectDaily() : perfectAction(g);

	if (s == S_RANDOM) {
		// Including EVALUATE, so random finds the -42 gag now and then.
		return legal[rng.roll(static_cast<int>(legal.size()))];
	}

	if (g.phase() == PHASE_PROJECT_SELECT) {
		if (s == S_CODER || isExpert(s)) {
			// Play to your strength: open the project most likely to be full
			// of the thing you are already good at.
			int bestP = g.projectsRemaining()[0];
			double bestW = -1.0;
			for (size_t i = 0; i < g.projectsRemaining().size(); ++i) {
				int p = g.projectsRemaining()[i];
				double w[CAT_COUNT]; poolWeights(p, w);
				double score = 0.0;
				for (int c = 0; c < CAT_COUNT; ++c)
					score += w[c] * (g.stats().level[c] >= 2 ? 1.0 : 0.0);
				if (score > bestW) { bestW = score; bestP = p; }
			}
			Action a; a.kind = ACT_SELECT_PROJECT; a.project = bestP;
			return a;
		}
		return legal[rng.roll(static_cast<int>(legal.size()))];
	}

	if (g.phase() == PHASE_UPGRADE) {
		if (forcesStack(s) && mem.firstUpgrade >= 0 &&
		    g.stats().level[mem.firstUpgrade] < g.config().maxLevel) {
			// TEMPORARY (trait 4 A/B): force the second upgrade to stack the
			// first skill to Lv3 instead of spreading to a fresh one.
			Action a; a.kind = ACT_UPGRADE; a.skill = mem.firstUpgrade;
			return a;
		}
		if (s == S_CODER || isExpert(s)) {
			// Upgrade whichever Lv1 skill the projects you have left are most
			// likely to demand.
			unsigned mask = 0;
			double w[CAT_COUNT] = {0, 0, 0};
			for (size_t i = 0; i < g.projectsRemaining().size(); ++i) {
				double pw[CAT_COUNT]; poolWeights(g.projectsRemaining()[i], pw);
				for (int c = 0; c < CAT_COUNT; ++c) w[c] += pw[c];
				mask |= 1u;
			}
			int bestS = -1; double bestW = -1.0;
			for (int c = 0; c < CAT_COUNT; ++c) {
				if (g.stats().level[c] >= g.config().maxLevel) continue;
				double score = w[c] * (g.stats().level[c] == 1 ? 2.0 : 1.0);
				if (score > bestW) { bestW = score; bestS = c; }
			}
			Action a; a.kind = ACT_UPGRADE; a.skill = (bestS < 0 ? 0 : bestS);
			if (forcesStack(s)) mem.firstUpgrade = a.skill;
			return a;
		}
		if (s == S_ONENOTE || s == S_LAY || s == S_STUBBORN) {
			for (int c = 0; c < CAT_COUNT; ++c) {
				if (g.stats().level[c] == 1) {
					Action a; a.kind = ACT_UPGRADE; a.skill = c;
					return a;
				}
			}
		}
		return legal[rng.roll(static_cast<int>(legal.size()))];
	}

	if (g.config().newCombat && s != S_ONENOTE && s != S_STUBBORN) return duelAction(s, g, mem);

	// Encounter.
	bool clear = true;
	for (int b = 0; b < g.encounter().bugCount; ++b)
		if (!g.encounter().bugs[b].fixed) clear = false;
	if (isExpert(s) && s != S_LAYHONEST) {
		const int b = hackChoice(g, readsSymptoms(s), s == S_LAYTRUST, s == S_LAYHACKER);
		if (b >= 0) { Action a; a.kind = ACT_HACK; a.bug = b; return a; }
	}
	if (clear) {
		if (g.encounter().hackUsed) return pass();
		return isExpert(s) ? bonusOrPass(g, readsSymptoms(s), s == S_LAYTRUST) : pass();
	}

	if (s == S_ONENOTE) {
		int bestT = 0;
		for (int c = 1; c < CAT_COUNT; ++c)
			if (g.stats().level[c] > g.stats().level[bestT]) bestT = c;
		Action a; a.kind = ACT_COMMAND; a.tool = bestT; a.bug = 0;
		for (int b = 0; b < g.encounter().bugCount; ++b)
			if (!g.encounter().bugs[b].fixed) { a.bug = b; break; }
		return a;
	}

	if (s == S_STUBBORN) {
		// Never changes command after a miss.  Re-locks only once the bug it
		// was hammering is gone.
		if (mem.lockedBug < 0 || g.encounter().bugs[mem.lockedBug].fixed) {
			std::vector<int> open;
			for (int b = 0; b < g.encounter().bugCount; ++b)
				if (!g.encounter().bugs[b].fixed) open.push_back(b);
			mem.lockedBug  = open[rng.roll(static_cast<int>(open.size()))];
			mem.lockedTool = rng.roll(TOOL_COUNT);
		}
		Action a; a.kind = ACT_COMMAND; a.bug = mem.lockedBug; a.tool = mem.lockedTool;
		return a;
	}

	if (s == S_LAYSHY || s == S_LAYSURE)
		return solverCommand(g, false, false, false, s == S_LAYSHY ? CALL_NEVER : CALL_ALWAYS);
	if (s == S_LAYEXPERT || s == S_LAYEXPERT_STACK || s == S_LAYHONEST || s == S_LAYHACKER) return solverCommand(g, false);
	if (s == S_LAYTRUST) return solverCommand(g, false, false, true);
	if (s == S_CODEEXPERT || s == S_CODEEXPERT_STACK) return solverCommand(g, true);
	return pickCommandByValue(g, readsSymptoms(s));
}

// ---------------------------------------------------------------------------
//  Reporting
// ---------------------------------------------------------------------------

struct Stats {
	int runs = 0, wins = 0, blackholes = 0, cheats = 0;
	long long totalDays = 0;
	long long hacks = 0, hacksCaught = 0;
	int floorDays = 999, ceilDays = 0;
	std::map<int, int> dayHist;
	long long toolUse[TOOL_COUNT] = {0, 0, 0};
	long long undealt = 0; // new combat: runs that fell back to bugs that do nothing
	long long closeCommand = 0; // close by the length of one command, not of a day
	long long turns = 0, obvious = 0, tie = 0, close = 0;
	double    marginSum = 0.0;
	// The failure the brief actually names: "clicking the same button
	// repeatedly with no decision in between". (spec 4)
	long long repeatTurns = 0, consecutive = 0;
	long long encounters = 0, distinctToolSum = 0;
	long long grade125 = 0, gradePass = 0;
	long long perfectSum = 0;
	long long bonusOffered = 0, bonusTaken = 0, bonusDays = 0;
	long long overPerfect = 0;   // days spent above the run's own perfect line
	// Diagnostic only (see GAME_DESIGN_AUDIT.md): is the tie rate explained
	// by boards where no unfixed bug escalates -- provably order-invariant
	// regardless of anything else -- rather than by category symmetry?
	long long turnsByEsc[3] = {0, 0, 0}, tieByEsc[3] = {0, 0, 0};
	// Finer cut on tie turns specifically: is every unfixed bug's category
	// already known (a pure sequencing tie) or does at least one still carry
	// a genuinely symmetric prior (an honest guess, not a sequencing wash)?
	long long tieAllRevealed = 0, tieSomeUncertain = 0;
	// Of turns with exactly two unfixed escalating bugs: same escalation
	// rate (index 0) vs different (index 1).  Tests whether giving bugs
	// independent escalation rates actually breaks the symmetry of a
	// both-escalating pairing (see GAME_DESIGN_AUDIT.md, trait 1).
	long long turnsEsc2ByRate[2] = {0, 0}, tieEsc2ByRate[2] = {0, 0};
	// Trait 4: across both upgrade picks in a run, is stacking one skill to
	// Lv3 ever actually chosen, or does spreading to two different skills
	// always win? See GAME_DESIGN_AUDIT.md, trait 4.
	long long upgradeRuns = 0, upgradeStacked = 0;
	long long epSum = 0; // Eval Points paid out
	long long calls = 0, callsRight = 0, canCallTurns = 0; // daily rules
};

static void runOne(StratId s, uint64_t seed, const Config &cfg, const Loadout &gear, Stats &st,
                   bool measureTurns) {
	Game g;
	g.startRun("jdoe", seed, cfg, gear);
	g.dismissBoot();
	g.beginMilestone();
	Rng rng(mixSeed(seed, 0xC0DA));
	StratMemory mem;
	int lastTool = -1, lastBug = -1, lastProject = -1;
	unsigned toolsUsedHere = 0;
	int upgradePicks[2] = {-1, -1}, upgradeCount = 0;

	int guard = 0;
	while (!g.runOver() && guard++ < 400) {
		if (g.phase() == PHASE_ENCOUNTER && measureTurns) {
			bool clear = true;
			for (int b = 0; b < g.encounter().bugCount; ++b)
				if (!g.encounter().bugs[b].fixed) clear = false;
			if (!clear) {
				const TurnClass tc = cfg.newCombat ? measureDuel(g, s, mem) : measureTurn(g, readsSymptoms(s), s == S_LAYTRUST);
				st.turns++;
				st.marginSum += tc.margin;
				if (tc.obvious) st.obvious++;
				if (tc.tie)     st.tie++;
				if (tc.close)   st.close++;
				if (tc.close && tc.margin < kCloseBand / (cfg.newCombat ? cfg.commandsPerDay : 1)) st.closeCommand++;

				int escUnfixed = 0;
				bool allRevealed = true;
				int escRates[4], escRateCount = 0;
				for (int b = 0; b < g.encounter().bugCount; ++b) {
					const BugState &bs = g.encounter().bugs[b];
					if (bs.fixed) continue;
					if (bs.traits.rate) {
						escUnfixed++;
						escRates[escRateCount++] = bs.traits.rate;
					}
					if (!bs.revealed) allRevealed = false;
				}
				escUnfixed = std::min(escUnfixed, 2);
				st.turnsByEsc[escUnfixed]++;
				if (tc.tie) {
					st.tieByEsc[escUnfixed]++;
					if (allRevealed) st.tieAllRevealed++;
					else             st.tieSomeUncertain++;
				}
				// Precise cut on the 2-escalating bucket: does the tie rate
				// differ when the two escalating bugs share a rate vs. not?
				if (escRateCount == 2) {
					const bool sameRate = escRates[0] == escRates[1];
					st.turnsEsc2ByRate[sameRate ? 0 : 1]++;
					if (tc.tie) st.tieEsc2ByRate[sameRate ? 0 : 1]++;
				}
			}
		}
		Action a = chooseAction(s, g, rng, mem);
		if (a.kind == ACT_UPGRADE && upgradeCount < 2) upgradePicks[upgradeCount++] = a.skill;
		if (a.kind == ACT_COMMAND) {
			st.toolUse[a.tool]++;
			if (g.canCall(a.bug)) st.canCallTurns++;
			if (a.bug == g.encounter().bugCount) st.bonusDays++;
			if (g.encounter().project != lastProject) {
				if (lastProject >= 0) {
					st.encounters++;
					st.distinctToolSum += __builtin_popcount(toolsUsedHere);
				}
				lastProject = g.encounter().project;
				toolsUsedHere = 0;
				lastTool = lastBug = -1;
			}
			toolsUsedHere |= (1u << a.tool);
			if (a.tool == lastTool) st.consecutive++;
			if (a.tool == lastTool && a.bug == lastBug) st.repeatTurns++;
			lastTool = a.tool;
			lastBug  = a.bug;
		}
		if (a.kind == ACT_EVALUATE && g.encounter().bonusOpen && g.projectsRemaining().size() > 1) {
			st.bonusOffered++;
			if (g.bonusDone()) st.bonusTaken++;
		}
		if (!g.apply(a)) {
			// Illegal choice (out of days): fall back to whatever is legal.
			std::vector<Action> legal = g.legalActions();
			if (legal.empty()) break;
			if (!g.apply(s == S_LAYHONEST ? pass() : legal[0])) break;
		}
		if (g.phase() == PHASE_MILESTONE_START) g.beginMilestone();
	}

	if (lastProject >= 0) {
		st.encounters++;
		st.distinctToolSum += __builtin_popcount(toolsUsedHere);
	}
	if (upgradeCount == 2) {
		st.upgradeRuns++;
		if (upgradePicks[0] == upgradePicks[1]) st.upgradeStacked++;
	}
	st.hacks += g.record().hacks;
	st.hacksCaught += g.record().hacksCaught;
	st.runs++;
	st.epSum += g.record().epEarned;
	st.calls += g.record().calls;
	st.callsRight += g.record().callsRight;
	if (cfg.newCombat && g.redeals() == g.dealTries()) st.undealt++;
	st.perfectSum += g.perfectDays();
	if (g.record().cheatSeen) st.cheats++;
	for (int i = 0; i < g.record().projectsDone; ++i) {
		if (g.record().gradePerProject[i] >= cfg.gradeFullClear) st.grade125++;
		else st.gradePass++;
	}
	if (g.record().cleared) {
		st.wins++;
		st.totalDays += g.record().days;
		st.overPerfect += (g.record().days - g.perfectDays());
		st.dayHist[g.record().days]++;
		st.floorDays = std::min(st.floorDays, g.record().days);
		st.ceilDays  = std::max(st.ceilDays,  g.record().days);
	} else {
		st.blackholes++;
	}
}

// ---------------------------------------------------------------------------
//  Parallel runs.  The work is cut into fixed-size chunks that are merged in
//  chunk order, so the result (floating point included) does not depend on how
//  many threads did it: --jobs N prints exactly what --jobs 1 prints.
// ---------------------------------------------------------------------------

static const int kChunk = 250;

static void merge(Stats &a, const Stats &b) {
	a.runs += b.runs; a.wins += b.wins; a.blackholes += b.blackholes; a.cheats += b.cheats;
	a.totalDays += b.totalDays;
	a.hacks += b.hacks; a.hacksCaught += b.hacksCaught;
	a.floorDays = std::min(a.floorDays, b.floorDays);
	a.ceilDays  = std::max(a.ceilDays, b.ceilDays);
	for (std::map<int, int>::const_iterator it = b.dayHist.begin(); it != b.dayHist.end(); ++it)
		a.dayHist[it->first] += it->second;
	for (int t = 0; t < TOOL_COUNT; ++t) a.toolUse[t] += b.toolUse[t];
	a.turns += b.turns; a.obvious += b.obvious; a.tie += b.tie; a.close += b.close;
	a.undealt += b.undealt;
	a.closeCommand += b.closeCommand;
	a.marginSum += b.marginSum;
	a.repeatTurns += b.repeatTurns; a.consecutive += b.consecutive;
	a.encounters += b.encounters; a.distinctToolSum += b.distinctToolSum;
	a.grade125 += b.grade125; a.gradePass += b.gradePass;
	a.bonusOffered += b.bonusOffered; a.bonusTaken += b.bonusTaken; a.bonusDays += b.bonusDays;
	a.perfectSum += b.perfectSum; a.overPerfect += b.overPerfect;
	for (int k = 0; k < 3; ++k) { a.turnsByEsc[k] += b.turnsByEsc[k]; a.tieByEsc[k] += b.tieByEsc[k]; }
	a.tieAllRevealed += b.tieAllRevealed; a.tieSomeUncertain += b.tieSomeUncertain;
	for (int k = 0; k < 2; ++k) {
		a.turnsEsc2ByRate[k] += b.turnsEsc2ByRate[k];
		a.tieEsc2ByRate[k]   += b.tieEsc2ByRate[k];
	}
	a.epSum += b.epSum;
	a.calls += b.calls; a.callsRight += b.callsRight; a.canCallTurns += b.canCallTurns;
	a.upgradeRuns += b.upgradeRuns; a.upgradeStacked += b.upgradeStacked;
}

static uint64_t seedFor(uint64_t offset, int i) {
	return offset + static_cast<uint64_t>(i) * 7919ull + 11;
}

static Stats runMany(StratId s, const Config &cfg, int n, uint64_t offset, int jobs,
                     bool measureTurns, const Loadout &gear = Loadout()) {
	const int chunks = (n + kChunk - 1) / kChunk;
	std::vector<Stats> part(static_cast<size_t>(chunks > 0 ? chunks : 0));
	std::atomic<int> next(0);
	auto work = [&]() {
		for (int c = next++; c < chunks; c = next++)
			for (int i = c * kChunk; i < std::min(n, (c + 1) * kChunk); ++i)
				runOne(s, seedFor(offset, i), cfg, gear, part[static_cast<size_t>(c)], measureTurns);
	};
	std::vector<std::thread> pool;
	for (int j = 1; j < jobs; ++j) pool.emplace_back(work);
	work();
	for (size_t j = 0; j < pool.size(); ++j) pool[j].join();
	Stats total;
	for (int c = 0; c < chunks; ++c) merge(total, part[static_cast<size_t>(c)]);
	return total;
}

// ---------------------------------------------------------------------------
//  --gate: the balance row of the M1 gate, and nothing else.
// ---------------------------------------------------------------------------

static bool runGate(const Config &cfg, int n, uint64_t offset, int jobs) {
	struct Band { StratId s; double lo, hi; bool tools; };
	static const Band kShipped[] = {
		{S_LAYEXPERT,  60.0,  75.0, true},
		{S_CODEEXPERT, 90.0,  97.0, true},
		{S_STUBBORN,    0.0,   1.0, false},
		{S_ONENOTE,     0.0,   1.0, false},
		{S_PERFECT,   100.0, 100.0, false},
	};
	// The new combat has the bands its plan asked for (TUNING.md, iteration 18).
	static const Band kCombat[] = {
		{S_LAYEXPERT,  55.0, 100.0, true},
		{S_CODEEXPERT, 75.0,  92.0, true},
		{S_STUBBORN,    0.0,   5.0, false},
		{S_ONENOTE,     0.0,   5.0, false},
		{S_PERFECT,   100.0, 100.0, false},
	};
	// The daily rules are held to today's bands, and to a run nobody is dealt in vain.
	const Band *const kBands = cfg.newCombat ? kCombat : kShipped;
	size_t bands = cfg.newCombat ? sizeof(kCombat) / sizeof(kCombat[0]) : sizeof(kShipped) / sizeof(kShipped[0]);
	const bool daily = cfg.dailyBoost && cfg.callIt;
	if (!daily && !cfg.newCombat) --bands; // the fairness proof has every setup of these
	bool ok = true;
	std::printf("gate n=%d seed-offset=%llu\n", n, static_cast<unsigned long long>(offset));
	for (size_t k = 0; k < bands; ++k) {
		const Band &b = kBands[k];
		const bool weigh = (cfg.newCombat || daily) && b.s == S_LAYEXPERT; // and how real its choices are
		const Stats st = runMany(b.s, cfg, n, offset, jobs, weigh);
		const double win = st.runs ? 100.0 * st.wins / st.runs : 0.0;
		bool good = st.runs > 0 && win >= b.lo && win <= b.hi;
		std::printf("  %-12s win %6.2f%% (band %g-%g)", kStratName[b.s], win, b.lo, b.hi);
		if (b.tools) {
			const long long tot = st.toolUse[0] + st.toolUse[1] + st.toolUse[2];
			for (int t = 0; t < TOOL_COUNT; ++t) {
				const double pc = tot ? 100.0 * st.toolUse[t] / tot : 0.0;
				std::printf("  %s %.1f%%", toolCommand(t), pc);
				if (pc < 20.0) good = false;
			}
		}
		std::printf("  %s\n", good ? "ok" : "OUT OF BAND");
		ok = ok && good;
		if (weigh) {
			const double d = st.turns ? 100.0 * st.close / st.turns : 0.0;
			const bool real = d > 20.0 && !st.undealt;
			if (daily) std::printf("  DECISION %.2f%% (over 20)  ties %.1f%%  %s\n", d,
			                       st.turns ? 100.0 * st.tie / st.turns : 0.0, real ? "ok" : "OUT OF BAND");
			else std::printf("  DECISION %.2f%% (over 20; %.2f%% by the length of one command)  ties %.1f%%  runs without attacks %lld  %s\n",
			            d, st.turns ? 100.0 * st.closeCommand / st.turns : 0.0,
			            st.turns ? 100.0 * st.tie / st.turns : 0.0, st.undealt, real ? "ok" : "OUT OF BAND");
			ok = ok && real;
		}
	}
	// So does calling a type.
	if (daily) {
		double win[3];
		const StratId who[3] = {S_LAYEXPERT, S_LAYSHY, S_LAYSURE};
		for (int k = 0; k < 3; ++k) {
			const Stats st = runMany(who[k], cfg, n, offset, jobs, false);
			win[k] = st.runs ? 100.0 * st.wins / st.runs : 0.0;
		}
		const bool good = win[0] > win[1] && win[0] > win[2];
		std::printf("  calls: weighed %.2f%%  never %.2f%%  always %.2f%%  %s\n",
		            win[0], win[1], win[2], good ? "ok" : "NOT A CHOICE");
		ok = ok && good;
	}
	// The hack has to be a choice: hacking everything must lose to weighing it,
	// and so must never hacking.
	if (cfg.hacks) {
		double win[3];
		const StratId who[3] = {S_LAYEXPERT, S_LAYHONEST, S_LAYHACKER};
		for (int k = 0; k < 3; ++k) {
			const Stats st = runMany(who[k], cfg, n, offset, jobs, false);
			win[k] = st.runs ? 100.0 * st.wins / st.runs : 0.0;
		}
		const bool good = win[0] > win[1] && win[0] > win[2];
		std::printf("  hacks: weighed %.2f%%  never %.2f%%  always %.2f%%  %s\n",
		            win[0], win[1], win[2], good ? "ok" : "NOT A CHOICE");
		ok = ok && good;
	}
	return ok;
}

// ---------------------------------------------------------------------------
//  --gear-curve: what each piece adds, bought in order of price.  Nothing may
//  make anybody win less, and with all of it everybody who tries wins.
// ---------------------------------------------------------------------------

static bool runGearCurve(const Config &cfg, int n, uint64_t offset, int jobs) {
	static const StratId kWho[] = {S_LAY, S_LAYEXPERT, S_CODER, S_CODEEXPERT};
	bool ok = true;
	double was[4] = {0, 0, 0, 0};
	std::printf("gear curve n=%d\n", n);
	for (int k = 0; k <= EQ_COUNT; ++k) {
		const Loadout gear((1u << k) - 1);
		std::printf("  0x%02x %-15s", gear.mask, k ? equipmentDef(k - 1).shortName : "no gear");
		double ep = 0;
		for (int w = 0; w < 4; ++w) {
			const Stats st = runMany(kWho[w], cfg, n, offset, jobs, false, gear);
			const double win = 100.0 * st.wins / st.runs;
			if (kWho[w] == S_LAYEXPERT) ep = static_cast<double>(st.epSum) / st.runs;
			ok = ok && win >= was[w] && (k < EQ_COUNT || win >= 99.5);
			was[w] = win;
			std::printf("  %s %6.2f%%", kStratName[kWho[w]], win);
		}
		std::printf("  ep %.1f\n", ep);
	}
	std::printf("  %s\n", ok ? "ok" : "NOT A CURVE");
	return ok;
}

// --gear-career: a new login plays run after run and buys the cheapest piece it
// does not have yet as soon as it can.  How many runs until each is owned?
static void reportCareers(const Config &cfg, int n, uint64_t offset, int jobs) {
	static const StratId kWho[] = {S_LAY, S_LAYEXPERT, S_CODER, S_CODEEXPERT};
	std::printf("runs played before each piece is owned, average of %d careers\n", n);
	for (StratId who : kWho) {
		std::vector<std::array<int, EQ_COUNT> > at(static_cast<size_t>(n));
		std::atomic<int> next(0);
		auto work = [&]() {
			for (int i = next++; i < n; i = next++) {
				SaveRecord rec;
				for (int run = 1, have = 0; have < EQ_COUNT; ++run) {
					Stats st;
					runOne(who, seedFor(offset, i * 1000 + run), cfg, loadoutOf(rec), st, false);
					rec.evalPoints += static_cast<int>(st.epSum);
					while (have < EQ_COUNT && buyEquipment(rec, have)) at[static_cast<size_t>(i)][static_cast<size_t>(have++)] = run;
				}
			}
		};
		std::vector<std::thread> pool;
		for (int j = 1; j < jobs; ++j) pool.emplace_back(work);
		work();
		for (size_t j = 0; j < pool.size(); ++j) pool[j].join();
		std::printf("  %-12s", kStratName[who]);
		for (size_t k = 0; k < EQ_COUNT; ++k) {
			long long sum = 0;
			for (const auto &a : at) sum += a[k];
			std::printf("  %s %.1f", equipmentDef(static_cast<int>(k)).shortName, static_cast<double>(sum) / n);
		}
		std::printf("\n");
	}
}

static void report(const char *name, const Stats &s, const Config &cfg) {
	const double winRate = s.runs ? 100.0 * s.wins / s.runs : 0.0;
	std::printf("  %-11s win %5.1f%%   ", name, winRate);
	if (s.wins) {
		std::printf("days avg %4.2f  floor %d  ceil %d  +perfect %4.2f",
		            static_cast<double>(s.totalDays) / s.wins,
		            s.floorDays, s.ceilDays,
		            static_cast<double>(s.overPerfect) / s.wins);
	} else {
		std::printf("days --");
	}
	std::printf("\n");

	if (s.wins) {
		std::printf("               spread ");
		for (std::map<int, int>::const_iterator it = s.dayHist.begin();
		     it != s.dayHist.end(); ++it) {
			std::printf("d%d:%4.1f%%  ", it->first, 100.0 * it->second / s.wins);
		}
		std::printf("\n");
	}

	if (s.epSum) std::printf("               ep avg %.1f a run\n", static_cast<double>(s.epSum) / s.runs);

	if (s.calls) std::printf("               called %.1f%% of the commands that could be, %.1f%% of those right\n",
	                         100.0 * s.calls / s.canCallTurns, 100.0 * s.callsRight / s.calls);

	long long tot = s.toolUse[0] + s.toolUse[1] + s.toolUse[2];
	if (tot) {
		std::printf("               tools  ");
		for (int t = 0; t < TOOL_COUNT; ++t)
			std::printf("%-9s %4.1f%%  ", toolCommand(t), 100.0 * s.toolUse[t] / tot);
		std::printf("\n");
	}
	long long gr = s.grade125 + s.gradePass;
	if (gr)
		std::printf("               grades 125/125 on %4.1f%% of passed projects\n",
		            100.0 * s.grade125 / gr);
	if (s.hacks)
		std::printf("               hacks %.2f a run, %.0f%% of them caught\n",
		            static_cast<double>(s.hacks) / s.runs, 100.0 * s.hacksCaught / s.hacks);
	if (s.bonusOffered)
		std::printf("               bonus part done on %.1f%% of projects with more to come, %.2f days a run\n",
		            100.0 * s.bonusTaken / s.bonusOffered, static_cast<double>(s.bonusDays) / s.runs);
	long long cmds = s.toolUse[0] + s.toolUse[1] + s.toolUse[2];
	if (cmds && s.encounters)
		std::printf("               repeat same button back-to-back %4.1f%%   "
		            "distinct tools per encounter %4.2f\n",
		            100.0 * s.repeatTurns / cmds,
		            static_cast<double>(s.distinctToolSum) / s.encounters);
	if (s.turns)
		std::printf("               turns  obvious %4.1f%%  tie %4.1f%%  DECISION %4.1f%%"
		            "   mean margin %4.2fd\n",
		            100.0 * s.obvious / s.turns,
		            100.0 * s.tie / s.turns,
		            100.0 * s.close / s.turns,
		            s.marginSum / s.turns);
	if (s.turns && cfg.newCombat)
		std::printf("               runs with no attacks because no deal could be won: %4.1f%%\n"
		            "               DECISION by the length of one command: %4.1f%%\n",
		            100.0 * s.undealt / s.runs, 100.0 * s.closeCommand / s.turns);
	if (s.turns) {
		std::printf("               tie rate by unfixed-escalating-bugs-on-board:");
		for (int k = 0; k < 3; ++k) {
			if (s.turnsByEsc[k] == 0) continue;
			std::printf("  %d-escalating %4.1f%% (n=%lld)", k,
			            100.0 * s.tieByEsc[k] / s.turnsByEsc[k], s.turnsByEsc[k]);
		}
		std::printf("\n");
		const long long tieTotal = s.tieAllRevealed + s.tieSomeUncertain;
		if (tieTotal)
			std::printf("               of tied turns: %4.1f%% pure sequencing "
			            "(all bugs already known)   %4.1f%% a genuine symmetric guess\n",
			            100.0 * s.tieAllRevealed / tieTotal,
			            100.0 * s.tieSomeUncertain / tieTotal);
		if (s.turnsEsc2ByRate[0] || s.turnsEsc2ByRate[1]) {
			std::printf("               2-escalating tie rate:");
			if (s.turnsEsc2ByRate[0])
				std::printf("  same rate %4.1f%% (n=%lld)",
				            100.0 * s.tieEsc2ByRate[0] / s.turnsEsc2ByRate[0], s.turnsEsc2ByRate[0]);
			if (s.turnsEsc2ByRate[1])
				std::printf("  different rate %4.1f%% (n=%lld)",
				            100.0 * s.tieEsc2ByRate[1] / s.turnsEsc2ByRate[1], s.turnsEsc2ByRate[1]);
			std::printf("\n");
		}
	}
	if (s.upgradeRuns)
		std::printf("               upgrades: stacked one skill to Lv3 in %4.1f%% of runs   "
		            "spread across two skills in %4.1f%%\n",
		            100.0 * s.upgradeStacked / s.upgradeRuns,
		            100.0 * (s.upgradeRuns - s.upgradeStacked) / s.upgradeRuns);
	(void)cfg;
}

// ---------------------------------------------------------------------------
//  Do the choices the game offers actually change anything?
// ---------------------------------------------------------------------------

static void reportDecisionWeight(const Config &cfg, const Loadout &gear, int n, uint64_t offset) {
	int orderMatters = 0, upgradeMatters = 0, both = 0;
	int perfectHist[32] = {0};
	for (int i = 0; i < n; ++i) {
		Game g;
		g.startRun("jdoe", seedFor(offset, i), cfg, gear);
		unsigned full = 0;
		for (int p = 0; p < milestone1ProjectCount(); ++p) full |= (1u << p);

		int best = 1 << 20, worst = 0;
		for (int p = 0; p < milestone1ProjectCount(); ++p) {
			unsigned rest = full & ~(1u << p);
			int d = g.idealDaysFor(p, g.stats()) + g.bestLine(g.stats(), rest, cfg.upgradesOffered);
			best = std::min(best, d); worst = std::max(worst, d);
		}
		bool om = (worst - best) >= 1;

		// Same question for the first upgrade, holding the best first project.
		int ubest = 1 << 20, uworst = 0;
		for (int p = 0; p < milestone1ProjectCount(); ++p) {
			unsigned rest = full & ~(1u << p);
			int d0 = g.idealDaysFor(p, g.stats());
			for (int s2 = 0; s2 < CAT_COUNT; ++s2) {
				if (g.stats().level[s2] >= cfg.maxLevel) continue;
				PlayerStats st = g.stats(); st.level[s2]++;
				int d = d0 + g.bestLine(st, rest, cfg.upgradesOffered - 1);
				ubest = std::min(ubest, d); uworst = std::max(uworst, d);
			}
		}
		bool um = (uworst - ubest) >= 1;

		if (om) orderMatters++;
		if (um) upgradeMatters++;
		if (om && um) both++;
		if (g.perfectDays() < 32) perfectHist[g.perfectDays()]++;
	}
	std::printf("\n  decision weight over %d runs\n", n);
	std::printf("    project order changes the perfect line : %5.1f%%\n", 100.0 * orderMatters / n);
	std::printf("    upgrade choice changes the perfect line: %5.1f%%\n", 100.0 * upgradeMatters / n);
	std::printf("    both matter                            : %5.1f%%\n", 100.0 * both / n);
	std::printf("    perfect-line spread: ");
	for (int d = 0; d < 32; ++d)
		if (perfectHist[d]) std::printf("d%d:%4.1f%%  ", d, 100.0 * perfectHist[d] / n);
	std::printf("\n");
}

// ---------------------------------------------------------------------------

int main(int argc, char **argv) {
	Config cfg;
	int n = 20000;
	bool quiet = false;
	std::string only; // strategies to run, comma separated; empty for all
	long long dumpSeed = -1;
	bool gate = false;
	int jobs = 1;
	uint64_t offset = 0;
	Loadout gear;
	bool curve = false, career = false;

	for (int i = 1; i < argc; ++i) {
		std::string a = argv[i];
		if (a == "-n" && i + 1 < argc)              n = std::atoi(argv[++i]);
		else if (a == "--deadline" && i + 1 < argc) cfg.milestoneDeadline = std::atoi(argv[++i]);
		else if (a == "--bugs" && i + 1 < argc)     cfg.bugsPerBoard = std::atoi(argv[++i]);
		else if (a == "--eval-pass" && i + 1 < argc) cfg.evalCostOnPass = std::atoi(argv[++i]);
		else if (a == "--eval-fail" && i + 1 < argc) cfg.evalCostOnFail = std::atoi(argv[++i]);
		else if (a == "--links" && i + 1 < argc)    cfg.linkPercent = std::atoi(argv[++i]);
		else if (a == "--no-bonus")                 cfg.bonusPart = false;
		else if (a == "--new-combat")               cfg = newCombatConfig(); // give it first
		else if (a == "--daily")                    cfg = dailyConfig();     // the same
		else if (a == "--call-pay" && i + 1 < argc) cfg.callPay = std::atoi(argv[++i]);
		else if (a == "--call-cost" && i + 1 < argc) cfg.callCost = std::atoi(argv[++i]);
		else if (a == "--extra-health" && i + 1 < argc) cfg.extraHealth = std::atoi(argv[++i]);
		else if (a == "--no-calls")                 cfg.callIt = false;
		else if (a == "--no-boost")                 cfg.dailyBoost = false;
		else if (a == "--commands" && i + 1 < argc) cfg.milestoneDeadline = std::atoi(argv[++i]);
		else if (a == "--health" && i + 1 < argc)   cfg.bugHealth = std::atoi(argv[++i]);
		else if (a == "--hit" && i + 1 < argc)      cfg.hitRight = std::atoi(argv[++i]);
		else if (a == "--miss" && i + 1 < argc)     cfg.hitWrong = std::atoi(argv[++i]);
		else if (a == "--skill-hit" && i + 1 < argc) cfg.skillHit = std::atoi(argv[++i]);
		else if (a == "--bonus-free" && i + 1 < argc) cfg.bonusFreeCommands = std::atoi(argv[++i]);
		else if (a == "--no-hacks")                 cfg.hacks = false;
		else if (a == "--no-hints")                 cfg.valgrindHints = false;
		else if (a == "--no-lv3")                   cfg.lv3RevealsCategory = false;
		else if (a == "--telegraphs" && i + 1 < argc) cfg.telegraphs = std::atoi(argv[++i]) != 0;
		else if (a == "--cap" && i + 1 < argc)      cfg.escalationCap = std::atoi(argv[++i]);
		else if (a == "--only" && i + 1 < argc)     only = std::string(",") + argv[++i] + ",";
		else if (a == "--quiet")                    quiet = true;
		else if (a == "--dump" && i + 1 < argc)     dumpSeed = std::atoll(argv[++i]);
		else if (a == "--upgrades" && i + 1 < argc) cfg.upgradesOffered = std::atoi(argv[++i]);
		else if (a == "--gear" && i + 1 < argc)     gear = Loadout(static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 0)));
		else if (a == "--gear-curve")               curve = true;
		else if (a == "--gear-career")              career = true;
		else if (a == "--gate")                     gate = true;
		else if (a == "--jobs" && i + 1 < argc)     jobs = std::max(1, std::atoi(argv[++i]));
		else if (a == "--seed-offset" && i + 1 < argc)
			offset = std::strtoull(argv[++i], nullptr, 10);
		else {
			std::fprintf(stderr, "codam-sim: unknown or incomplete option '%s'\n", a.c_str());
			return 2;
		}
	}

	if (career) { reportCareers(cfg, n, offset, jobs); return 0; }
	if (curve) return runGearCurve(cfg, n, offset, jobs) ? 0 : 1;
	if (gate) return runGate(cfg, n, offset, jobs) ? 0 : 1;

	if (dumpSeed >= 0) {
		// What a given seed actually deals, for authoring and for scripting
		// the game under test.
		Game g;
		g.startRun("jdoe", static_cast<uint64_t>(dumpSeed), cfg, gear);
		static const char *kRead[] = {"plain", "technical", "AMBIGUOUS"};
		std::printf("seed %lld   start skill %s   perfect line %d days\n",
		            dumpSeed, categoryName(g.startingSkill()), g.perfectDays());
		for (int p = 0; p < milestone1ProjectCount(); ++p) {
			std::printf("  %-14s ideal %d\n", projectDef(p).name,
			            g.idealDaysFor(p, g.stats()));
			for (int b = 0; b < cfg.bugsPerBoard; ++b) {
				const BugDefinition &bd = bugDef(g.drawnBug(p, b));
				std::printf("     bug%d %s %-10s %-9s %s\n", b + 1,
				            categoryTag(bd.category), kRead[bd.readability],
				            g.drawnTraits(p, b).rate ? "SPREADS" : "-", bd.symptom);
			}
		}
		return 0;
	}

	if (quiet) {
		// One line per strategy, for sweeping.
		std::printf("deadline=%-3d telegraphs=%d cap=%d  ",
		            cfg.milestoneDeadline, cfg.telegraphs ? 1 : 0, cfg.escalationCap);
		for (int s = 0; s < S_COUNT; ++s) {
			if (!only.empty() && only.find(std::string(",") + kStratName[s] + ",") == std::string::npos) continue;
			const Stats st = runMany(static_cast<StratId>(s), cfg, n, offset, jobs, false, gear);
			std::printf("%s %5.1f%%  ", kStratName[s], 100.0 * st.wins / st.runs);
		}
		std::printf("\n");
		return 0;
	}

	std::printf("codam-sim  n=%d  deadline=%d  bugs/board=%d  eval(pass/fail)=%d/%d  "
	            "lv3=%s  upgrades=%d  telegraphs=%s cap=%d\n\n",
	            n, cfg.milestoneDeadline, cfg.bugsPerBoard,
	            cfg.evalCostOnPass, cfg.evalCostOnFail,
	            cfg.lv3RevealsCategory ? "on" : "off", cfg.upgradesOffered,
	            cfg.telegraphs ? "on" : "off", cfg.escalationCap);

	for (int s = 0; s < S_COUNT; ++s) {
		if ((s == S_LAYSHY || s == S_LAYSURE) && !cfg.callIt) continue;
		if (!only.empty() && only.find(std::string(",") + kStratName[s] + ",") == std::string::npos) continue;
		const Stats st = runMany(static_cast<StratId>(s), cfg, n, offset, jobs, true, gear);
		report(kStratName[s], st, cfg);
		std::printf("\n");
	}

	if (!cfg.newCombat && !cfg.dailyBoost && only.empty()) reportDecisionWeight(cfg, gear, std::min(n, 4000), offset);
	return 0;
}
