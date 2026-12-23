#pragma once

// ============================================================================
//  Exact encounter solver.
//
//  The first pass of the harness judged a turn by comparing the expected
//  progress of each button.  That is a one-ply greedy measure, and it declared
//  every turn "obvious" -- which told us more about the measure than about the
//  game.  This solves the encounter properly instead: expectiminimax over
//  belief states, giving the true expected days-to-clear for every button.
//
//  With that we can ask the only question that matters (spec 12 step 2):
//  by how many days does the best button beat the next one?  A big margin is
//  a quiz.  A zero margin is a coin flip.  A small margin is a decision.
//
//  Generalized over any number of simultaneous bugs (GAME_DESIGN_AUDIT.md,
//  "bugs per board").  A bug's category is drawn independently of the other
//  bugs' categories in this game's content model (each board is a handful of
//  bugs pulled from a pool, and every category is represented evenly in every
//  pool -- see content.cpp), so the belief state factors into one independent
//  distribution per bug instead of one joint table over all of them.  That is
//  not an approximation: for two bugs the old code built the full joint table
//  as q0[a]*q1[d] and never used anything the factored form couldn't produce,
//  so this reproduces its numbers exactly while scaling to any bug count
//  without an exponential-size table.
// ============================================================================

#include <algorithm>
#include <array>
#include <cstring>
#include <unordered_map>
#include <vector>

#include "../src/core/engine.h"

namespace codam {

struct SolverSetup {
	static const int kMaxBugs = 4;  // matches EncounterState::bugs[4]
	int    bugCount;
	double q[kMaxBugs][CAT_COUNT];  // P(bug b is category c), independent per bug
	int    gain[CAT_COUNT];         // progress a matching tool deals
	int    need[kMaxBugs];          // progress each bug still wants
	int    escalationRate[kMaxBugs]; // 0 = doesn't escalate, else units/turn
	int    escalated[kMaxBugs];
	int    cap;
	bool   telegraphs;
	bool   hints;                   // valgrind also tests the other bugs for Memory
};

using StateVec = std::array<int, SolverSetup::kMaxBugs>;

struct ActionValue { int bug; int tool; double days; };

class EncounterSolver {
public:
	explicit EncounterSolver(const SolverSetup &s) : s_(s) {}

	double value(const StateVec &r, const StateVec &e, const StateVec &m) {
		bool any = false;
		for (int i = 0; i < s_.bugCount; ++i) if (r[i] > 0) any = true;
		if (!any) return 0.0;
		const uint64_t key = packKey(r, e, m);
		auto it = memo_.find(key);
		if (it != memo_.end()) return it->second;
		// Testing a category already ruled out for a bug is a genuine
		// self-loop (the miss branch leaves the state unchanged): placeholder
		// first so that recursion into it during enumerate() below resolves
		// to "never do this" instead of recursing forever.
		memo_[key] = 1e9;
		std::vector<ActionValue> av;
		enumerate(r, e, m, av);
		double best = 1e9;
		for (size_t i = 0; i < av.size(); ++i) best = std::min(best, av[i].days);
		memo_[key] = best;
		return best;
	}

	void actions(const StateVec &r, const StateVec &e, const StateVec &m,
	             std::vector<ActionValue> &out) {
		enumerate(r, e, m, out);
	}

	// P(bug `b` is category `c`) given what has been ruled out so far.
	// Independent per bug, so only that bug's own candidate mask matters.
	double marginal(int b, int c, const StateVec &m) const {
		if (!((m[b] >> c) & 1)) return 0.0;
		double den = 0.0;
		for (int cc = 0; cc < CAT_COUNT; ++cc)
			if ((m[b] >> cc) & 1) den += s_.q[b][cc];
		return den > 0.0 ? s_.q[b][c] / den : 0.0;
	}

private:
	uint64_t packKey(const StateVec &r, const StateVec &e, const StateVec &m) const {
		uint64_t k = 0;
		for (int i = 0; i < s_.bugCount; ++i) k = k * 8 + static_cast<uint64_t>(std::min(r[i], 7));
		for (int i = 0; i < s_.bugCount; ++i) k = k * 4 + static_cast<uint64_t>(std::min(e[i], 3));
		for (int i = 0; i < s_.bugCount; ++i) k = k * 8 + static_cast<uint64_t>(m[i]);
		return k;
	}

	// End of turn: every other bug that escalates and is not yet clear gets
	// worse, if it is that kind. (matches Game::escalateOthers)
	void escalate(int spared, StateVec &r, StateVec &e) const {
		if (!s_.telegraphs) return;
		for (int j = 0; j < s_.bugCount; ++j) {
			if (j == spared) continue;
			if (r[j] > 0 && s_.escalationRate[j] > 0 && e[j] < s_.cap) {
				const int inc = std::min(s_.escalationRate[j], s_.cap - e[j]);
				r[j] += inc; e[j] += inc;
			}
		}
	}

	// What valgrind says about bugs j, j+1, ... other than its target.
	double hinted(const StateVec &r, const StateVec &e, const StateVec &m, int target, int j) {
		while (j < s_.bugCount && (j == target || r[j] <= 0)) ++j;
		if (j >= s_.bugCount) return value(r, e, m);
		const double p = marginal(j, CAT_MEM, m);
		double v = 0.0;
		if (p > 0.0) {
			StateVec nm = m;
			nm[j] = 1 << CAT_MEM;
			v += p * hinted(r, e, nm, target, j + 1);
		}
		if (p < 1.0) {
			StateVec nm = m;
			nm[j] = m[j] & ~(1 << CAT_MEM);
			v += (1.0 - p) * hinted(r, e, nm, target, j + 1);
		}
		return v;
	}

	double after(int tool, int target, const StateVec &r, const StateVec &e, const StateVec &m) {
		return s_.hints && tool == TOOL_VALGRIND ? hinted(r, e, m, target, 0) : value(r, e, m);
	}

	void enumerate(const StateVec &r, const StateVec &e, const StateVec &m,
	               std::vector<ActionValue> &out) {
		for (int b = 0; b < s_.bugCount; ++b) {
			if (r[b] <= 0) continue;
			for (int t = 0; t < CAT_COUNT; ++t) {
				const double ph = marginal(b, t, m);
				double v = 1.0;
				if (ph > 0.0) {
					StateVec nr = r, ne = e, nm = m;
					nr[b] = std::max(0, r[b] - s_.gain[t]);
					nm[b] = (1 << t);            // it matched: category known
					escalate(b, nr, ne);
					v += ph * after(t, b, nr, ne, nm);
				}
				if (ph < 1.0) {
					StateVec nr = r, ne = e, nm = m;
					nm[b] = m[b] & ~(1 << t);    // it did not: category ruled out
					if (nm[b] == 0) continue;    // unreachable, weight is zero
					escalate(b, nr, ne);
					v += (1.0 - ph) * after(t, b, nr, ne, nm);
				}
				ActionValue a; a.bug = b; a.tool = t; a.days = v;
				out.push_back(a);
			}
		}
	}

	SolverSetup s_;
	std::unordered_map<uint64_t, double> memo_;
};

// The distribution a player brings to a symptom before touching anything.
inline void symptomPrior(const BugDefinition &bd, bool readsSymptoms, double q[CAT_COUNT]) {
	for (int c = 0; c < CAT_COUNT; ++c) q[c] = 0.0;
	if (bd.readability == READ_PLAIN) {
		q[bd.category] = 1.0;
	} else if (bd.readability == READ_TECHNICAL) {
		if (readsSymptoms) q[bd.category] = 1.0;
		else for (int c = 0; c < CAT_COUNT; ++c) q[c] = 1.0 / CAT_COUNT;
	} else {
		if (readsSymptoms) { q[bd.category] = 0.5; q[bd.decoy] = 0.5; }
		else for (int c = 0; c < CAT_COUNT; ++c) q[c] = 1.0 / CAT_COUNT;
	}
}

inline SolverSetup setupFor(const Game &g, bool readsSymptoms) {
	SolverSetup s;
	const EncounterState &e = g.encounter();
	s.bugCount = e.bugCount;
	for (int b = 0; b < e.bugCount; ++b) {
		const BugDefinition &bd = bugDef(e.bugs[b].def);
		double q[CAT_COUNT];
		symptomPrior(bd, readsSymptoms, q);
		// Anything already revealed in play overrides the symptom.
		if (e.bugs[b].revealed) {
			for (int c = 0; c < CAT_COUNT; ++c) q[c] = 0.0;
			q[bd.category] = 1.0;
		}
		for (int c = 0; c < CAT_COUNT; ++c) s.q[b][c] = q[c];
		s.escalationRate[b] = e.bugs[b].traits.rate;
		s.escalated[b] = e.bugs[b].extra;
		s.need[b] = std::max(0, g.needFor(b) - e.bugs[b].progress);
	}
	for (int c = 0; c < CAT_COUNT; ++c) s.gain[c] = g.progressFor(c);
	s.cap        = g.config().escalationCap;
	s.telegraphs = g.config().telegraphs;
	s.hints      = g.config().valgrindHints;
	return s;
}

inline int maskOf(const BugState &b) {
	if (b.revealed) return 1 << bugDef(b.def).category;
	int m = 0;
	for (int c = 0; c < CAT_COUNT; ++c) if (!b.ruledOut[c]) m |= (1 << c);
	return m;
}

// The board's current state, in the shape the solver wants -- `s` must be
// the SolverSetup already built for `g` by setupFor().
inline void initialState(const Game &g, const SolverSetup &s, StateVec &r, StateVec &e, StateVec &m) {
	const EncounterState &enc = g.encounter();
	r.fill(0); e.fill(0); m.fill(0);
	for (int b = 0; b < enc.bugCount; ++b) {
		r[b] = s.need[b];
		e[b] = s.escalated[b];
		m[b] = maskOf(enc.bugs[b]);
	}
}

} // namespace codam
