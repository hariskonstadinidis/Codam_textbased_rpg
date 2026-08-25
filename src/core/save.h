#pragma once

#include <string>

#include "types.h"

namespace codam {

// A record, not progress. (spec 7)  Nothing in here may make the next run
// easier -- the roguelite stays pure.  It exists so the game can say
// "Runs: 7. Blackholed: 6." and mean it.
struct SaveRecord {
	int  runs        = 0;
	int  clears      = 0;
	int  blackholed  = 0;
	int  bestScore   = 0;   // lowest finishing day; 0 = never finished
	int  bestGrade   = 0;
	bool cheatSeen   = false;
	std::string lastLogin;  // free text, shown back as "Last login: ..."
};

// Codam students will type `../` at a login prompt on purpose. (spec 7)
std::string sanitiseUser(const std::string &raw);

bool loadSave(const std::string &user, SaveRecord &out);
bool storeSave(const std::string &user, const SaveRecord &rec);
void applyRun(SaveRecord &rec, const RunRecord &run);

} // namespace codam
