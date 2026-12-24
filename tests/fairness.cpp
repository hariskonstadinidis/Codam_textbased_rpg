// The fairness proof.  A run is dealt three boards, a need, a spread and
// perhaps a link for every bug, and a starting skill; a deal that perfect play
// cannot finish in time, leaving every bonus part alone, is dealt again.  This shows, for EVERY setup the content tables allow:
//   1. what the engine calls the perfect line really is the best there is, and
//      where it fits the deadline, playing it through Game::apply clears;
//   2. the last-resort deal (nothing spreads) always fits, so dealing ends;
//   3. the runs the game really deals come from this space and all fit.
//
// Perfect play sees a bug only as its category, need, spread and link, so bugs
// that agree on all four are one kind.  Every different pair of kinds is played
// out at every skill state.  Boards that then take the same days at every skill
// state cannot be told apart by any run plan, so whole runs are enumerated over
// one board of each such class.
//
// Everything is derived from the content tables (project count, pool sizes,
// Config::bugsPerBoard), so it keeps working when the bug pool grows.

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

// Test-only access: the proof has to deal chosen boards, and no seed search
// could cover the whole product.  Layout is unchanged; no game code is edited.
#define private public
#include "../src/core/engine.h"
#undef private

#include "planner.h"

using namespace codam;

static const long long kReplayAll    = 3000000; // replay every setup up to here
static const long long kEnumerateAll = 20000000;
static const long long kSample       = 200000;

static Config cfg;
struct Slot {
	int def, need, rate;
	Link link;
	bool calm() const { return need == cfg.progressToFix && rate == 0 && link == LINK_NONE; }
	bool operator<(const Slot &o) const { return key() < o.key(); }
	bool operator==(const Slot &o) const { return key() == o.key(); }
	int key() const { return bugDef(def).category * 10000 + need * 100 + rate * 10 + link; }
};
typedef std::vector<Slot> Board;
static std::vector<std::vector<Board> > boards; // [project][board], one per pair of kinds
static Game blank;

static int levelIndex(const PlayerStats &s) {
	return (s.level[0] - 1) + cfg.maxLevel * ((s.level[1] - 1) + cfg.maxLevel * (s.level[2] - 1));
}

// Every choice of bugs with every way to deal them traits from the deck.
static void combos(const ProjectDefinition &pd, int from, unsigned dealt, Board &cur,
                   std::set<Board> &out) {
	if (static_cast<int>(cur.size()) == cfg.bugsPerBoard) {
		for (int l = 0; l < 1 + 2 * cfg.bugsPerBoard; ++l) { // at most one link
			if (l && cfg.bugsPerBoard < 2) break;
			Board b = cur;
			if (l) b[(l - 1) / 2].link = (l & 1) ? LINK_HIDES : LINK_HELPS;
			std::sort(b.begin(), b.end());
			out.insert(b);
		}
		return;
	}
	for (int i = from; i < pd.bugPoolSize; ++i)
		for (int k = 0; k < pd.bugPoolSize; ++k) {
			if (dealt & (1u << k)) continue;
			const BugTraits t = writtenTraits(cfg, bugDef(pd.bugPool[k]));
			cur.push_back(Slot{pd.bugPool[i], t.need, t.rate, LINK_NONE});
			combos(pd, i + 1, dealt | (1u << k), cur, out);
			cur.pop_back();
		}
}

static void deal(Game &g, int p, const Board &b) {
	for (size_t i = 0; i < b.size(); ++i) {
		g.drawn_[p][i]       = b[i].def;
		g.traits_[p][i].need = b[i].need;
		g.traits_[p][i].rate = b[i].rate;
		g.traits_[p][i].link = b[i].link;
	}
}

static Board dealtBoard(const Game &g, int p) {
	Board b;
	for (int i = 0; i < cfg.bugsPerBoard; ++i)
		b.push_back(Slot{g.drawn_[p][i], g.traits_[p][i].need, g.traits_[p][i].rate, g.traits_[p][i].link});
	std::sort(b.begin(), b.end());
	return b;
}

static std::string describe(const std::vector<int> &pick, int skill) {
	std::string s = std::string("start skill ") + categoryName(skill);
	for (size_t p = 0; p < pick.size(); ++p) {
		s += std::string("; ") + projectDef(static_cast<int>(p)).id + " [";
		for (size_t i = 0; i < boards[p][pick[p]].size(); ++i)
			s += std::string(i ? ", " : "") + bugDef(boards[p][pick[p]][i].def).id +
			     " need " + std::to_string(boards[p][pick[p]][i].need) +
			     " spread " + std::to_string(boards[p][pick[p]][i].rate) +
			     " link " + std::to_string(boards[p][pick[p]][i].link);
		s += "]";
	}
	return s;
}

int main(int argc, char **argv) {
	int jobs = 1;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if      (a == "--jobs" && i + 1 < argc)     jobs = std::max(1, std::atoi(argv[++i]));
		else if (a == "--deadline" && i + 1 < argc) cfg.milestoneDeadline = std::atoi(argv[++i]);
		else if (a == "--bugs" && i + 1 < argc)     cfg.bugsPerBoard = std::atoi(argv[++i]);
		else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
	}
	if (cfg.bugsPerBoard < 1 || cfg.bugsPerBoard > 4) { std::fprintf(stderr, "bad --bugs\n"); return 2; }

	const int projects = milestone1ProjectCount();
	blank.startRun("proof", 0, cfg);

	int levelStates = 1;
	for (int c = 0; c < CAT_COUNT; ++c) levelStates *= cfg.maxLevel;

	// Step 1: every board of every project at every skill state.
	std::vector<std::vector<std::vector<BoardPlan> > > table(projects);
	boards.resize(projects);
	std::vector<std::vector<int> > classes(projects);
	long long product = CAT_COUNT, boardStates = 0, unbeatable = 0, disagree = 0;
	for (int p = 0; p < projects; ++p) {
		std::set<Board> kinds;
		Board cur;
		combos(projectDef(p), 0, 0, cur, kinds);
		boards[p].assign(kinds.begin(), kinds.end());
		table[p].assign(boards[p].size(), std::vector<BoardPlan>(levelStates));
		for (size_t b = 0; b < boards[p].size(); ++b) {
			for (int l = 0; l < levelStates; ++l) {
				PlayerStats st;
				int x = l;
				for (int c = 0; c < CAT_COUNT; ++c) { st.level[c] = 1 + x % cfg.maxLevel; x /= cfg.maxLevel; }
				Game g = blank;
				g.cfg_.milestoneDeadline = 1000; // the board alone, not the run
				g.stats_ = st;
				deal(g, p, boards[p][b]);
				g.phase_ = PHASE_PROJECT_SELECT;
				g.clearLog();
				Action a; a.kind = ACT_SELECT_PROJECT; a.project = p;
				if (!g.apply(a)) { std::fprintf(stderr, "cannot open project\n"); return 1; }
				std::vector<int> path;
				BoardPlan &plan = table[p][b][l];
				searchBoard(g, path, plan);
				boardStates++;
				if (plan.days >= 1000) { unbeatable++; continue; }
				// The number the summary screen quotes must be the true one.
				const int quoted = g.idealDaysFor(p, st);
				if (quoted != plan.days + cfg.evalCostOnPass) {
					if (!disagree)
						std::printf("  engine idealDaysFor=%d, exhaustive search=%d: %s board %d levels %d%d%d\n",
						            quoted, plan.days, projectDef(p).id, static_cast<int>(b),
						            st.level[0], st.level[1], st.level[2]);
					disagree++;
				}
			}
		}
		// One board stands for all that take the same days at every skill state
		// (a calm one if there is any, so the last resort is checked as itself).
		std::map<std::vector<int>, int> cls;
		for (int pass = 0; pass < 2; ++pass)
			for (size_t b = 0; b < boards[p].size(); ++b) {
				bool calm = true;
				for (const Slot &x : boards[p][b]) calm = calm && x.calm();
				if (calm != (pass == 0)) continue;
				std::vector<int> days;
				for (int l = 0; l < levelStates; ++l) days.push_back(table[p][b][l].days);
				if (calm) days.push_back(-1);
				if (cls.insert(std::make_pair(days, static_cast<int>(b))).second)
					classes[p].push_back(static_cast<int>(b));
			}
		product *= static_cast<long long>(classes[p].size());
		std::printf("  %-14s %d kinds of board x %d skill states, %d classes\n", projectDef(p).id,
		            static_cast<int>(boards[p].size()), levelStates, static_cast<int>(classes[p].size()));
	}

	// Step 2: whole runs.
	const bool enumerate = product <= kEnumerateAll;
	const long long total = enumerate ? product : kSample;
	const long long replayStride = product <= kReplayAll ? 1 : std::max(1LL, total / kSample);

	std::atomic<long long> next(0), failures(0), replayed(0), cleared(0), redealt(0), calmSeen(0);
	std::mutex lock;
	std::map<int, long long> slack;
	std::vector<std::string> examples;

	auto work = [&]() {
		std::map<int, long long> mine;
		const long long block = 512;
		for (long long from = next.fetch_add(block); from < total; from = next.fetch_add(block)) {
			for (long long n = from; n < std::min(total, from + block); ++n) {
				long long id = n;
				if (!enumerate) id = static_cast<long long>(mixSeed(static_cast<uint64_t>(n), 0xFA1) %
				                                            static_cast<uint64_t>(product));
				const int skill = static_cast<int>(id % CAT_COUNT);
				long long x = id / CAT_COUNT;
				std::vector<int> pick(projects);
				for (int p = 0; p < projects; ++p) {
					pick[p] = classes[p][static_cast<size_t>(x % static_cast<long long>(classes[p].size()))];
					x /= static_cast<long long>(classes[p].size());
				}
				auto board = [&](int p, const PlayerStats &s) -> const BoardPlan & {
					return table[p][pick[p]][levelIndex(s)];
				};
				PlayerStats st;
				st.level[skill] = 2;
				const RunPlan plan = planRun(cfg, board, st, (1u << projects) - 1, cfg.upgradesOffered);
				mine[cfg.milestoneDeadline - plan.days]++;
				bool calm = true;
				for (int p = 0; p < projects; ++p)
					for (const Slot &s : boards[p][pick[p]]) calm = calm && s.calm();
				if (calm) calmSeen++;
				bool ok = plan.days <= cfg.milestoneDeadline;
				if (!ok && !calm) { redealt++; continue; } // the game deals this one again

				if (ok && n % replayStride == 0) {
					Game g = blank;
					g.clearLog();
					g.startingSkill_ = skill;
					g.stats_ = st;
					for (int p = 0; p < projects; ++p) deal(g, p, boards[p][pick[p]]);
					g.dismissBoot();
					g.beginMilestone();
					size_t up = 0;
					for (size_t k = 0; ok && k < plan.projects.size(); ++k) {
						const int p = plan.projects[k];
						const BoardPlan &bp = board(p, g.stats());
						Action a; a.kind = ACT_SELECT_PROJECT; a.project = p;
						ok = g.apply(a);
						for (size_t c = 0; ok && c < bp.order.size(); ++c) {
							a = Action(); a.kind = ACT_COMMAND; a.bug = bp.order[c];
							a.tool = bugDef(g.encounter().bugs[a.bug].def).category;
							ok = g.apply(a);
						}
						a = Action(); a.kind = ACT_EVALUATE;
						ok = ok && g.apply(a);
						if (ok && g.phase() == PHASE_UPGRADE) {
							a = Action(); a.kind = ACT_UPGRADE; a.skill = plan.skills[up++];
							ok = g.apply(a);
						}
					}
					ok = ok && g.phase() == PHASE_RUN_SUMMARY && g.record().cleared &&
					     g.record().days == plan.days;
					replayed++;
					if (ok) cleared++;
				}
				if (!ok) {
					failures++;
					std::lock_guard<std::mutex> hold(lock);
					if (examples.size() < 3)
						examples.push_back("needs " + std::to_string(plan.days) + " days: " +
						                   describe(pick, skill));
				}
			}
		}
		std::lock_guard<std::mutex> hold(lock);
		for (std::map<int, long long>::const_iterator it = mine.begin(); it != mine.end(); ++it)
			slack[it->first] += it->second;
	};
	std::vector<std::thread> pool;
	for (int j = 1; j < jobs; ++j) pool.emplace_back(work);
	work();
	for (size_t j = 0; j < pool.size(); ++j) pool[j].join();

	// Step 3: the game really deals from the space that was just proven.
	long long dealt = 0, dealBad = 0, again = 0;
	for (int i = 0; i < 30000; ++i) {
		Game g;
		g.startRun("proof", (1ull << 50) + static_cast<uint64_t>(i) * 104729ull, cfg);
		std::vector<int> pick(projects, -1);
		for (int p = 0; p < projects; ++p) {
			const Board d = dealtBoard(g, p);
			const std::vector<Board>::const_iterator at =
				std::lower_bound(boards[p].begin(), boards[p].end(), d);
			if (at != boards[p].end() && *at == d) pick[p] = static_cast<int>(at - boards[p].begin());
		}
		dealt++;
		if (g.redeals()) again++;
		if (std::count(pick.begin(), pick.end(), -1)) { dealBad++; continue; }
		auto board = [&](int p, const PlayerStats &s) -> const BoardPlan & {
			return table[p][pick[p]][levelIndex(s)];
		};
		const RunPlan plan = planRun(cfg, board, g.stats(), (1u << projects) - 1, cfg.upgradesOffered);
		if (plan.days > cfg.milestoneDeadline) dealBad++;
		// The perfect day the game quotes may also earn make -j on the way.
		auto bonus = [&](int p, const PlayerStats &s) {
			Game h = g;
			h.cfg_.milestoneDeadline = 1000;
			h.stats_ = s;
			deal(h, p, boards[p][pick[p]]); // in the order the plan was made for
			h.phase_ = PHASE_PROJECT_SELECT;
			Action a; a.kind = ACT_SELECT_PROJECT; a.project = p;
			h.apply(a);
			return bonusDaysByPlay(h, board(p, s));
		};
		const RunPlan best = planRun(cfg, board, g.stats(), (1u << projects) - 1, cfg.upgradesOffered, bonus);
		if (best.days != g.perfectDays()) dealBad++;
	}

	std::printf("  product %lld setups (classes of board x starting skill): %s, %lld fit %d days and "
	            "%lld of them cleared through Game::apply; %lld are dealt again\n",
	            product, enumerate ? "ALL enumerated" : "SAMPLED (every board proven per skill state above)",
	            replayed.load(), cfg.milestoneDeadline, cleared.load(), redealt.load());
	std::printf("  last-resort deals that fit: all %lld checked; real runs dealt again: %lld/%lld\n",
	            calmSeen.load(), again, dealt);
	std::printf("  days to spare under perfect play:");
	for (std::map<int, long long>::const_iterator it = slack.begin(); it != slack.end(); ++it)
		std::printf("  %d:%.2f%%", it->first, 100.0 * it->second / total);
	std::printf("\n  unbeatable board states %lld/%lld, perfect-line mismatches %lld, "
	            "dealt-run mismatches %lld/%lld, failing setups %lld\n",
	            unbeatable, boardStates, disagree, dealBad, dealt, failures.load());
	for (size_t i = 0; i < examples.size(); ++i) std::printf("  FAILS: %s\n", examples[i].c_str());

	const bool ok = !failures && calmSeen && !unbeatable && !disagree && !dealBad;
	std::printf("fairness %s deadline=%d\n", ok ? "ok" : "BROKEN", cfg.milestoneDeadline);
	return ok ? 0 : 1;
}
