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
//  State is (remaining1, remaining2, escalated1, escalated2, cands1, cands2).
//  Exact is cheaper than clever at this size.
// ============================================================================

#include <algorithm>
#include <cstring>
#include <vector>

#include "../src/core/engine.h"

namespace codam {

enum { SOLVER_MAXR = 6, SOLVER_MAXE = 4 };

struct SolverSetup {
	double jointPrior[CAT_COUNT][CAT_COUNT]; // P(bug1 = a, bug2 = b)
	int    gain[CAT_COUNT];                  // progress a matching tool deals
	int    need[2];                          // progress each bug still wants
	bool   escalates[2];
	int    escalated[2];
	int    cap;
	bool   telegraphs;
};

struct ActionValue { int bug; int tool; double days; };

class EncounterSolver {
public:
	explicit EncounterSolver(const SolverSetup &s) : s_(s) {
		memo_.assign(SOLVER_MAXR * SOLVER_MAXR * SOLVER_MAXE * SOLVER_MAXE * 8 * 8, -1.0);
	}

	double value(int r0, int r1, int e0, int e1, int m0, int m1) {
		if (r0 <= 0 && r1 <= 0) return 0.0;
		const int key = idx(r0, r1, e0, e1, m0, m1);
		if (memo_[key] >= 0.0) return memo_[key];
		memo_[key] = 1e9;
		std::vector<ActionValue> av;
		enumerate(r0, r1, e0, e1, m0, m1, av);
		double best = 1e9;
		for (size_t i = 0; i < av.size(); ++i) best = std::min(best, av[i].days);
		memo_[key] = best;
		return best;
	}

	void actions(int r0, int r1, int e0, int e1, int m0, int m1,
	             std::vector<ActionValue> &out) {
		enumerate(r0, r1, e0, e1, m0, m1, out);
	}

	// P(bug `b` is category `c`) given what has been ruled out so far.
	double marginal(int b, int c, int m0, int m1) const {
		double num = 0.0, den = 0.0;
		for (int a = 0; a < CAT_COUNT; ++a) {
			for (int d = 0; d < CAT_COUNT; ++d) {
				if (!((m0 >> a) & 1) || !((m1 >> d) & 1)) continue;
				const double p = s_.jointPrior[a][d];
				den += p;
				if ((b == 0 && a == c) || (b == 1 && d == c)) num += p;
			}
		}
		return den > 0.0 ? num / den : 0.0;
	}

private:
	static int idx(int r0, int r1, int e0, int e1, int m0, int m1) {
		r0 = std::max(0, std::min(r0, SOLVER_MAXR - 1));
		r1 = std::max(0, std::min(r1, SOLVER_MAXR - 1));
		return ((((r0 * SOLVER_MAXR + r1) * SOLVER_MAXE + e0) * SOLVER_MAXE + e1) * 8 + m0) * 8 + m1;
	}

	// End of turn: the bug you did not touch gets worse, if it is that kind.
	void escalate(int spared, int r[2], int e[2]) const {
		if (!s_.telegraphs) return;
		const int j = 1 - spared;
		if (r[j] > 0 && s_.escalates[j] && e[j] < s_.cap) { r[j]++; e[j]++; }
	}

	void enumerate(int r0, int r1, int e0, int e1, int m0, int m1,
	               std::vector<ActionValue> &out) {
		const int r[2] = {r0, r1};
		const int m[2] = {m0, m1};
		for (int b = 0; b < 2; ++b) {
			if (r[b] <= 0) continue;
			for (int t = 0; t < CAT_COUNT; ++t) {
				const double ph = marginal(b, t, m0, m1);
				double v = 1.0;
				if (ph > 0.0) {
					int nr[2] = {r0, r1}, ne[2] = {e0, e1}, nm[2] = {m0, m1};
					nr[b] -= s_.gain[t];
					nm[b] = (1 << t);            // it matched: category known
					escalate(b, nr, ne);
					v += ph * value(nr[0], nr[1], ne[0], ne[1], nm[0], nm[1]);
				}
				if (ph < 1.0) {
					int nr[2] = {r0, r1}, ne[2] = {e0, e1}, nm[2] = {m0, m1};
					nm[b] = m[b] & ~(1 << t);    // it did not: category ruled out
					if (nm[b] == 0) continue;    // unreachable, weight is zero
					escalate(b, nr, ne);
					v += (1.0 - ph) * value(nr[0], nr[1], ne[0], ne[1], nm[0], nm[1]);
				}
				ActionValue a; a.bug = b; a.tool = t; a.days = v;
				out.push_back(a);
			}
		}
	}

	SolverSetup s_;
	std::vector<double> memo_;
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
	double q[2][CAT_COUNT];
	for (int b = 0; b < 2; ++b) {
		const BugDefinition &bd = bugDef(e.bugs[b].def);
		symptomPrior(bd, readsSymptoms, q[b]);
		// Anything already revealed in play overrides the symptom.
		if (e.bugs[b].revealed) {
			for (int c = 0; c < CAT_COUNT; ++c) q[b][c] = 0.0;
			q[b][bd.category] = 1.0;
		}
		s.escalates[b] = bd.escalates;
		s.escalated[b] = e.bugs[b].extra;
		s.need[b] = std::max(0, bugBaseNeed(g.config(), bd) + e.bugs[b].extra
		                        - e.bugs[b].progress);
		if (e.bugs[b].fixed) s.need[b] = 0;
	}
	double sum = 0.0;
	for (int a = 0; a < CAT_COUNT; ++a)
		for (int d = 0; d < CAT_COUNT; ++d) {
			s.jointPrior[a][d] = q[0][a] * q[1][d];
			sum += s.jointPrior[a][d];
		}
	if (sum <= 0.0) {
		for (int a = 0; a < CAT_COUNT; ++a)
			for (int d = 0; d < CAT_COUNT; ++d) s.jointPrior[a][d] = 1.0 / 9.0;
	} else {
		for (int a = 0; a < CAT_COUNT; ++a)
			for (int d = 0; d < CAT_COUNT; ++d) s.jointPrior[a][d] /= sum;
	}
	for (int c = 0; c < CAT_COUNT; ++c) s.gain[c] = g.progressFor(c);
	s.cap        = std::min(g.config().escalationCap, SOLVER_MAXE - 1);
	s.telegraphs = g.config().telegraphs;
	return s;
}

inline int maskOf(const BugState &b) {
	if (b.revealed) return 1 << bugDef(b.def).category;
	int m = 0;
	for (int c = 0; c < CAT_COUNT; ++c) if (!b.ruledOut[c]) m |= (1 << c);
	return m;
}

} // namespace codam
