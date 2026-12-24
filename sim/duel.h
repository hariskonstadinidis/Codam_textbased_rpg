#pragma once

// The new combat, solved for a player who does not know the types: expected
// commands to clear a board, over strike() itself, so there is no second copy
// of the rules.  Value iteration, because undone work can bring a board back.

#include <algorithm>
#include <cmath>
#include <memory>
#include <unordered_map>
#include <vector>

#include "../src/core/combat.h"

namespace codam {

struct Belief { double q[2][CAT_COUNT]; }; // before anything was tried

class DuelSolver {
public:
	struct Move { int bug, tool; double value; };

	DuelSolver(const DuelBoard &start, const Belief &q, const int level[CAT_COUNT], const Config &cfg)
		: q_(q), cfg_(cfg) {
		for (int c = 0; c < CAT_COUNT; ++c) level_[c] = level[c];
		add(start);
		for (size_t i = 0; i < boards_.size(); ++i) expand(static_cast<int>(i));
		value_.assign(boards_.size(), 0.0);
		for (int sweep = 0; sweep < 500; ++sweep) {
			double moved = 0.0;
			for (size_t i = boards_.size(); i-- > 0;) {
				if (acts_[i].empty()) continue;
				double best = 1e9;
				for (const Act &a : acts_[i]) best = std::min(best, valueOf(a));
				moved = std::max(moved, std::fabs(best - value_[i]));
				value_[i] = best;
			}
			if (moved < 1e-9) break;
		}
		// Keep the answers, not the working: there are thousands of these.
		moves_.resize(boards_.size());
		for (size_t i = 0; i < boards_.size(); ++i)
			for (const Act &a : acts_[i]) moves_[i].push_back(Move{a.bug, a.tool, valueOf(a)});
		std::vector<std::vector<Act> >().swap(acts_);
		std::vector<DuelBoard>().swap(boards_);
	}

	// False if this board was never reached from the start.
	bool moves(const DuelBoard &b, std::vector<Move> &out) const {
		const auto at = id_.find(b.key());
		if (at == id_.end()) return false;
		out = moves_[at->second];
		return true;
	}
	double expected(const DuelBoard &b) const { return value_[id_.at(b.key())]; }

	double chance(int bug, int type, int mask) const {
		if (!(mask >> type & 1)) return 0.0;
		double all = 0.0;
		int n = 0;
		for (int c = 0; c < CAT_COUNT; ++c) if (mask >> c & 1) { all += q_.q[bug][c]; ++n; }
		return all > 0.0 ? q_.q[bug][type] / all : 1.0 / n; // the symptom misled: start afresh
	}

private:
	struct Out { int to; double p, cost; };
	struct Act { int bug, tool; std::vector<Out> outs; };

	double valueOf(const Act &a) const {
		double v = 0.0;
		for (const Out &o : a.outs) v += o.p * (o.cost + value_[o.to]);
		return v;
	}
	int add(const DuelBoard &b) {
		const auto at = id_.insert(std::make_pair(b.key(), static_cast<int>(boards_.size())));
		if (at.second) boards_.push_back(b);
		return at.first->second;
	}
	void expand(int i) {
		std::vector<Act> acts;
		const DuelBoard b = boards_[i];
		for (int bug = 0; bug < 2 && !b.done(); ++bug) {
			if (b.foe[bug].work <= 0) continue;
			for (int tool = 0; tool < TOOL_COUNT; ++tool) {
				Act a = {bug, tool, {}};
				for (int k = 0; k < CAT_COUNT * CAT_COUNT; ++k) { // everything they could be
					const int type[2] = {k % CAT_COUNT, k / CAT_COUNT};
					double p = 1.0;
					for (int j = 0; j < 2; ++j)
						p *= b.foe[j].work > 0 ? chance(j, type[j], b.foe[j].mask) : (type[j] == 0);
					if (p <= 1e-12) continue;
					DuelBoard n = b;
					const int cost = strike(n, bug, tool, type, level_, cfg_).spent;
					const int to = add(n);
					bool same = false;
					for (Out &o : a.outs) if (o.to == to && o.cost == cost) { o.p += p; same = true; break; }
					if (!same) a.outs.push_back(Out{to, p, static_cast<double>(cost)});
				}
				acts.push_back(a);
			}
		}
		acts_.push_back(acts);
	}

	Belief q_;
	Config cfg_;
	int level_[CAT_COUNT];
	std::vector<DuelBoard> boards_;
	std::unordered_map<uint64_t, int> id_;
	std::vector<std::vector<Act> > acts_;
	std::vector<std::vector<Move> > moves_;
	std::vector<double> value_;
};

} // namespace codam
