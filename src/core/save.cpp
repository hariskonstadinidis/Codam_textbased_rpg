#include "save.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <sys/stat.h>
#include <sys/types.h>

namespace codam {

static const char *kSaveDir = "saves";

// Keep only [A-Za-z0-9_].  Everything else is dropped rather than replaced, so
// "../../etc/passwd" becomes "etcpasswd" and stays inside the save directory.
std::string sanitiseUser(const std::string &raw) {
	std::string out;
	for (size_t i = 0; i < raw.size() && out.size() < 32; ++i) {
		const char c = raw[i];
		const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
		                (c >= '0' && c <= '9') || c == '_';
		if (ok) out.push_back(c);
	}
	if (out.empty()) out = "student";
	return out;
}

static std::string pathFor(const std::string &user) {
	return std::string(kSaveDir) + "/" + sanitiseUser(user) + ".sav";
}

bool loadSave(const std::string &user, SaveRecord &out) {
	FILE *f = std::fopen(pathFor(user).c_str(), "r");
	if (!f) return false;
	char key[128], val[256];
	char line[512];
	while (std::fgets(line, sizeof(line), f)) {
		char *eq = std::strchr(line, '=');
		if (!eq) continue;
		*eq = '\0';
		std::snprintf(key, sizeof(key), "%.100s", line);
		std::snprintf(val, sizeof(val), "%.200s", eq + 1);
		for (char *p = val; *p; ++p) if (*p == '\n' || *p == '\r') *p = '\0';
		if      (!std::strcmp(key, "runs"))       out.runs       = std::atoi(val);
		else if (!std::strcmp(key, "clears"))     out.clears     = std::atoi(val);
		else if (!std::strcmp(key, "blackholed")) out.blackholed = std::atoi(val);
		else if (!std::strcmp(key, "best_score")) out.bestScore  = std::atoi(val);
		else if (!std::strcmp(key, "best_grade")) out.bestGrade  = std::atoi(val);
		else if (!std::strcmp(key, "cheat_seen")) out.cheatSeen  = std::atoi(val) != 0;
		else if (!std::strcmp(key, "last_login")) out.lastLogin  = val;
	}
	std::fclose(f);
	return true;
}

bool storeSave(const std::string &user, const SaveRecord &rec) {
	::mkdir(kSaveDir, 0755);
	FILE *f = std::fopen(pathFor(user).c_str(), "w");
	if (!f) return false;
	std::fprintf(f, "runs=%d\n",       rec.runs);
	std::fprintf(f, "clears=%d\n",     rec.clears);
	std::fprintf(f, "blackholed=%d\n", rec.blackholed);
	std::fprintf(f, "best_score=%d\n", rec.bestScore);
	std::fprintf(f, "best_grade=%d\n", rec.bestGrade);
	std::fprintf(f, "cheat_seen=%d\n", rec.cheatSeen ? 1 : 0);
	std::fprintf(f, "last_login=%s\n", rec.lastLogin.c_str());
	std::fclose(f);
	return true;
}

void applyRun(SaveRecord &rec, const RunRecord &run) {
	rec.runs++;
	if (run.cleared) {
		rec.clears++;
		if (rec.bestScore == 0 || run.days < rec.bestScore) rec.bestScore = run.days;
	}
	if (run.blackholed) rec.blackholed++;
	if (run.bestGrade > rec.bestGrade) rec.bestGrade = run.bestGrade;
	if (run.cheatSeen) rec.cheatSeen = true;

	char buf[64];
	const std::time_t t = std::time(nullptr);
	std::tm tmv;
#ifdef _WIN32
	localtime_s(&tmv, &t);
#else
	localtime_r(&t, &tmv);
#endif
	std::strftime(buf, sizeof(buf), "%a %b %e %H:%M:%S", &tmv);
	rec.lastLogin = buf;
}

} // namespace codam
