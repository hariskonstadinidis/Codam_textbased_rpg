// The fairness proof: for EVERY board x starting-skill setup the content
// tables allow, perfect play clears the milestone -- demonstrated by actually
// playing that line through Game::apply under the real deadline.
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

static const long long kReplayAll    = 1000000; // replay every setup up to here
static const long long kEnumerateAll = 20000000;
static const long long kSample       = 200000;

static Config cfg;
static std::vector<std::vector<std::vector<int> > > boards; // [project][board] = bug ids
static Game blank;

static int levelIndex(const PlayerStats &s) {
	return (s.level[0] - 1) + cfg.maxLevel * ((s.level[1] - 1) + cfg.maxLevel * (s.level[2] - 1));
}

static void combos(const ProjectDefinition &pd, int from, std::vector<int> &cur,
                   std::vector<std::vector<int> > &out) {
	if (static_cast<int>(cur.size()) == cfg.bugsPerBoard) {
		out.push_back(cur);
		return;
	}
	for (int i = from; i < pd.bugPoolSize; ++i) {
		cur.push_back(pd.bugPool[i]);
		combos(pd, i + 1, cur, out);
		cur.pop_back();
	}
}

static std::string describe(const std::vector<int> &pick, int skill) {
	std::string s = std::string("start skill ") + categoryName(skill);
	for (size_t p = 0; p < pick.size(); ++p) {
		s += std::string("; ") + projectDef(static_cast<int>(p)).id + " [";
		for (size_t i = 0; i < boards[p][pick[p]].size(); ++i)
			s += std::string(i ? ", " : "") + bugDef(boards[p][pick[p]][i]).id;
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
	long long product = CAT_COUNT, boardStates = 0, unbeatable = 0, disagree = 0;
	for (int p = 0; p < projects; ++p) {
		std::vector<int> cur;
		combos(projectDef(p), 0, cur, boards[p]);
		product *= static_cast<long long>(boards[p].size());
		table[p].assign(boards[p].size(), std::vector<BoardPlan>(levelStates));
		for (size_t b = 0; b < boards[p].size(); ++b) {
			for (int l = 0; l < levelStates; ++l) {
				PlayerStats st;
				int x = l;
				for (int c = 0; c < CAT_COUNT; ++c) { st.level[c] = 1 + x % cfg.maxLevel; x /= cfg.maxLevel; }
				Game g = blank;
				g.cfg_.milestoneDeadline = 1000; // the board alone, not the run
				g.stats_ = st;
				for (int i = 0; i < cfg.bugsPerBoard; ++i) g.drawn_[p][i] = boards[p][b][i];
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
		std::printf("  %-14s %d boards x %d skill states\n", projectDef(p).id,
		            static_cast<int>(boards[p].size()), levelStates);
	}

	// Step 2: whole runs.
	const bool enumerate = product <= kEnumerateAll;
	const long long total = enumerate ? product : kSample;
	const long long replayStride = product <= kReplayAll ? 1 : std::max(1LL, total / kSample);

	std::atomic<long long> next(0), failures(0), replayed(0), cleared(0);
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
					pick[p] = static_cast<int>(x % static_cast<long long>(boards[p].size()));
					x /= static_cast<long long>(boards[p].size());
				}
				auto board = [&](int p, const PlayerStats &s) -> const BoardPlan & {
					return table[p][pick[p]][levelIndex(s)];
				};
				PlayerStats st;
				st.level[skill] = 2;
				const RunPlan plan = planRun(cfg, board, st, (1u << projects) - 1, cfg.upgradesOffered);
				mine[cfg.milestoneDeadline - plan.days]++;
				bool ok = plan.days <= cfg.milestoneDeadline;

				if (ok && n % replayStride == 0) {
					Game g = blank;
					g.clearLog();
					g.startingSkill_ = skill;
					g.stats_ = st;
					for (int p = 0; p < projects; ++p)
						for (int i = 0; i < cfg.bugsPerBoard; ++i) g.drawn_[p][i] = boards[p][pick[p]][i];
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
	long long dealt = 0, dealBad = 0;
	for (int i = 0; i < 3000; ++i) {
		Game g;
		g.startRun("proof", (1ull << 50) + static_cast<uint64_t>(i) * 104729ull, cfg);
		std::vector<int> pick(projects, -1);
		for (int p = 0; p < projects; ++p) {
			std::vector<int> d(g.drawn_[p], g.drawn_[p] + cfg.bugsPerBoard);
			for (size_t b = 0; b < boards[p].size(); ++b)
				if (std::is_permutation(d.begin(), d.end(), boards[p][b].begin())) pick[p] = static_cast<int>(b);
		}
		dealt++;
		if (std::count(pick.begin(), pick.end(), -1)) { dealBad++; continue; }
		auto board = [&](int p, const PlayerStats &s) -> const BoardPlan & {
			return table[p][pick[p]][levelIndex(s)];
		};
		const RunPlan plan = planRun(cfg, board, g.stats(), (1u << projects) - 1, cfg.upgradesOffered);
		if (plan.days != g.perfectDays()) dealBad++;
	}

	std::printf("  product %lld setups (boards x starting skill): %s, %lld replayed through "
	            "Game::apply, %lld cleared\n",
	            product, enumerate ? "ALL enumerated" : "SAMPLED (every board proven per skill state above)",
	            replayed.load(), cleared.load());
	std::printf("  days to spare under perfect play:");
	for (std::map<int, long long>::const_iterator it = slack.begin(); it != slack.end(); ++it)
		std::printf("  %d:%.2f%%", it->first, 100.0 * it->second / total);
	std::printf("\n  unbeatable board states %lld/%lld, perfect-line mismatches %lld, "
	            "dealt-run mismatches %lld/%lld, failing setups %lld\n",
	            unbeatable, boardStates, disagree, dealBad, dealt, failures.load());
	for (size_t i = 0; i < examples.size(); ++i) std::printf("  FAILS: %s\n", examples[i].c_str());

	const bool ok = !failures && !unbeatable && !disagree && !dealBad;
	std::printf("fairness %s deadline=%d\n", ok ? "ok" : "BROKEN", cfg.milestoneDeadline);
	return ok ? 0 : 1;
}
