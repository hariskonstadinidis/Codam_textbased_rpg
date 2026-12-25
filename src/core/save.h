#pragma once

#include <string>

#include "types.h"

namespace codam {

// What a login keeps between runs: its record, so the game can say
// "Runs: 7. Blackholed: 6." and mean it, and the Eval Points and gear that make
// later runs easier.
struct SaveRecord {
	int  runs        = 0;
	int  clears      = 0;
	int  blackholed  = 0;
	int  bestScore   = 0;   // lowest finishing day; 0 = never finished
	int  bestGrade   = 0;
	bool cheatSeen   = false;
	int  evalPoints    = 0;  // to spend
	int  totalEpEarned = 0;
	uint32_t gearOwned    = 0; // bits, by EquipmentId
	uint32_t gearEquipped = 0;
	std::string lastLogin;  // free text, shown back as "Last login: ..."
};

// Codam students will type `../` at a login prompt on purpose. (spec 7)
std::string sanitiseUser(const std::string &raw);

// What this run changed, compared with the record as it stood before it.
struct RunOutcome {
	int  previousBest      = 0;     // best finishing day before this run; 0 = none
	int  previousBestGrade = 0;
	bool beatBest          = false; // cleared, and strictly sooner than previousBest
	bool firstClear        = false;
};

// `out` is reset first, so a login with no record never inherits another's.
// On the web the record lives in localStorage; natively in ./saves/.
// `game` keeps the records of a separate version apart (kNewCombat, kDaily).
static const char *const kDaily = "daily-";
static const char *const kNewCombat = "new-combat-"; // no user name can hold a '-'
bool loadSave(const std::string &user, SaveRecord &out, const std::string &game = "");
bool storeSave(const std::string &user, const SaveRecord &rec, const std::string &game = "");
RunOutcome applyRun(SaveRecord &rec, const RunRecord &run);

// --- gear ---
Loadout loadoutOf(const SaveRecord &rec);          // what is equipped and owned
bool ownsEquipment(const SaveRecord &rec, int eq);
bool buyEquipment(SaveRecord &rec, int eq);        // and puts it on; false if it cannot be bought
bool toggleEquipment(SaveRecord &rec, int eq);     // on or off; false if it is not owned
bool canAffordAnyEquipment(const SaveRecord &rec); // something not owned yet

// A seed for a new session.  Fits 32 bits, so it survives a trip through a
// JavaScript number.  Not for use when the player asked for --seed.
uint64_t freshSeed();

} // namespace codam
