#include "engine.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace codam {

static const int kBigNumber = 1000;
static const int kDealTries = 8;
int Game::dealTries() const { return cfg_.newCombat ? 200 : kDealTries; }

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

void Game::startRun(const std::string &user, uint64_t seed, const Config &cfg,
                    const Loadout &loadout) {
	cfg_    = cfg;
	loadout_ = Loadout(); // put on once the run is dealt
	seed_   = seed;
	rng_    = Rng(seed);
	user_   = user;
	day_    = 0;
	overrun_ = false;
	stats_  = PlayerStats();
	upgradesGiven_ = 0;
	enc_    = EncounterState();
	record_ = RunRecord();
	log_.clear();
	lastEvaluation_.clear();
	lastActionStart_ = 0;
	cheatShown_ = 0;
	missVariant_ = 0;
	lostShown_ = false;
	firstFree_ = false;
	hackTold_ = false;

	// You already survived the Piscine.  One skill is sharp. (spec 5)
	startingSkill_ = Rng(mixSeed(seed, 0xB0D1)).roll(CAT_COUNT);
	stats_.level[startingSkill_] = 2;
	secondStartingSkill_ = -1;

	remaining_.clear();
	for (int p = 0; p < milestone1ProjectCount(); ++p) remaining_.push_back(p);

	// Each project's board is drawn from a seed of its own, so which project
	// you take first cannot change which bugs are in it.  That keeps the
	// "perfect line" a real number and keeps strategy comparison honest.
	for (int p = 0; p < milestone1ProjectCount(); ++p) {
		const ProjectDefinition &pd = projectDef(p);
		Rng r(mixSeed(seed, 0x1000 + static_cast<uint64_t>(p) * 0x9E37));
		std::vector<int> pool(pd.bugPool, pd.bugPool + pd.bugPoolSize);
		for (int i = 0; i < cfg_.bugsPerBoard + (hasBonus() ? 1 : 0) && !pool.empty(); ++i) {
			int k = r.roll(static_cast<int>(pool.size()));
			drawn_[p][i] = pool[k];
			pool.erase(pool.begin() + k);
		}
	}

	// Who evaluates each project is settled now too: nothing is rolled later.
	for (int p = 0; p < milestone1ProjectCount(); ++p) {
		Rng r(mixSeed(seed, 0xE000 + static_cast<uint64_t>(p) * 0x9E37));
		hackOdds_[p] = cfg_.hackOdds[r.roll(3)];
		strict_[p]   = r.roll(6) < hackOdds_[p];
	}

	// A deal that perfect play could not finish in time, leaving every bonus
	// alone, is dealt again.  The
	// last resort, bugs that never spread, always fits (tests/fairness.cpp).
	for (redeals_ = 0; ; ++redeals_) {
		dealTraits(redeals_);
		const unsigned all = (1u << milestone1ProjectCount()) - 1;
		if (daily()) planDaily();
		const bool fits = (cfg_.newCombat ? line(stats_, all, cfg_.upgradesOffered, false, hasBonus())
		                   : daily()      ? plan_->finish(all, stats_, cfg_.upgradesOffered, false, false, 0)
		                                  : bestLine(stats_, all, cfg_.upgradesOffered)) <= cfg_.milestoneDeadline;
		if (fits || redeals_ == dealTries()) break;
	}
	// The gear goes on last.  The same seed is the same run with or without it,
	// and every run can be won without any: gear only ever helps.
	if (!cfg_.newCombat) loadout_ = loadout;
	if (loadout_.has(EQ_ZSHRC)) {
		secondStartingSkill_ = (startingSkill_ + 1 + Rng(mixSeed(seed, 0xA11A5)).roll(CAT_COUNT - 1)) % CAT_COUNT;
		stats_.level[secondStartingSkill_] = 2;
	}
	if (daily() && loadout_.mask) planDaily(); // again, with the gear on
	computePerfectLine();
	if (cfg_.newCombat) computeLeast();
	phase_ = PHASE_BOOT;
}

// Shuffles each project's deck of traits over the bugs drawn for it.
void Game::dealTraits(int attempt) {
	for (int p = 0; p < milestone1ProjectCount(); ++p) {
		if (cfg_.newCombat) {
			Rng r(mixSeed(seed_, 0xA000 + static_cast<uint64_t>(p) * 0x9E37 +
			                     static_cast<uint64_t>(attempt) * 0x1F351));
			for (int i = 0; i < cfg_.bugsPerBoard; ++i) {
				traits_[p][i] = BugTraits();
				traits_[p][i].need = cfg_.bugHealth;
				traits_[p][i].attack = attempt == dealTries() ? ATTACK_NONE
				                     : static_cast<Attack>(ATTACK_GROW + r.roll(4));
			}
			continue;
		}
		const ProjectDefinition &pd = projectDef(p);
		std::vector<BugTraits> deck;
		for (int i = 0; i < pd.bugPoolSize; ++i)
			deck.push_back(writtenTraits(cfg_, bugDef(pd.bugPool[i])));
		Rng r(mixSeed(seed_, 0x7000 + static_cast<uint64_t>(p) * 0x9E37 +
		                     static_cast<uint64_t>(attempt) * 0x1F351));
		for (int i = 0; i < cfg_.bugsPerBoard && !deck.empty(); ++i) {
			const int k = r.roll(static_cast<int>(deck.size()));
			traits_[p][i] = deck[k];
			deck.erase(deck.begin() + k);
			if (attempt == dealTries()) {
				traits_[p][i].need = cfg_.progressToFix + cfg_.extraHealth;
				traits_[p][i].rate = 0;
			}
		}
		// Links come from their own dice, so they say nothing about the rest.
		Rng l(mixSeed(seed_, 0xB000 + static_cast<uint64_t>(p) * 0x9E37 +
		                     static_cast<uint64_t>(attempt) * 0x1F351));
		const bool linked = l.roll(100) < cfg_.linkPercent;
		const int  who = l.roll(cfg_.bugsPerBoard);
		const Link how = l.roll(2) ? LINK_HIDES : LINK_HELPS;
		if (linked && cfg_.bugsPerBoard > 1 && attempt != dealTries()) traits_[p][who].link = how;
	}
}

void Game::dismissBoot()    { if (phase_ == PHASE_BOOT) phase_ = PHASE_MILESTONE_START; }
void Game::beginMilestone() { if (phase_ == PHASE_MILESTONE_START) phase_ = PHASE_PROJECT_SELECT; }

// ---------------------------------------------------------------------------
//  The arithmetic the player is allowed to do in their head. (spec 4)
// ---------------------------------------------------------------------------

int Game::progressFor(int category) const {
	if (cfg_.newCombat) return cfg_.hitRight + (stats_.level[category] >= 2 ? cfg_.skillHit : 0);
	return baseProgress(category) + (boostToday() == category ? cfg_.boostPay : 0);
}

int Game::baseProgress(int category) const { return gainAt(stats_.level[category]); }

int Game::gainAt(int level) const {
	return (level >= 2 ? cfg_.progressAtLv2 : cfg_.progressAtLv1) +
	       (loadout_.has(EQ_SANITIZER) ? cfg_.sanitizerBonusProgress : 0);
}

// Fewest command-days to clear a board, knowing every category, playing the
// order optimally.  Escalation means this is a search rather than a sum.
// Generalized over any number of simultaneous bugs (see
// GAME_DESIGN_AUDIT.md, "bugs per board") -- at two bugs this reproduces the
// original hand-written two-bug search exactly, entry for entry.
int Game::searchIdeal(std::vector<int> n, std::vector<int> e, const std::vector<int> &gain,
                      const std::vector<int> &escRate, std::vector<int> &memo,
                      const std::vector<Link> &link, int nBucket, int eBucket) const {
	bool any = false;
	for (int x : n) if (x > 0) any = true;
	if (!any) return 0;

	size_t key = 0;
	for (int x : n) key = key * static_cast<size_t>(nBucket) + static_cast<size_t>(std::min(x, nBucket - 1));
	for (int x : e) key = key * static_cast<size_t>(eBucket) + static_cast<size_t>(std::min(x, eBucket - 1));
	if (memo[key] >= 0) return memo[key];
	memo[key] = kBigNumber;

	int best = kBigNumber;
	const int cap = escalationCap();
	for (size_t i = 0; i < n.size(); ++i) {
		if (n[i] <= 0) continue;
		std::vector<int> nn = n, ne = e;
		bool hidden = false;
		for (size_t j = 0; j < n.size(); ++j)
			hidden = hidden || (j != i && n[j] > 0 && link[j] == LINK_HIDES);
		if (hidden) continue; // it would do nothing
		nn[i] = std::max(0, n[i] - gain[i]);
		if (nn[i] == 0 && link[i] == LINK_HELPS)
			for (size_t j = 0; j < n.size(); ++j) if (j != i && nn[j] > 0) --nn[j];
		if (cfg_.telegraphs) {
			for (size_t j = 0; j < n.size(); ++j) {
				if (j == i) continue;
				if (nn[j] > 0 && escRate[j] > 0 && ne[j] < cap) {
					const int inc = std::min(escRate[j], cap - ne[j]);
					nn[j] += inc; ne[j] += inc;
				}
			}
		}
		best = std::min(best, 1 + searchIdeal(nn, ne, gain, escRate, memo, link, nBucket, eBucket));
	}
	memo[key] = best;
	return best;
}

int Game::idealDaysFor(int project, const PlayerStats &st) const {
	if (daily()) return plan_->finish(1u << project, st, 0, false, false, day_) - day_;
	const int nb = cfg_.bugsPerBoard;
	std::vector<int> gain(nb), need(nb), e0(nb, 0), escRate(nb);
	std::vector<Link> link(nb);
	for (int i = 0; i < nb; ++i) {
		const BugDefinition &bd = bugDef(drawn_[project][i]);
		if (projectDef(project).toolDisabled[bd.category]) return kBigNumber;
		gain[i]    = gainAt(st.level[bd.category]);
		escRate[i] = traits_[project][i].rate;
		need[i]    = traits_[project][i].need;
		link[i]    = traits_[project][i].link;
	}
	// A bug's progress-remaining never exceeds baseNeed + escalationCap, and
	// nBucket is sized with headroom above that; eBucket exactly spans
	// [0, escalationCap].  Keeping the memo sized to the board in play (not a
	// fixed worst case) is what keeps this cheap even though it is now
	// generic over board size.
	const int nBucket = 8, eBucket = escalationCap() + 1;
	size_t memoSize = 1;
	for (int i = 0; i < nb; ++i) memoSize *= static_cast<size_t>(nBucket) * static_cast<size_t>(eBucket);
	std::vector<int> memo(memoSize, -1);
	return searchIdeal(need, e0, gain, escRate, memo, link, nBucket, eBucket) + cfg_.evalCostOnPass;
}

int Game::bonusDaysFor(int project, const PlayerStats &st) const {
	const int cat = bugDef(drawn_[project][cfg_.bugsPerBoard]).category;
	const int gain = gainAt(st.level[cat]);
	return (cfg_.progressToFix + cfg_.extraHealth + gain - 1) / gain * cfg_.commandCost;
}

int Game::bestLine(PlayerStats st, unsigned mask, int upgradesLeft, bool firstFree, bool bonus) const {
	if (mask == 0) return 0;
	int best = kBigNumber;
	for (int p = 0; p < milestone1ProjectCount(); ++p) {
		if (!(mask & (1u << p))) continue;
		const int d = idealDaysFor(p, st) - (firstFree ? cfg_.commandCost : 0);
		const unsigned rest = mask & ~(1u << p);
		if (rest == 0) { best = std::min(best, d); continue; }
		// Without the bonus, and with it where it would earn something.
		for (int b = 0; b < (bonus && !firstFree ? 2 : 1); ++b) {
			const int here = d + (b ? bonusDaysFor(p, st) : 0);
			const bool ff = firstFree || b;
			bool any = false;
			for (int s = 0; upgradesLeft > 0 && s < CAT_COUNT; ++s) {
				if (st.level[s] >= cfg_.maxLevel) continue;
				any = true;
				PlayerStats st2 = st;
				st2.level[s]++;
				best = std::min(best, here + bestLine(st2, rest, upgradesLeft - 1, ff, bonus));
			}
			if (!any) best = std::min(best, here + bestLine(st, rest, upgradesLeft, ff, bonus));
		}
	}
	return best;
}

void Game::computePerfectLine() {
	unsigned mask = 0;
	for (int p = 0; p < milestone1ProjectCount(); ++p) mask |= (1u << p);
	if (cfg_.newCombat) {
		record_.perfectDays = line(stats_, mask, cfg_.upgradesOffered, false, hasBonus());
		return;
	}
	record_.perfectDays = daily() ? plan_->finish(mask, stats_, cfg_.upgradesOffered, false, hasBonus(), 0)
	                              : bestLine(stats_, mask, cfg_.upgradesOffered, false, hasBonus());
}

// ---------------------------------------------------------------------------
//  Encounter
// ---------------------------------------------------------------------------

void Game::openEncounter(int project) {
	enc_ = EncounterState();
	enc_.project  = project;
	enc_.bugCount = cfg_.bugsPerBoard;
	enc_.startedFree = firstFree_;
	enc_.startDay = day_;
	for (int i = 0; i < enc_.bugCount; ++i) {
		enc_.bugs[i].def    = drawn_[project][i];
		enc_.bugs[i].traits = traits_[project][i];
	}

	const ProjectDefinition &pd = projectDef(project);
	emitRule();
	emit(std::string("> cd ~/") + pd.id, ST_BRIGHT);
	emit(pd.tagline, ST_DIM);
	emit(std::string("Two problems in ") + pd.name + ". Neither one announces itself.", ST_NORMAL);
	for (int i = 0; i < enc_.bugCount; ++i) {
		const Link k = enc_.bugs[i].traits.link;
		if (k == LINK_NONE) continue;
		const std::string me = "bug " + std::to_string(i + 1);
		std::string other = enc_.bugCount == 2 ? "bug " + std::to_string(2 - i) : "the others";
		emit(k == LINK_HIDES ? "!! " + me + " hides " + other + ": nothing works on " + other +
		                       " until " + me + " is fixed."
		                     : "-> " + me + " helps " + other + ": fix it and " + other +
		                       " gets 1 progress for free.",
		     k == LINK_HIDES ? ST_ACCENT : ST_BRIGHT);
	}
	if (firstFree_)
		emit(cfg_.newCombat ? "make -j: your first day here is free: " + std::to_string(cfg_.bonusFreeCommands) + " commands."
		                    : std::string("make -j: the first command here costs no day."), ST_BRIGHT);
	if (cfg_.hacks) {
		static const char *kOften[] = {"never", "1 time in 6", "1 time in 3", "half the time",
		                               "2 times in 3", "5 times in 6", "every time"};
		emit(std::string("The evaluator for this one reads the code ") + kOften[hackOdds_[project]] + ".",
		     ST_NORMAL);
	}
	applyLv3Passive();
	applyDuckPassive();
	tellMorning();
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

// The Rubber Duck: one wrong type less on bug 1.  Which one is settled by the seed.
void Game::applyDuckPassive() {
	BugState &b = enc_.bugs[0];
	if (!loadout_.has(EQ_DUCK) || b.revealed) return;
	const int cat = bugDef(b.def).category;
	std::vector<int> wrong;
	for (int c = 0; c < CAT_COUNT; ++c) if (c != cat && !b.ruledOut[c]) wrong.push_back(c);
	if (wrong.empty()) return;
	const int out = wrong[Rng(mixSeed(seed_, 0xD0C0 + static_cast<uint64_t>(enc_.project) * 0x9E37))
	                      .roll(static_cast<int>(wrong.size()))];
	b.ruledOut[out] = true;
	deduceCategories(b);
	std::string line = std::string("[gear] Rubber Duck: bug 1 is not ") + categoryTag(out);
	if (b.revealed) line += std::string(", so it is ") + categoryTag(cat);
	emit(line + ".", ST_BRIGHT);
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

int Game::hiddenBy(int bug) const {
	if (bug >= enc_.bugCount) return -1;
	for (int i = 0; i < enc_.bugCount; ++i)
		if (i != bug && !enc_.bugs[i].fixed && enc_.bugs[i].traits.link == LINK_HIDES) return i;
	return -1;
}

// How much progress this bug now demands.  Grows when it is left alone.
int Game::needOf(const BugState &b) const {
	return b.traits.need + b.extra + b.misread;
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
		if (!b.traits.rate || b.extra >= escalationCap()) continue;
		const int worse = std::min(b.traits.rate, escalationCap() - b.extra);
		b.extra += worse;
		record_.spreadWork += worse;
		char line[192];
		std::snprintf(line, sizeof(line),
		              "!! bug %d spread while you were elsewhere. it needs %d now.",
		              i + 1, needOf(b));
		emit(line, ST_ACCENT);
	}
}

// Work done on a bug, and what fixing it does to the others.
void Game::progressBug(int bug, int gain) {
	BugState &b = enc_.bugs[bug];
	b.progress += gain;
	if (b.progress < needOf(b)) return;
	b.fixed = b.revealed = true;
	if (!b.hacked) record_.bugsFixed++;
	if (!b.hacked) emit("   FIXED: " + std::string(bugDef(b.def).onFix), ST_BRIGHT);
	if (b.traits.link != LINK_HELPS) return;
	for (int i = 0; i < enc_.bugCount; ++i) {
		if (enc_.bugs[i].fixed) continue;
		emit("-> that helped: bug " + std::to_string(i + 1) + " gets +1 progress.", ST_BRIGHT);
		progressBug(i, 1);
	}
}

// The board is clear: there is always more you could do.
void Game::openBonus() {
	const int at = enc_.bugCount;
	enc_.bonusOpen = true;
	enc_.used = 0; // a fresh morning, as every board (new combat)
	enc_.lastTool = -1;
	enc_.bugs[at] = BugState();
	enc_.bugs[at].def = drawn_[enc_.project][at];
	enc_.bugs[at].traits.need = cfg_.newCombat ? cfg_.bugHealth : cfg_.progressToFix + cfg_.extraHealth;
	BugState &b = enc_.bugs[at];
	for (int c = 0; cfg_.lv3RevealsCategory && c < CAT_COUNT; ++c) {
		if (stats_.level[c] < 3) continue;
		if (bugDef(b.def).category == c) b.revealed = true;
		else { b.ruledOut[c] = true; deduceCategories(b); }
	}
	emit("Both parts work: hand it in now for 100/100. Or do the bonus part for 125/125.", ST_BRIGHT);
	if (!firstFree_ && remaining_.size() > 1)
		emit(cfg_.newCombat ? "   it also earns make -j: your first day in every later project is free, " + std::to_string(cfg_.bonusFreeCommands) + " commands."
		                    : std::string("   it also earns make -j: the first command in every later project costs no day."), ST_NORMAL);
}

// ---------------------------------------------------------------------------
//  The dirty hack
// ---------------------------------------------------------------------------

bool Game::canHack(int bug) const {
	if (!cfg_.hacks || phase_ != PHASE_ENCOUNTER || enc_.hackUsed) return false;
	if (bug < 0 || bug >= enc_.bugCount || enc_.bugs[bug].fixed) return false;
	const int left = needOf(enc_.bugs[bug]) - enc_.bugs[bug].progress;
	if (cfg_.newCombat) return left <= cfg_.hackReach && !enc_.bugs[bug].shield;
	return left == 1 && hiddenBy(bug) < 0;
}

bool Game::hackPending() const {
	for (int i = 0; i < enc_.bugCount; ++i) if (enc_.bugs[i].hacked) return true;
	return false;
}

// Would a hack finish the board from here, with no more commands?
bool Game::hackClears() const {
	for (int i = 0; i < enc_.bugCount; ++i) {
		if (!canHack(i)) continue;
		bool all = true;
		for (int j = 0; j < enc_.bugCount; ++j)
			if (j != i && !enc_.bugs[j].fixed)
				all = all && enc_.bugs[i].traits.link == LINK_HELPS &&
				      needOf(enc_.bugs[j]) - enc_.bugs[j].progress == 1;
		if (all) return true;
	}
	return false;
}

// Said once a run, the first time it matters: the price before the offer.
void Game::tellAboutHacks() {
	if (hackTold_) return;
	for (int i = 0; i < enc_.bugCount; ++i) {
		if (!canHack(i)) continue;
		hackTold_ = true;
		if (cfg_.newCombat)
			emit("-> bug " + std::to_string(i + 1) + " is nearly done: a dirty hack covers it for free, "
			     "but no bonus part. If the evaluator reads the code, you lose a command and it is back.", ST_NORMAL);
		else
			emit("-> bug " + std::to_string(i + 1) + " has one progress to go: a dirty hack covers it for no day, "
			     "but no bonus part. If the evaluator reads the code, you lose a day and it is back.", ST_NORMAL);
		return;
	}
}

void Game::doHack(int bug) {
	enc_.hackUsed = true;
	record_.hacks++;
	emitRule();
	emit(user_ + "@codam:~/" + projectDef(enc_.project).id +
	     "$ git commit -m \"it works, do not touch\"  # bug " + std::to_string(bug + 1), ST_BRIGHT);
	emit(std::string(cfg_.newCombat ? "-> HACKED. no time spent. bug " : "-> HACKED. no day spent. bug ") + std::to_string(bug + 1) +
	     " stays quiet as long as nobody reads the code.", ST_BRIGHT);
	enc_.bugs[bug].hacked = true;
	progressBug(bug, needOf(enc_.bugs[bug]) - enc_.bugs[bug].progress);
	boardChanged();
	checkDeadline();
	warnIfLost();
}

// The evaluator opens the file.  Returns whether they found it.
bool Game::hackCaught() {
	bool found = false;
	for (int i = 0; i < enc_.bugCount; ++i) {
		BugState &b = enc_.bugs[i];
		if (!b.hacked) continue;
		b.hacked = b.fixed = false;
		const int back = cfg_.newCombat ? cfg_.hitRight : 1; // one good command's worth
		b.progress = needOf(b) - back;
		record_.hacksCaught++;
		found = true;
		emit("Evaluator: and what is this supposed to be?", ST_ACCENT);
		emit("!! CAUGHT. bug " + std::to_string(i + 1) + " is back: " + std::to_string(back) +
		     (cfg_.newCombat ? " work to go, " : " progress to go, ") +
		     categoryTag(bugDef(b.def).category) + ".", ST_ACCENT);
	}
	return found;
}

// After a command or a hack: is there anything left to do here?
void Game::boardChanged() {
	if (!boardClear()) return;
	if (hackPending())
		emit("Everything looks fixed. Book the evaluation, and hope nobody scrolls down.", ST_BRIGHT);
	else if (hasBonus() && !enc_.hackUsed) openBonus();
	else emit("Everything is fixed. Book the evaluation.", ST_BRIGHT);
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
		// Out of days: the only reachable states here are the last project
		// with its board clear, where passing is free, or one hack from it.
		if (day_ < deadline()) {
			const ProjectDefinition &pd = projectDef(enc_.project);
			for (int b = 0; b < openBugs(); ++b) {
				if (enc_.bugs[b].fixed) continue;
				for (int t = 0; t < TOOL_COUNT; ++t) {
					if (pd.toolDisabled[t]) continue;
					Action a; a.kind = ACT_COMMAND; a.tool = t; a.bug = b;
					out.push_back(a);
					if (!canCall(b, t)) continue;
					a.call = true;
					out.push_back(a);
				}
			}
		}
		for (int b = 0; b < enc_.bugCount; ++b) {
			if (!canHack(b)) continue;
			Action h; h.kind = ACT_HACK; h.bug = b;
			out.push_back(h);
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
	if (lost()) { Action x; x.kind = ACT_GIVE_UP; out.push_back(x); }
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
			if (a.tool < 0 || a.tool >= TOOL_COUNT) return false;
			if (a.bug < 0 || a.bug >= openBugs() || enc_.bugs[a.bug].fixed) return false;
			if (projectDef(enc_.project).toolDisabled[a.tool]) return false;
			if (day_ >= deadline()) return false;
			if (a.call && !canCall(a.bug, a.tool)) return false;
			if (cfg_.newCombat) doStrike(a.tool, a.bug);
			else                doCommand(a.tool, a.bug, a.call);
			return true;

		case ACT_EVALUATE:
			if (phase_ != PHASE_ENCOUNTER) return false;
			doEvaluate();
			return true;

		case ACT_UPGRADE:
			if (phase_ != PHASE_UPGRADE) return false;
			if (a.skill < 0 || a.skill >= CAT_COUNT) return false;
			if (stats_.level[a.skill] >= cfg_.maxLevel) return false;
			doUpgrade(a.skill);
			return true;

		case ACT_HACK:
			if (!canHack(a.bug)) return false;
			doHack(a.bug);
			return true;

		case ACT_GIVE_UP:
			if (!lost()) return false;
			record_.gaveUp = true;
			blackhole();
			return true;
	}
	return false;
}

void Game::doCommand(int tool, int bugIndex, bool call) {
	BugState &b = enc_.bugs[bugIndex];
	const BugDefinition &bd = bugDef(b.def);
	const ProjectDefinition &pd = projectDef(enc_.project);
	const int cat = toolCategory(tool);

	const bool bonus = bugIndex == enc_.bugCount;
	const bool freeMiss = bd.category != cat && freeMissReady();
	const int  cost = freeMiss || (firstFree_ && enc_.commandsRun == 0) ? 0 : cfg_.commandCost;
	const bool known = !call && bd.category == cat && knownFirst(bugIndex);
	const int  power = progressFor(cat) + (call || known ? cfg_.callPay : 0); // before the day turns
	record_.calls += call;
	day_ += cost;
	enc_.daysSpent += cost;
	enc_.commandsRun++;

	emitRule();
	char prompt[256];
	std::snprintf(prompt, sizeof(prompt), "%s@codam:~/%s$ %s ./%s_test  # bug %d",
	              user_.c_str(), pd.id, toolCommand(tool), pd.id, bugIndex + 1);
	emit(prompt, ST_BRIGHT);

	if (bd.category == cat) {
		const int hider = hiddenBy(bugIndex);
		(hider < 0 ? record_.daysFixing : record_.daysRuling) += cost;
		b.revealed = true;
		emitBlock(bd.onHit, ST_NORMAL);
		emit(voiceOnHit(pd.voice), ST_DIM);

		const int gain = hider < 0 ? power : 0;
		b.hit = b.hit || hider < 0;
		if (known) emit("-> you knew what it was: +" + std::to_string(cfg_.callPay) + ".", ST_NORMAL);
		if (call) {
			record_.callsRight++;
			emit(std::string("-> you called it: ") + categoryTag(cat) + ".", ST_BRIGHT);
		}
		char line[192];
		std::snprintf(line, sizeof(line), "-> %s %s found it. bug %d: +%d progress (%d/%d)",
		              categoryTag(cat), categoryGlyph(cat), bugIndex + 1, gain,
		              std::min(b.progress + gain, needOf(b)), needOf(b));
		emit(line, ST_BRIGHT);
		if (hider >= 0)
			emit("!! bug " + std::to_string(hider + 1) + " hides it. fix that one first.", ST_ACCENT);
		else
			progressBug(bugIndex, gain);
		if (b.fixed) emit(voiceOnFix(pd.voice), ST_DIM);
	} else {
		record_.daysRuling += cost;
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
		if (call) {
			b.misread += cfg_.callCost;
			emit("!! you were sure, and wrong. bug " + std::to_string(bugIndex + 1) + " needs " +
			     std::to_string(needOf(b)) + " now.", ST_ACCENT);
		}
		emit(voiceOnMiss(pd.voice, missVariant_), ST_DIM);

		bool wasRevealed = b.revealed;
		deduceCategories(b);
		if (b.revealed && !wasRevealed) {
			emit(std::string("-> that leaves one. bug ") + std::to_string(bugIndex + 1) +
			     " is " + categoryTag(bd.category) + " " + categoryGlyph(bd.category) + ".",
			     ST_BRIGHT);
		}
	}

	if (tool == TOOL_VALGRIND && cfg_.valgrindHints) hintAtOthers(bugIndex);
	if (freeMiss) {
		enc_.freeMissUsed = true;
		emit("[gear] Second Monitor: dead end caught early -- 0 days lost.", ST_BRIGHT);
	} else {
		escalateOthers(bugIndex);
	}

	if (bonus && b.fixed) {
		record_.bonusParts++;
		emit("BONUS DONE. Book the evaluation: 125/125.", ST_BRIGHT);
		if (!firstFree_ && remaining_.size() > 1) {
			firstFree_ = true;
			emit("   you have make -j now: the first command in every project costs no day.", ST_BRIGHT);
		}
	} else if (!bonus) {
		boardChanged();
		tellAboutHacks();
	}

	checkDeadline();
	warnIfLost();
	if (cost) tellMorning();
}

// valgrind ran the whole program, so it has seen the other bugs too.
void Game::hintAtOthers(int target) {
	for (int i = 0; i < enc_.bugCount; ++i) {
		BugState &b = enc_.bugs[i];
		if (i == target || b.fixed || b.revealed || b.ruledOut[CAT_MEM]) continue;
		const int cat = bugDef(b.def).category;
		const std::string who = "bug " + std::to_string(i + 1);
		if (cat == CAT_MEM) b.revealed = true;
		else                { b.ruledOut[CAT_MEM] = true; deduceCategories(b); }
		std::string line = "-> it watched the whole program: " + who + " is " +
		                   (cat == CAT_MEM ? "" : "not ") + categoryTag(CAT_MEM);
		if (cat != CAT_MEM && b.revealed) line += std::string(", so it is ") + categoryTag(cat);
		emit(line + ".", ST_BRIGHT);
	}
}

// ---------------------------------------------------------------------------
//  Knowing when it is over
// ---------------------------------------------------------------------------

// Every number in here is on the screen, so this never gives a category away.
int Game::minDaysLeft() const {
	if (daily()) return minDaysDaily();
	int days = 0, untouched = static_cast<int>(remaining_.size());
	if (phase_ == PHASE_ENCOUNTER) {
		--untouched;
		days += cfg_.evalCostOnPass;
		for (int i = 0; i < enc_.bugCount; ++i) {
			const BugState &b = enc_.bugs[i];
			if (b.fixed) continue;
			int gain = 1;
			for (int c = 0; c < CAT_COUNT; ++c)
				if (b.revealed ? c == bugDef(b.def).category : !b.ruledOut[c])
					gain = std::max(gain, progressFor(c));
			int work = needOf(b) - b.progress;
			for (int j = 0; j < enc_.bugCount; ++j) // help still to come
				if (j != i && !enc_.bugs[j].fixed && enc_.bugs[j].traits.link == LINK_HELPS) --work;
			days += (std::max(0, work) + gain - 1) / gain * cfg_.commandCost;
		}
		if (firstFree_ && enc_.commandsRun == 0) days = std::max(0, days - cfg_.commandCost);
		if (cfg_.hacks && !enc_.hackUsed) days = std::max(0, days - cfg_.commandCost);
	}
	const int gain = std::max(gainAt(1), gainAt(2));
	const int bug = (cfg_.progressToFix + gain - 1) / gain * cfg_.commandCost;
	// A hack can take one more day off each project still to open.
	const int hack = cfg_.hacks ? cfg_.commandCost : 0;
	days += untouched * (cfg_.bugsPerBoard * bug - hack + cfg_.evalCostOnPass);
	// make -j takes a day off each later project; earning it takes one.
	const int later = phase_ == PHASE_ENCOUNTER ? untouched : untouched - 1;
	if (firstFree_)      days -= untouched * cfg_.commandCost;
	else if (hasBonus()) days -= std::max(0, later * cfg_.commandCost - bug);
	return days;
}

void Game::warnIfLost() {
	if (lostShown_ || !lost()) return;
	lostShown_ = true;
	const int need = cfg_.newCombat ? minCommandsLeft() : minDaysLeft(), left = daysLeft();
	emitRule();
	emit("!! this run can no longer be won: at least " + std::to_string(need) +
	     (cfg_.newCombat ? need == 1 ? " command" : " commands" : need == 1 ? " day" : " days") + " of work, " + std::to_string(left) + " left.", ST_ACCENT);
	emit("   play on if you like, or end it and see what the bugs were.", ST_NORMAL);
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

	const bool ready = boardClear();
	if (!ready || (hackPending() && strict_[enc_.project])) {
		emit(std::string(user_) + "@codam:~$ book evaluation", ST_BRIGHT);
		const bool caught = ready && hackCaught(); // open bugs are what they see first
		const int cost = std::min(cfg_.newCombat ? cfg_.failCommands : cfg_.evalCostOnFail, daysLeft());
		if (!cfg_.newCombat) {
			day_ += cost;
			enc_.daysSpent += cost;
		}
		record_.daysFailed += cost;
		if (!caught) emit(named(pd.evalFail), ST_ACCENT);
		if (!cost) { blackhole(); return; } // that was the last try
		if (cfg_.newCombat) {
			emit("-> that cost a command.", ST_NORMAL);
			spendIdle(cost);
		} else emit(caught ? "-> one day gone, and the bug still needs fixing."
		            : "-> one day gone. the bugs are still there.", ST_NORMAL);
		checkDeadline();
		warnIfLost();
		tellMorning();
		return;
	}

	day_ += cfg_.evalCostOnPass;
	enc_.daysSpent += cfg_.evalCostOnPass;
	passProject();
}

void Game::passProject() {
	const ProjectDefinition &pd = projectDef(enc_.project);
	// 125 is the full clear: the bonus part as well.
	const bool full = bonusDone();
	enc_.grade  = full ? cfg_.gradeFullClear : cfg_.gradePass;
	enc_.passed = true;

	const size_t from = log_.size();
	emit(std::string(user_) + "@codam:~$ book evaluation", ST_BRIGHT);
	emit(named(full ? pd.evalFullClear : pd.evalPass), ST_BRIGHT);
	if (full) emit("125/125 -- Outstanding project!", ST_BRIGHT);
	if (hackPending()) emit("(nobody scrolled down. the hack got through.)", ST_NORMAL);
	lastEvaluation_.assign(log_.begin() + from, log_.end());

	const int slot = record_.projectsDone;
	record_.daysPerProject[slot]    = enc_.daysSpent;
	record_.gradePerProject[slot]   = enc_.grade;
	record_.projectOrder[slot]      = enc_.project;
	if (cfg_.newCombat) {
		int t[2];
		for (int i = 0; i < 2; ++i) t[i] = bugDef(enc_.bugs[i].def).category;
		record_.perfectPerProject[slot] = fastest(openingBoard(enc_.project, stats_, enc_.startedFree), t, stats_.level, false, cfg_);
		if (full) { // the bonus alone: exact enough for a table
			const int b[2] = {bugDef(enc_.bugs[enc_.bugCount].def).category, 0};
			record_.perfectPerProject[slot] += fastest(bonusBoard(), b, stats_.level, false, cfg_);
		}
	} else if (daily()) {
		const uint32_t clear = plan_->clears(enc_.project, stats_, plan_->opening(enc_.project, enc_.startedFree, enc_.startDay));
		int best = DailyPlanner::kDays;
		for (int d = 0; d < DailyPlanner::kDays; ++d) {
			if (!(clear >> d & 1)) continue;
			if (!full) { best = d; break; }
			const uint32_t done = plan_->bonusClears(enc_.project, stats_, plan_->board[enc_.project].bonusNeed,
			                                         plan_->calls, d);
			if (done) best = std::min(best, __builtin_ctz(done));
		}
		record_.perfectPerProject[slot] = best - enc_.startDay;
	} else
	record_.perfectPerProject[slot] = idealDaysFor(enc_.project, stats_) -
	                                  (enc_.startedFree ? cfg_.commandCost : 0) +
	                                  (full ? bonusDaysFor(enc_.project, stats_) : 0);
	int maxExtra = 0;
	for (int i = 0; i < enc_.bugCount; ++i) maxExtra = std::max(maxExtra, enc_.bugs[i].extra);
	record_.maxExtraPerProject[slot] = maxExtra;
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
	static const char *const kFurther[CAT_COUNT] = { // new combat, Lv2
		", and it cleans both bugs.", ", and it holds both bugs.", ", and it reaches the other bug for 2."};
	if (lv == 2 && cfg_.newCombat)
		emit(std::string("   ") + toolCommand(skill) + " does " + std::to_string(cfg_.hitRight + cfg_.skillHit) +
		     " work now" + kFurther[skill], ST_NORMAL);
	else if (lv == 2)
		emit(std::string("   ") + toolCommand(skill) + (daily() ? " does 1 more progress now." : " now finds the whole bug in one day."),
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
	if (!boardClear() && !hackClears()) return false;
	return cfg_.evalCostOnPass == 0;
}

void Game::checkDeadline() {
	if (record_.cleared || phase_ == PHASE_BLACKHOLE) return;
	if (remaining_.empty()) return;
	if (day_ < deadline()) return;
	if (!overrun_ && canStillFinish()) return;
	blackhole();
}

// A lost run pays too: for the bugs and the projects it did get done.
void Game::payEvalPoints() {
	if (cfg_.newCombat) return;
	int ep = record_.bugsFixed * cfg_.epPerBug + record_.projectsDone * cfg_.epPerProject;
	for (int i = 0; i < record_.projectsDone; ++i)
		if (record_.gradePerProject[i] >= cfg_.gradeFullClear) ep += cfg_.epBonus125;
	if (record_.cleared) ep += cfg_.epClearBonus + std::max(0, daysLeft()) * cfg_.epPerUnusedDay;
	record_.epEarned = ep;
}

void Game::blackhole() {
	record_.blackholed = true;
	record_.days = day_;
	payEvalPoints();
	emitRule();
	emit(record_.gaveUp ? "You stopped fighting the deadline." : "The deadline passed.", ST_ACCENT);
	emit(user_ + " has been absorbed by the Black Hole.", ST_ACCENT);
	phase_ = PHASE_BLACKHOLE;
}

void Game::finishRun() {
	record_.cleared = true;
	record_.days = day_;
	payEvalPoints();
	emitRule();
	emit("Milestone 1 cleared.", ST_BRIGHT);
	emit("You are still a student. " + std::to_string(deadline() - record_.days) +
	     (cfg_.newCombat ? " command(s) to spare." : " day(s) to spare."), ST_NORMAL);
	phase_ = PHASE_RUN_SUMMARY;
}

} // namespace codam
