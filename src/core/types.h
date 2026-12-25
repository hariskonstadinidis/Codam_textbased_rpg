#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "tunables.h"

namespace codam {

// ============================================================================
//  Flat structs, no inheritance, no templates.  (spec 10)
// ============================================================================

enum Category { CAT_MEM = 0, CAT_RUN = 1, CAT_SYS = 2, CAT_COUNT = 3 };

// Tools map one-to-one onto categories.  Kept as its own name because the
// player thinks in commands, not in categories.
enum Tool { TOOL_VALGRIND = 0, TOOL_GDB = 1, TOOL_STRACE = 2, TOOL_COUNT = 3 };

inline Category toolCategory(int tool) { return static_cast<Category>(tool); }

const char *categoryTag(int c);    // "[MEM]"
const char *categoryGlyph(int c);  // a distinct shape, so colour is never alone
const char *categoryName(int c);   // "Memory"
const char *toolCommand(int t);    // "valgrind"
const char *toolLabel(int t);      // "Check memory"
const char *toolTooltip(int t);    // one plain-language line for a non-programmer

// --- Content -----------------------------------------------------------------

// A project's output style is its character.  (spec 6)
enum Voice { VOICE_LIBFT, VOICE_GNL, VOICE_PRINTF, VOICE_B2BR };

// How much the symptom line gives away, and to whom.  This is the entire
// mechanism behind "knowledge saves days; it is never required" (spec 5) and
// behind "the floor must not be memorizable" (spec 8).
enum Readability {
	// The symptom names its domain in everyday words, using the same
	// vocabulary as the command button.  Anyone who can read English maps it.
	READ_PLAIN,
	// A programmer recognises it on sight; everyone else has to test for it.
	// This is where the soft advantage lives, and the only place it lives.
	READ_TECHNICAL,
	// Honestly consistent with two categories.  Even a good programmer is
	// down to a coin flip, or a day spent proving it.
	READ_AMBIGUOUS
};

struct BugDefinition {
	const char *id;
	Category    category;
	Readability readability;
	// For READ_AMBIGUOUS: the other category the symptom genuinely fits.
	// Equal to category otherwise.
	Category    decoy;
	// A bug that gets worse if you leave it: at the end of any turn you spend
	// elsewhere, it needs one more unit of progress.  This is the telegraph
	// from spec 4, and it is the only thing that makes the order you fix bugs
	// in matter at all -- see TUNING.md, iteration 3.
	bool        escalates;
	const char *symptom;   // one visible line, plain language
	const char *onHit;     // authentic output when the right tool lands
	const char *onFix;     // the line printed when it dies
	// How many units of progress this bug takes to fix, before escalation.
	// 0 means "use the milestone default" -- most bugs do.  A few are authored
	// slower to grind through, independent of whether they also escalate, so
	// two co-present bugs are not always interchangeable: one can be a race
	// (escalates, cheap once found) and the other a slog (static, expensive).
	// See GAME_DESIGN_AUDIT.md, trait 1.
	int         baseNeed = 0;
	// How much worse this bug gets, per turn spent elsewhere, if it escalates.
	// 0 means "use the milestone default" (Config::escalationRate).  A bug
	// that escalates fast maxes out in one turn of neglect; one that
	// escalates at the default rate gives more slack.  Meaningless if
	// `escalates` is false.  A second, independent shape of "how this threat
	// gets worse," alongside baseNeed -- see GAME_DESIGN_AUDIT.md, trait 1.
	int         escalationRate = 0;
};

// How a bug behaves this run, as opposed to what it is.  The need and spread
// written on a project's bugs are a deck: every run deals them out again, so
// the labels on the screen say nothing about the category.  (They used to: a
// player who learned them won 99.5% of runs.  TUNING.md, iteration 13.)
enum Link { LINK_NONE, LINK_HIDES, LINK_HELPS };

// What an unfixed bug does every night (new combat only).
enum Attack { ATTACK_NONE, ATTACK_GROW, ATTACK_STEAL, ATTACK_SHIELD, ATTACK_UNDO };

struct BugTraits {
	int  need = 2; // progress to fix it, before it spreads
	int  rate = 0; // how much worse per turn spent elsewhere; 0 = never spreads
	Link link = LINK_NONE; // what it does to the other bugs of its project
	Attack attack = ATTACK_NONE;
};

inline BugTraits writtenTraits(const Config &cfg, const BugDefinition &bd) {
	BugTraits t;
	t.need = (bd.baseNeed > 0 ? bd.baseNeed : cfg.progressToFix) + cfg.extraHealth;
	if (bd.escalates) t.rate = bd.escalationRate > 0 ? bd.escalationRate : cfg.escalationRate;
	return t;
}

struct ProjectDefinition {
	const char *id;
	const char *name;
	const char *tagline;
	Voice       voice;
	const int  *bugPool;
	int         bugPoolSize;
	bool        toolDisabled[TOOL_COUNT]; // Born2beroot has no code to debug
	const char *evalPass;
	const char *evalFullClear;
	const char *evalFail;
};

struct ToolDefinition {
	const char *command;
	const char *label;
	const char *tooltip;
};

// --- Gear --------------------------------------------------------------------

// Bought with Eval Points and kept between runs.  The order is the bit order in
// save files: only ever add at the end.
enum EquipmentId { EQ_COFFEE, EQ_DUCK, EQ_HEADPHONES, EQ_ZSHRC, EQ_MONITOR, EQ_SANITIZER, EQ_COUNT };

struct EquipmentDefinition {
	EquipmentId id;
	const char *slot;
	const char *name;
	const char *shortName; // where a phone has no room for the name
	int         cost;
	const char *effect;
	const char *brief;     // the effect in 25 characters
	const char *flavor;
};

struct Loadout {
	static const uint32_t ALL = (1u << EQ_COUNT) - 1;
	uint32_t mask;
	explicit Loadout(uint32_t m = 0) : mask(m & ALL) {}
	bool has(int eq) const { return eq >= 0 && eq < EQ_COUNT && ((mask >> eq) & 1u); }
	int  count() const { int n = 0; for (int i = 0; i < EQ_COUNT; ++i) n += has(i); return n; }
};

// --- Runtime state -----------------------------------------------------------

struct BugState {
	int  def       = 0;      // index into the bug table
	BugTraits traits;        // dealt at the start of the run
	int  progress  = 0;
	int  extra     = 0;      // extra progress this bug has grown to need
	int  misread   = 0;      // and what wrong calls added (daily rules)
	bool hit       = false;  // a command has worked on it (daily rules)
	bool fixed     = false;
	bool hacked    = false;  // fixed, but only as far as nobody reads the code
	bool revealed  = false;  // player knows the category for certain
	bool ruledOut[CAT_COUNT] = {false, false, false};
	int  shield    = 0;      // new combat: soaks up work
	bool pinned    = false;  // new combat: does nothing tonight
};

struct EncounterState {
	int      project       = -1;
	BugState bugs[4];        // the bonus bug, once it is open, is bugs[bugCount]
	bool     bonusOpen     = false;
	bool     hackUsed      = false; // one per project; it gives up the bonus
	bool     startedFree   = false; // make -j paid for the first command
	int      bugCount      = 0;
	int      lastTool      = -1;  // new combat: used today, its side effect is gone
	int      used          = 0;   // new combat: commands gone from today
	int      night         = 0;   // new combat: nights spent here
	int      commandsRun   = 0;   // zero when EVALUATE is pressed => the -42 gag
	int      wrongCommands = 0;   // zero at pass => 125/125
	int      daysSpent     = 0;
	int      startDay      = 0;
	bool     freeMissUsed  = false; // Second Monitor: spent in this project
	bool     passed        = false;
	int      grade         = 0;
	bool     cheated       = false;
};

struct PlayerStats {
	int level[CAT_COUNT] = {1, 1, 1};
};

// What a run looks like once it is over -- also what the save file records.
struct RunRecord {
	bool        cleared      = false;
	bool        blackholed   = false;
	int         days         = 0;
	int         perfectDays  = 0;
	int         bestGrade    = 0;
	bool        cheatSeen    = false;
	int         daysPerProject[8]     = {0};
	int         perfectPerProject[8]  = {0};
	int         gradePerProject[8]    = {0};
	int         projectOrder[8]       = {0};
	// The worst any bug on this project's board ever spread to before being
	// fixed (0 if nothing escalating was ever left alone).  Lets the summary
	// show a close call as a close call, not just a slower time -- see
	// GAME_DESIGN_AUDIT.md, trait 3.
	int         maxExtraPerProject[8] = {0};
	int         projectsDone          = 0;
	// Where the days went; together they are `days`.
	int         daysFixing  = 0;     // the command found its bug
	int         daysRuling  = 0;     // the command only ruled something out
	int         daysFailed  = 0;     // evaluations booked too early
	int         stolen      = 0;     // new combat: commands taken by attacks
	int         spreadWork  = 0;     // extra work from bugs left to spread
	int         bonusParts  = 0;
	int         calls       = 0;     // daily rules: types called, and called right
	int         callsRight  = 0;
	int         hacks       = 0;
	int         hacksCaught = 0;
	int         bugsFixed   = 0;     // for real, the bonus part's too
	int         epEarned    = 0;     // set when the run ends
	bool        gaveUp      = false; // ended by the player once it was lost
};

enum Phase {
	PHASE_LOGIN,
	PHASE_BOOT,
	PHASE_MILESTONE_START,
	PHASE_PROJECT_SELECT,
	PHASE_ENCOUNTER,
	PHASE_UPGRADE,
	PHASE_RUN_SUMMARY,
	PHASE_BLACKHOLE
};

enum Style { ST_DIM = 0, ST_NORMAL = 1, ST_BRIGHT = 2, ST_ACCENT = 3 };

struct LogLine {
	std::string text;
	Style       style = ST_NORMAL;
};

// --- Actions -----------------------------------------------------------------

enum ActionKind {
	ACT_SELECT_PROJECT,
	ACT_COMMAND,     // tool + bug
	ACT_EVALUATE,
	ACT_UPGRADE,     // skill
	ACT_GIVE_UP,     // only once the run is lost
	ACT_HACK         // bug; only with one progress to go
};

struct Action {
	ActionKind kind  = ACT_EVALUATE;
	int        tool  = 0;
	int        bug   = 0;
	int        project = 0;
	int        skill = 0;
	bool       call  = false; // ACT_COMMAND: sure that this is the one
};

} // namespace codam
