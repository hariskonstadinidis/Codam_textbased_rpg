// The new combat, as the run sees it: the rules are in combat.cpp, this turns
// them into the board, the words on the screen and the clock.

#include <algorithm>

#include "engine.h"

namespace codam {

// --- the board ---------------------------------------------------------------

void Game::types(int out[2]) const {
	if (enc_.bonusOpen) {
		out[0] = bugDef(enc_.bugs[enc_.bugCount].def).category;
		out[1] = 0;
		return;
	}
	for (int i = 0; i < 2; ++i) out[i] = bugDef(enc_.bugs[i].def).category;
}

// The bugs that can be worked on.  The bonus part is a board of its own.
DuelBoard Game::board() const {
	DuelBoard b;
	for (int i = 0; i < 2; ++i) {
		const int at = enc_.bonusOpen ? enc_.bugCount : i;
		if (enc_.bonusOpen && i) break;
		const BugState &s = enc_.bugs[at];
		Foe &f = b.foe[i];
		f.work   = s.fixed ? 0 : needOf(s) - s.progress;
		f.shield = s.shield;
		f.extra  = s.extra;
		f.attack = s.traits.attack;
		f.pinned = s.pinned && !s.fixed;
		f.mask   = 0;
		for (int c = 0; c < CAT_COUNT; ++c)
			if (s.revealed ? bugDef(s.def).category == c : !s.ruledOut[c]) f.mask |= 1 << c;
	}
	b.used = enc_.used;
	b.last = enc_.lastTool;
	b.free = enc_.startedFree && !enc_.bonusOpen ? std::max(0, cfg_.bonusFreeCommands - enc_.commandsRun) : 0;
	return b;
}

// And back.  What each bug still needs is need + extra - progress.
void Game::readBoard(const DuelBoard &b) {
	for (int i = 0; i < 2; ++i) {
		if (enc_.bonusOpen && i) break;
		BugState &s = enc_.bugs[enc_.bonusOpen ? enc_.bugCount : i];
		if (s.fixed) continue;
		const Foe &f = b.foe[i];
		if (f.extra > s.extra) record_.spreadWork += f.extra - s.extra;
		s.extra    = f.extra;
		s.shield   = f.shield;
		s.pinned   = f.pinned;
		s.progress = needOf(s) - f.work;
		for (int c = 0; c < CAT_COUNT; ++c) if (!(f.mask >> c & 1)) s.ruledOut[c] = true;
		deduceCategories(s);
	}
	enc_.used = b.used;
	enc_.lastTool = b.last;
}

DuelBoard Game::openingBoard(int project, const PlayerStats &st, bool free) const {
	DuelBoard b;
	for (int i = 0; i < 2; ++i) {
		b.foe[i].work   = traits_[project][i].need;
		b.foe[i].attack = traits_[project][i].attack;
		for (int c = 0; c < CAT_COUNT; ++c) { // Lv3 has looked already
			if (st.level[c] < 3) continue;
			if (bugDef(drawn_[project][i]).category == c) b.foe[i].mask = 1 << c;
			else                                          b.foe[i].mask &= ~(1 << c);
		}
	}
	b.free = free ? cfg_.bonusFreeCommands : 0;
	return b;
}

DuelBoard Game::bonusBoard() const {
	DuelBoard b;
	b.foe[0].work = cfg_.bugHealth;
	return b;
}

void Game::spend(int commands) {
	overrun_ = day_ + commands > cfg_.milestoneDeadline;
	day_ = std::min(cfg_.milestoneDeadline, day_ + commands);
	enc_.daysSpent += commands;
}

// --- a command -----------------------------------------------------------------

void Game::doStrike(int tool, int bugIndex) {
	BugState &b = enc_.bugs[bugIndex];
	const bool bonus = enc_.bonusOpen;
	const int  slot = bonus ? 0 : bugIndex;
	const BugDefinition &bd = bugDef(b.def);
	const ProjectDefinition &pd = projectDef(enc_.project);
	const std::string me = "bug " + std::to_string(bugIndex + 1);
	const std::string other = "bug " + std::to_string(2 - bugIndex);

	int type[2];
	types(type);
	DuelBoard board = this->board();
	const bool was = b.revealed;
	const Strike s = strike(board, slot, tool, type, stats_.level, cfg_);

	enc_.commandsRun++;
	spend(s.spent);
	record_.stolen += s.stolen;
	(s.match ? record_.daysFixing : record_.daysRuling) += s.spent - s.stolen;

	emitRule();
	emit(user_ + "@codam:~/" + pd.id + "$ " + toolCommand(tool) + " ./" + pd.id + "_test  # " + me, ST_BRIGHT);
	const std::string tag = std::string(categoryTag(tool)) + " " + categoryGlyph(tool);
	if (s.match) {
		emitBlock(bd.onHit, ST_NORMAL);
		emit(voiceOnHit(pd.voice), ST_DIM);
		emit("-> " + tag + " found it. " + me + ": " + std::to_string(s.damage) + " work done" +
		     (s.blocked ? ", " + std::to_string(s.blocked) + " stopped by its shield." : "."), ST_BRIGHT);
	} else {
		enc_.wrongCommands++;
		emitBlock(toolCleanOutput(tool, missVariant_++), ST_DIM);
		emit(std::string("-> nothing wrong with ") + categoryName(tool) + " here. " + me + " is not " +
		     categoryTag(tool) + ".", ST_NORMAL);
		emit(voiceOnMiss(pd.voice, missVariant_), ST_DIM);
	}

	// What else it did.
	for (int i = 0; i < 2; ++i) {
		const std::string &who = i ? other : me;
		if (s.flush[i] == FLUSH_SHIELD) emit("-> valgrind also broke a shield off " + who + ".", ST_BRIGHT);
		if (s.flush[i] == FLUSH_GROWTH) emit("-> valgrind also took back 1 that " + who + " had grown.", ST_BRIGHT);
	}
	if (s.pin)      emit("-> gdb holds " + me + ": it does nothing tonight.", ST_BRIGHT);
	if (s.pinOther) emit("-> gdb holds " + other + " too.", ST_BRIGHT);
	if (s.splash || s.soaked)
		emit("-> strace also reached " + other + ": " + std::to_string(s.splash) + " work" +
		     (s.soaked ? ", " + std::to_string(s.soaked) + " stopped by its shield." : "."), ST_BRIGHT);

	const bool open[2] = {bonus || !enc_.bugs[0].fixed, !bonus && !enc_.bugs[1].fixed};
	readBoard(board);
	if (s.named) {
		std::string all;
		for (int i = 0; i < 2; ++i)
			if (open[i]) {
				const int at = bonus ? enc_.bugCount : i;
				all += (all.empty() ? "bug " : ", bug ") + std::to_string(at + 1) + " is " +
				       categoryTag(type[i]) + " " + categoryGlyph(type[i]);
			}
		emit("-> strace listened to everything: " + all + ".", ST_BRIGHT);
	} else if (b.revealed && !was && !s.match) {
		emit("-> that leaves one. " + me + " is " + categoryTag(bd.category) + " " + categoryGlyph(bd.category) + ".",
		     ST_BRIGHT);
	}
	if (!s.effect) emit(std::string("   (") + toolCommand(tool) + " ran twice today: no side effect.)", ST_DIM);

	for (int i = 0; i < 2; ++i) {
		if (!open[i] || board.foe[i].work > 0) continue;
		progressBug(bonus ? enc_.bugCount : i, 0);
		emit(voiceOnFix(pd.voice), ST_DIM);
	}
	if (s.night) tellNight(s);

	if (bonus && b.fixed) {
		record_.bonusParts++;
		emit("BONUS DONE. Book the evaluation: 125/125.", ST_BRIGHT);
		if (!firstFree_ && remaining_.size() > 1) {
			firstFree_ = true;
			emit(std::string("   you have make -j now: your first day in every project is free."), ST_BRIGHT);
		}
	} else if (!bonus) {
		boardChanged();
		tellAboutHacks();
	}
	checkDeadline();
	warnIfLost();
}

void Game::tellNight(const Strike &s) {
	++enc_.night;
	emit("-- night --", ST_DIM);
	for (int i = 0; i < s.events; ++i) {
		const int bug = s.event[i].bug;
		const std::string me = "!! bug " + std::to_string(bug + 1), other = "bug " + std::to_string(2 - bug);
		switch (s.event[i].attack) {
			case ATTACK_GROW:   emit(me + " grew: 1 more work.", ST_ACCENT); break;
			case ATTACK_STEAL:  emit(me + " crashed your morning: one command less today.", ST_ACCENT); break;
			case ATTACK_SHIELD: emit(me + " put a shield on " + other + ".", ST_ACCENT); break;
			case ATTACK_UNDO:   emit(me + " undid 1 work on " + other + ".", ST_ACCENT); break;
			case ATTACK_NONE:   break;
		}
	}
}

// Time goes by with nobody at the keyboard.
void Game::spendIdle(int commands) {
	DuelBoard b = board();
	const Strike s = idle(b, commands, cfg_);
	spend(s.spent);
	record_.stolen += s.stolen;
	readBoard(b);
	if (s.night) tellNight(s);
}

// --- the best that can be done ---------------------------------------------------

// Every project in `mask`, in the best order.  `free` is whether make -j is
// there, `bonus` whether the line may stop for it.
int Game::line(const PlayerStats &st, unsigned mask, int upgradesLeft, bool free, bool bonus) const {
	int best = kNever;
	for (int p = 0; p < milestone1ProjectCount(); ++p) {
		if (!(mask >> p & 1)) continue;
		const int type[2] = {bugDef(drawn_[p][0]).category, bugDef(drawn_[p][1]).category};
		best = std::min(best, fastest(openingBoard(p, st, free), type, st.level, false, cfg_) +
		                      afterBoard(st, mask & ~(1u << p), upgradesLeft, free, bonus, p));
	}
	return best;
}

// The same from a cleared board of `project`: its bonus part, the skill, the rest.
int Game::afterBoard(const PlayerStats &st, unsigned rest, int upgradesLeft, bool free, bool bonus, int project) const {
	if (!rest) return 0;
	int best = kNever;
	for (int s = 0; upgradesLeft > 0 && s < CAT_COUNT; ++s) {
		if (st.level[s] >= cfg_.maxLevel) continue;
		PlayerStats next = st;
		next.level[s]++;
		best = std::min(best, line(next, rest, upgradesLeft - 1, free, bonus));
	}
	if (best == kNever) best = line(st, rest, upgradesLeft, free, bonus);
	if (bonus && !free) {
		const int type[2] = {bugDef(drawn_[project][cfg_.bugsPerBoard]).category, 0};
		best = std::min(best, fastest(bonusBoard(), type, st.level, false, cfg_) +
		                      afterBoard(st, rest, upgradesLeft, true, false, project));
	}
	return best;
}

int Game::commandsToWin() const {
	unsigned mask = 0;
	for (int p : remaining_) mask |= 1u << p;
	const int ups = upgradesLeft();
	const bool may = hasBonus();
	if (phase_ == PHASE_PROJECT_SELECT) return line(stats_, mask, ups, firstFree_, may);
	if (phase_ == PHASE_UPGRADE) return afterBoard(stats_, mask, ups, firstFree_, false, enc_.project);
	if (phase_ != PHASE_ENCOUNTER) return runOver() ? 0 : kNever;

	const unsigned rest = mask & ~(1u << enc_.project);
	const int stop = afterBoard(stats_, rest, ups, firstFree_, false, enc_.project);
	if (enc_.bonusOpen && (bonusDone() || firstFree_)) return stop;
	int type[2];
	types(type);
	const int here = fastest(board(), type, stats_.level, false, cfg_);
	if (enc_.bonusOpen) return std::min(stop, here + afterBoard(stats_, rest, ups, true, false, enc_.project));
	return here + afterBoard(stats_, rest, ups, firstFree_, may && !enc_.hackUsed, enc_.project);
}

// The least any project could still take, whatever is in it: worked out once a
// run, at the best skills and with a hack, so that it can only be too low.
void Game::computeLeast() {
	const int best[CAT_COUNT] = {2, 2, 2};
	for (int free = 0; free < 2; ++free) least_[free] = kNever;
	leastBonus_ = kNever;
	for (int k = 0; k < 9 * 25; ++k) {
		const int type[2] = {k % 3, k / 3 % 3};
		DuelBoard b;
		for (int i = 0; i < 2; ++i) {
			b.foe[i].work = cfg_.bugHealth;
			b.foe[i].mask = 1 << type[i];
			b.foe[i].attack = static_cast<Attack>(i ? k / 45 : k / 9 % 5);
		}
		for (int free = 0; free < 2; ++free) {
			b.free = free ? cfg_.bonusFreeCommands : 0;
			least_[free] = std::min(least_[free], fastest(b, type, best, cfg_.hacks, cfg_));
		}
		leastBonus_ = std::min(leastBonus_, fastest(bonusBoard(), type, best, false, cfg_));
	}
}

// Goes only by what is on the screen: the best case over every type each bug
// can still be, so being told "lost" gives nothing away.
int Game::minCommandsLeft() const {
	int untouched = static_cast<int>(remaining_.size()), now = 0, bonus = leastBonus_;
	bool first = true; // is a project without make -j still in front of the bonus?
	if (phase_ == PHASE_ENCOUNTER) {
		--untouched;
		first = false;
		const DuelBoard b = board();
		int least = kNever;
		for (int k = 0; k < 9; ++k) {
			const int type[2] = {k % 3, k / 3};
			if ((b.foe[0].work > 0 && !(b.foe[0].mask >> type[0] & 1)) ||
			    (b.foe[1].work > 0 && !(b.foe[1].mask >> type[1] & 1))) continue;
			least = std::min(least, fastest(b, type, stats_.level,
			                                cfg_.hacks && !enc_.hackUsed && !enc_.bonusOpen, cfg_));
		}
		if (enc_.bonusOpen) bonus = least; else now = least;
	}
	if (firstFree_ || !hasBonus()) return now + untouched * least_[firstFree_ ? 1 : 0];
	const int earn = first && untouched ? least_[0] + bonus + (untouched - 1) * least_[1]
	                                    : bonus + untouched * least_[1];
	return now + std::min(untouched * least_[0], untouched ? earn : 0);
}

} // namespace codam
