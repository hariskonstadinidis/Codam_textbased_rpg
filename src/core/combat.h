#pragma once

#include <cstdint>

#include "types.h"

namespace codam {

// ============================================================================
//  The new combat: the rules of one board, and nothing else.
//  Two commands a day.  Every bug says what it will do tonight.  The right
//  command does work on a bug; every command also has a side effect, once a day.
//  The game, the solver in sim/ and the proof in tests/ all call strike().
//  Used only when Config::newCombat is on.
// ============================================================================

struct Foe {
	int work   = 0;  // left to do; 0 is fixed
	int shield = 0;
	int extra  = 0;  // how much it has grown
	int mask   = 7;  // the types it can still be, one bit each
	Attack attack = ATTACK_NONE;
	bool pinned   = false;
};

// A board always opens in the morning, with both commands to go.
struct DuelBoard {
	Foe foe[2];
	int used = 0;     // commands gone from today
	int last = -1;    // the last command used today
	int free = 0;     // commands still off the clock (make -j); the day goes by all the same
	bool done() const { return foe[0].work <= 0 && foe[1].work <= 0; }
	uint64_t key() const;
};

enum Flush { FLUSH_NONE, FLUSH_SHIELD, FLUSH_GROWTH };

struct NightEvent { int bug; Attack attack; };

// What a strike did, so that the game can say it.
struct Strike {
	int  spent     = 0;     // commands off the clock, a stolen one included
	bool match     = false;
	int  damage    = 0;     // work done on the target
	int  blocked   = 0;     // taken by its shield
	bool effect    = false; // the side effect was still to be had today
	Flush flush[2] = {FLUSH_NONE, FLUSH_NONE}; // valgrind: on the target, and skilled on the other
	bool pin       = false; // gdb
	bool pinOther  = false; // gdb, skilled
	bool named     = false; // strace told every type
	int  splash    = 0;     // strace: work done on the other bug
	int  soaked    = 0;     // and what its shield took of that
	bool night     = false;
	int  stolen    = 0;
	int  events    = 0;
	NightEvent event[2] = {{0, ATTACK_NONE}, {0, ATTACK_NONE}};
};

inline bool known(int mask) { return (mask & (mask - 1)) == 0; }

// Runs `tool` at `bug`.  `type` is what the two bugs really are.
Strike strike(DuelBoard &b, int bug, int tool, const int type[2], const int level[CAT_COUNT], const Config &cfg);

// `commands` go by with nobody at the keyboard (a failed evaluation).
Strike idle(DuelBoard &b, int commands, const Config &cfg);

// Fewest commands to clear the board for someone who knows the types.
// `hack` allows one dirty hack, taken to get through.
static const int kNever = 1000;
int fastest(const DuelBoard &b, const int type[2], const int level[CAT_COUNT], bool hack, const Config &cfg);

} // namespace codam
