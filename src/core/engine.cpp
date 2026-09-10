#include "engine.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace codam {

static const int kBigNumber = 1000;

// ---------------------------------------------------------------------------
//  Output helpers
// ---------------------------------------------------------------------------

void Game::emit(const std::string &text, Style s) {
	LogLine l;
	l.text = text;
	l.style = s;
	log_.push_back(l);
}

void Game::emitBlock(const char *multiline, Style s) {
	std::string cur;
	for (const char *p = multiline; *p; ++p) {
		if (*p == '\n') { emit(cur, s); cur.clear(); }
		else            { cur.push_back(*p); }
	}
	if (!cur.empty()) emit(cur, s);
}

void Game::emitRule() { emit("", ST_DIM); }

std::string Game::named(const char *fmt) const {
	char buf[512];
	std::snprintf(buf, sizeof(buf), fmt, user_.c_str());
	return std::string(buf);
}

// ---------------------------------------------------------------------------
//  Run setup
// ---------------------------------------------------------------------------

void Game::startRun(const std::string &user, uint64_t seed, const Config &cfg) {
	cfg_    = cfg;
	seed_   = seed;
	rng_    = Rng(seed);
	user_   = user;
	day_    = 0;
	stats_  = PlayerStats();
	upgradesGiven_ = 0;
	enc_    = EncounterState();
	record_ = RunRecord();
	log_.clear();
	lastActionStart_ = 0;
	cheatShown_ = 0;
	missVariant_ = 0;

	// You already survived the Piscine.  One skill is sharp. (spec 5)
	startingSkill_ = Rng(mixSeed(seed, 0xB0D1)).roll(CAT_COUNT);
	stats_.level[startingSkill_] = 2;

	remaining_.clear();
	for (int p = 0; p < milestone1ProjectCount(); ++p) remaining_.push_back(p);

	// Each project's board is drawn from a seed of its own, so which project
	// you take first cannot change which bugs are in it.  That keeps the
	// "perfect line" a real number and keeps strategy comparison honest.
	for (int p = 0; p < milestone1ProjectCount(); ++p) {
		const ProjectDefinition &pd = projectDef(p);
		Rng r(mixSeed(seed, 0x1000 + static_cast<uint64_t>(p) * 0x9E37));
		std::vector<int> pool(pd.bugPool, pd.bugPool + pd.bugPoolSize);
		for (int i = 0; i < cfg_.bugsPerBoard && !pool.empty(); ++i) {
			int k = r.roll(static_cast<int>(pool.size()));
			drawn_[p][i] = pool[k];
			pool.erase(pool.begin() + k);
		}
	}

	computePerfectLine();
	phase_ = PHASE_BOOT;
}

void Game::dismissBoot()    { if (phase_ == PHASE_BOOT) phase_ = PHASE_MILESTONE_START; }
void Game::beginMilestone() { if (phase_ == PHASE_MILESTONE_START) phase_ = PHASE_PROJECT_SELECT; }

// ---------------------------------------------------------------------------
//  The arithmetic the player is allowed to do in their head. (spec 4)
// ---------------------------------------------------------------------------

int Game::progressFor(int category) const {
	return stats_.level[category] >= 2 ? cfg_.progressAtLv2 : cfg_.progressAtLv1;
}

// Fewest command-days to clear a board, knowing every category, playing the
// order optimally.  Escalation means this is a search rather than a sum.
int Game::searchIdeal(int n0, int n1, int e0, int e1, const int gain[2],
                      const bool esc[2], int *memo) const {
	if (n0 <= 0 && n1 <= 0) return 0;
	const int cap = cfg_.escalationCap;
	const int key = (((n0 + 1) * 8 + (n1 + 1)) * (cap + 1) + e0) * (cap + 1) + e1;
	if (memo[key] >= 0) return memo[key];
	memo[key] = kBigNumber;
	int best = kBigNumber;
	const int n[2] = {n0, n1};
	for (int i = 0; i < 2; ++i) {
		if (n[i] <= 0) continue;
		int nn[2] = {n0, n1};
		int ne[2] = {e0, e1};
		nn[i] -= gain[i];
		const int j = 1 - i;
		if (nn[j] > 0 && esc[j] && ne[j] < cap && cfg_.telegraphs) { nn[j]++; ne[j]++; }
		best = std::min(best, 1 + searchIdeal(nn[0], nn[1], ne[0], ne[1], gain, esc, memo));
	}
	memo[key] = best;
	return best;
}

int Game::idealDaysFor(int project, const PlayerStats &st) const {
	int gain[2] = {1, 1};
	bool esc[2] = {false, false};
	int need[2] = {cfg_.progressToFix, cfg_.progressToFix};
	for (int i = 0; i < 2 && i < cfg_.bugsPerBoard; ++i) {
		const BugDefinition &bd = bugDef(drawn_[project][i]);
		if (projectDef(project).toolDisabled[bd.category]) return kBigNumber;
		gain[i] = st.level[bd.category] >= 2 ? cfg_.progressAtLv2 : cfg_.progressAtLv1;
		esc[i]  = bd.escalates;
		need[i] = bugBaseNeed(cfg_, bd);
	}
	const int cap = cfg_.escalationCap;
	std::vector<int> memo(static_cast<size_t>(10 * 8 * (cap + 1) * (cap + 1)) + 16, -1);
	return searchIdeal(need[0], need[1], 0, 0,
	                   gain, esc, memo.data()) + cfg_.evalCostOnPass;
}

int Game::bestLine(PlayerStats st, unsigned mask, int upgradesLeft) const {
	if (mask == 0) return 0;
	int best = kBigNumber;
	for (int p = 0; p < milestone1ProjectCount(); ++p) {
		if (!(mask & (1u << p))) continue;
		int d = idealDaysFor(p, st);
		unsigned rest = mask & ~(1u << p);
		int cand = kBigNumber;
		if (rest == 0) {
			cand = d;
		} else if (upgradesLeft > 0) {
			bool any = false;
			for (int s = 0; s < CAT_COUNT; ++s) {
				if (st.level[s] >= cfg_.maxLevel) continue;
				any = true;
				PlayerStats st2 = st;
				st2.level[s]++;
				cand = std::min(cand, d + bestLine(st2, rest, upgradesLeft - 1));
			}
			if (!any) cand = d + bestLine(st, rest, upgradesLeft - 1);
		} else {
			cand = d + bestLine(st, rest, 0);
		}
		best = std::min(best, cand);
	}
	return best;
}

void Game::computePerfectLine() {
	unsigned mask = 0;
	for (int p = 0; p < milestone1ProjectCount(); ++p) mask |= (1u << p);
	record_.perfectDays = bestLine(stats_, mask, cfg_.upgradesOffered);
}

// ---------------------------------------------------------------------------
//  Encounter
// ---------------------------------------------------------------------------

void Game::openEncounter(int project) {
	enc_ = EncounterState();
	enc_.project  = project;
	enc_.bugCount = cfg_.bugsPerBoard;
	for (int i = 0; i < enc_.bugCount; ++i) enc_.bugs[i].def = drawn_[project][i];

	const ProjectDefinition &pd = projectDef(project);
	emitRule();
	emit(std::string("> cd ~/") + pd.id, ST_BRIGHT);
	emit(pd.tagline, ST_DIM);
	emit(std::string("Two problems in ") + pd.name + ". Neither one announces itself.", ST_NORMAL);
	applyLv3Passive();
	phase_ = PHASE_ENCOUNTER;
	lastActionStart_ = 0;
}

// Lv3: you no longer have to ask whether this project has a memory problem.
// That means a bug the passive does *not* flag is known not to be one, which
// is where most of the value is. (spec 5, and spec 14 q3)
void Game::applyLv3Passive() {
	if (!cfg_.lv3RevealsCategory) return;
	for (int c = 0; c < CAT_COUNT; ++c) {
		if (stats_.level[c] < 3) continue;
		bool flagged = false;
		for (int i = 0; i < enc_.bugCount; ++i) {
			BugState &b = enc_.bugs[i];
			if (bugDef(b.def).category == c) { b.revealed = true; flagged = true; }
			else                             { b.ruledOut[c] = true; deduceCategories(b); }
		}
		if (flagged)
			emit(std::string(categoryTag(c)) + " " + categoryGlyph(c) + " anomaly detected.",
			     ST_BRIGHT);
		else
			emit(std::string(categoryTag(c)) + " sweep clean -- nothing in this project.",
			     ST_DIM);
	}
}

void Game::deduceCategories(BugState &b) {
	if (b.revealed) return;
	int out = 0, last = -1;
	for (int c = 0; c < CAT_COUNT; ++c) {
		if (b.ruledOut[c]) out++;
		else last = c;
	}
	if (out == CAT_COUNT - 1 && last >= 0) b.revealed = true;
}

// How much progress this bug now demands.  Grows when it is left alone.
int Game::needOf(const BugState &b) const {
	return bugBaseNeed(cfg_, bugDef(b.def)) + b.extra;
}

int Game::needFor(int bugIndex) const { return needOf(enc_.bugs[bugIndex]); }

// End of turn: every escalating bug you did not touch gets worse.  This is
// what makes "which bug first" a question instead of a formality.
void Game::escalateOthers(int spared) {
	if (!cfg_.telegraphs) return;
	for (int i = 0; i < enc_.bugCount; ++i) {
		if (i == spared) continue;
		BugState &b = enc_.bugs[i];
		if (b.fixed) continue;
		if (!bugDef(b.def).escalates) continue;
		if (b.extra >= cfg_.escalationCap) continue;
		b.extra++;
		char line[192];
		std::snprintf(line, sizeof(line),
		              "!! bug %d spread while you were elsewhere. it needs %d now.",
		              i + 1, needOf(b));
		emit(line, ST_ACCENT);
	}
}

bool Game::boardClear() const {
	for (int i = 0; i < enc_.bugCount; ++i)
		if (!enc_.bugs[i].fixed) return false;
	return true;
}

// ---------------------------------------------------------------------------
//  Actions
// ---------------------------------------------------------------------------

std::vector<Action> Game::legalActions() const {
	std::vector<Action> out;
	if (phase_ == PHASE_PROJECT_SELECT) {
		for (size_t i = 0; i < remaining_.size(); ++i) {
			Action a; a.kind = ACT_SELECT_PROJECT; a.project = remaining_[i];
			out.push_back(a);
		}
	} else if (phase_ == PHASE_ENCOUNTER) {
		// Out of days: by construction the only reachable state here is a
		// cleared board on the last project, where passing is free.
		if (day_ < cfg_.milestoneDeadline) {
			const ProjectDefinition &pd = projectDef(enc_.project);
			for (int b = 0; b < enc_.bugCount; ++b) {
				if (enc_.bugs[b].fixed) continue;
				for (int t = 0; t < TOOL_COUNT; ++t) {
					if (pd.toolDisabled[t]) continue;
					Action a; a.kind = ACT_COMMAND; a.tool = t; a.bug = b;
					out.push_back(a);
				}
			}
		}
		Action e; e.kind = ACT_EVALUATE;
		out.push_back(e);
	} else if (phase_ == PHASE_UPGRADE) {
		for (int s = 0; s < CAT_COUNT; ++s) {
			if (stats_.level[s] >= cfg_.maxLevel) continue;
			Action a; a.kind = ACT_UPGRADE; a.skill = s;
			out.push_back(a);
		}
	}
	return out;
}

bool Game::apply(const Action &a) {
	lastActionStart_ = log_.size();
	switch (a.kind) {
		case ACT_SELECT_PROJECT:
			if (phase_ != PHASE_PROJECT_SELECT) return false;
			if (std::find(remaining_.begin(), remaining_.end(), a.project) == remaining_.end())
				return false;
			openEncounter(a.project);
			return true;

		case ACT_COMMAND:
			if (phase_ != PHASE_ENCOUNTER) return false;
			if (a.bug < 0 || a.bug >= enc_.bugCount || enc_.bugs[a.bug].fixed) return false;
			if (projectDef(enc_.project).toolDisabled[a.tool]) return false;
			if (day_ >= cfg_.milestoneDeadline) return false;
			doCommand(a.tool, a.bug);
			return true;

		case ACT_EVALUATE:
			if (phase_ != PHASE_ENCOUNTER) return false;
			doEvaluate();
			return true;

		case ACT_UPGRADE:
			if (phase_ != PHASE_UPGRADE) return false;
			if (stats_.level[a.skill] >= cfg_.maxLevel) return false;
			doUpgrade(a.skill);
			return true;
	}
	return false;
}

void Game::doCommand(int tool, int bugIndex) {
	BugState &b = enc_.bugs[bugIndex];
	const BugDefinition &bd = bugDef(b.def);
	const ProjectDefinition &pd = projectDef(enc_.project);
	const int cat = toolCategory(tool);

	day_ += cfg_.commandCost;
	enc_.daysSpent += cfg_.commandCost;
	enc_.commandsRun++;

	emitRule();
	char prompt[256];
	std::snprintf(prompt, sizeof(prompt), "%s@codam:~/%s$ %s ./%s_test  # bug %d",
	              user_.c_str(), pd.id, toolCommand(tool), pd.id, bugIndex + 1);
	emit(prompt, ST_BRIGHT);

	if (bd.category == cat) {
		b.revealed = true;
		emitBlock(bd.onHit, ST_NORMAL);
		emit(voiceOnHit(pd.voice), ST_DIM);

		const int gain = progressFor(cat);
		b.progress += gain;
		char line[192];
		std::snprintf(line, sizeof(line), "-> %s %s found it. bug %d: +%d progress (%d/%d)",
		              categoryTag(cat), categoryGlyph(cat), bugIndex + 1, gain,
		              std::min(b.progress, needOf(b)), needOf(b));
		emit(line, ST_BRIGHT);

		if (b.progress >= needOf(b)) {
			b.fixed = true;
			emit(std::string("   FIXED: ") + bd.onFix, ST_BRIGHT);
			emit(voiceOnFix(pd.voice), ST_DIM);
		}
	} else {
		enc_.wrongCommands++;
		b.ruledOut[cat] = true;
		emitBlock(toolCleanOutput(tool, missVariant_), ST_DIM);
		missVariant_++;
		// The elimination, said plainly.  This is the whole non-programmer
		// path: the block above is authentic, this line is the meaning.
		char line[192];
		std::snprintf(line, sizeof(line), "-> nothing wrong with %s here. bug %d is not %s.",
		              categoryName(cat), bugIndex + 1, categoryTag(cat));
		emit(line, ST_NORMAL);
		emit(voiceOnMiss(pd.voice, missVariant_), ST_DIM);

		bool wasRevealed = b.revealed;
		deduceCategories(b);
		if (b.revealed && !wasRevealed) {
			emit(std::string("-> that leaves one. bug ") + std::to_string(bugIndex + 1) +
			     " is " + categoryTag(bd.category) + " " + categoryGlyph(bd.category) + ".",
			     ST_BRIGHT);
		}
	}

	escalateOthers(bugIndex);

	if (boardClear())
		emit("Both problems are fixed. Book the evaluation.", ST_BRIGHT);

	checkDeadline();
}

void Game::doEvaluate() {
	const ProjectDefinition &pd = projectDef(enc_.project);
	emitRule();

	// The -42 gag.  Free, on purpose: punishing curiosity is bad design and
	// this is meant to be found. (spec 4)
	if (enc_.commandsRun == 0) {
		day_ += cfg_.cheatEvalCost;
		enc_.daysSpent += cfg_.cheatEvalCost;
		enc_.cheated = true;
		record_.cheatSeen = true;
		emit(std::string(user_) + "@codam:~$ book evaluation", ST_BRIGHT);
		if (cheatShown_ == 0) {
			emit("Evaluator: you have not run a single command.", ST_NORMAL);
			emit("Evaluator: I can see your shell history from here.", ST_NORMAL);
			emitRule();
			emit("SCORE: -42", ST_ACCENT);
			emit(user_ + ": CHEATING", ST_ACCENT);
			emitRule();
			emit("(the deadline did not move. that one was free.)", ST_DIM);
		} else {
			emit("Evaluator: still nothing. SCORE: -42.", ST_ACCENT);
		}
		cheatShown_++;
		return;
	}

	if (!boardClear()) {
		day_ += cfg_.evalCostOnFail;
		enc_.daysSpent += cfg_.evalCostOnFail;
		emit(std::string(user_) + "@codam:~$ book evaluation", ST_BRIGHT);
		emit(named(pd.evalFail), ST_ACCENT);
		emit("-> one day gone. the bugs are still there.", ST_NORMAL);
		checkDeadline();
		return;
	}

	day_ += cfg_.evalCostOnPass;
	enc_.daysSpent += cfg_.evalCostOnPass;
	passProject();
}

void Game::passProject() {
	const ProjectDefinition &pd = projectDef(enc_.project);
	// 125 is the full clear: you never ran a command that found nothing.
	const bool full = (enc_.wrongCommands == 0);
	enc_.grade  = full ? cfg_.gradeFullClear : cfg_.gradePass;
	enc_.passed = true;

	emit(std::string(user_) + "@codam:~$ book evaluation", ST_BRIGHT);
	emit(named(full ? pd.evalFullClear : pd.evalPass), ST_BRIGHT);
	if (full) emit("125/125 -- Outstanding project!", ST_BRIGHT);

	const int slot = record_.projectsDone;
	record_.daysPerProject[slot]    = enc_.daysSpent;
	record_.gradePerProject[slot]   = enc_.grade;
	record_.projectOrder[slot]      = enc_.project;
	record_.perfectPerProject[slot] = idealDaysFor(enc_.project, stats_);
	record_.projectsDone++;
	if (enc_.grade > record_.bestGrade) record_.bestGrade = enc_.grade;

	remaining_.erase(std::find(remaining_.begin(), remaining_.end(), enc_.project));

	if (remaining_.empty()) { finishRun(); return; }
	if (upgradesLeft() > 0) { phase_ = PHASE_UPGRADE; return; }
	phase_ = PHASE_PROJECT_SELECT;
}

void Game::doUpgrade(int skill) {
	stats_.level[skill]++;
	upgradesGiven_++;
	const int lv = stats_.level[skill];
	emitRule();
	emit(std::string(categoryTag(skill)) + " " + categoryGlyph(skill) + " " +
	     categoryName(skill) + " -> Lv" + std::to_string(lv), ST_BRIGHT);
	if (lv == 2)
		emit(std::string("   ") + toolCommand(skill) + " now finds the whole bug in one day.",
		     ST_NORMAL);
	else if (lv == 3)
		emit(std::string("   ") + toolCommand(skill) +
		     " now tells you which bugs are " + categoryTag(skill) + " before you start.",
		     ST_NORMAL);
	phase_ = remaining_.empty() ? PHASE_RUN_SUMMARY : PHASE_PROJECT_SELECT;
}

// ---------------------------------------------------------------------------
//  Ending
// ---------------------------------------------------------------------------

// You are only out of time if no sequence of remaining actions can finish the
// milestone.  A cleared board on the last project still passes for free.
bool Game::canStillFinish() const {
	if (remaining_.size() != 1) return false;
	if (phase_ != PHASE_ENCOUNTER) return false;
	if (remaining_[0] != enc_.project) return false;
	if (!boardClear()) return false;
	return cfg_.evalCostOnPass == 0;
}

void Game::checkDeadline() {
	if (record_.cleared || phase_ == PHASE_BLACKHOLE) return;
	if (remaining_.empty()) return;
	if (day_ < cfg_.milestoneDeadline) return;
	if (canStillFinish()) return;
	blackhole();
}

void Game::blackhole() {
	record_.blackholed = true;
	record_.days = day_;
	emitRule();
	emit("The deadline passed.", ST_ACCENT);
	emit(user_ + " has been absorbed by the Black Hole.", ST_ACCENT);
	phase_ = PHASE_BLACKHOLE;
}

void Game::finishRun() {
	record_.cleared = true;
	record_.days = day_;
	emitRule();
	emit("Milestone 1 cleared.", ST_BRIGHT);
	emit("You are still a student. " + std::to_string(cfg_.milestoneDeadline - day_) +
	     " day(s) to spare.", ST_NORMAL);
	phase_ = PHASE_RUN_SUMMARY;
}

} // namespace codam
