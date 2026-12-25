#include "save.h"
#include "content.h"

#include "rng.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <random>
#include <sys/stat.h>
#include <sys/types.h>

#if defined(PLATFORM_WEB)
#include <emscripten/em_js.h>

// The page's filesystem is in memory and dies with the tab, so records go to
// localStorage.  It can be missing or throw (private mode, blocked storage);
// then the in-memory file still carries the record for this session.
EM_JS_DEPS(codam_save, "$UTF8ToString,$stringToUTF8");
EM_JS(int, codamStorageGet, (const char *key, char *out, int cap), {
	try {
		var v = localStorage.getItem(UTF8ToString(key));
		if (v === null) return 0;
		stringToUTF8(v, out, cap);
		return 1;
	} catch (e) { return 0; }
});
EM_JS(void, codamStorageSet, (const char *key, const char *value), {
	try { localStorage.setItem(UTF8ToString(key), UTF8ToString(value)); } catch (e) {}
});
#endif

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

static std::string pathFor(const std::string &user, const std::string &game) {
	return std::string(kSaveDir) + "/" + game + sanitiseUser(user) + ".sav";
}

#if defined(PLATFORM_WEB)
static std::string storageKey(const std::string &user, const std::string &game) {
	return "codam.save." + game + sanitiseUser(user);
}
#endif

// The whole record as "key=value" lines; empty if there is none.
static std::string readRecord(const std::string &user, const std::string &game) {
#if defined(PLATFORM_WEB)
	char stored[1024];
	if (codamStorageGet(storageKey(user, game).c_str(), stored, sizeof(stored))) return stored;
#endif
	std::string text;
	FILE *f = std::fopen(pathFor(user, game).c_str(), "r");
	if (!f) return text;
	char buf[512];
	size_t n;
	while (text.size() < 4096 && (n = std::fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
	std::fclose(f);
	return text;
}

bool loadSave(const std::string &user, SaveRecord &out, const std::string &game) {
	out = SaveRecord();
	const std::string text = readRecord(user, game);
	if (text.empty()) return false;
	for (size_t at = 0; at < text.size();) {
		size_t end = text.find('\n', at);
		if (end == std::string::npos) end = text.size();
		std::string line = text.substr(at, end - at);
		at = end + 1;
		if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
		const size_t eq = line.find('=');
		if (eq == std::string::npos) continue;
		const std::string key = line.substr(0, eq);
		const char *val = line.c_str() + eq + 1;
		if      (key == "runs")       out.runs       = std::atoi(val);
		else if (key == "clears")     out.clears     = std::atoi(val);
		else if (key == "blackholed") out.blackholed = std::atoi(val);
		else if (key == "best_score") out.bestScore  = std::atoi(val);
		else if (key == "best_grade") out.bestGrade  = std::atoi(val);
		else if (key == "cheat_seen") out.cheatSeen  = std::atoi(val) != 0;
		else if (key == "eval_points")   out.evalPoints    = std::max(0, std::atoi(val));
		else if (key == "ep_earned")     out.totalEpEarned = std::max(0, std::atoi(val));
		else if (key == "gear_owned")    out.gearOwned     = static_cast<uint32_t>(std::atoi(val)) & Loadout::ALL;
		else if (key == "gear_equipped") out.gearEquipped  = static_cast<uint32_t>(std::atoi(val)) & Loadout::ALL;
		else if (key == "last_login") out.lastLogin  = std::string(val).substr(0, 63);
	}
	out.gearEquipped &= out.gearOwned;
	return true;
}

bool storeSave(const std::string &user, const SaveRecord &rec, const std::string &game) {
	char text[512];
	std::snprintf(text, sizeof(text),
	              "runs=%d\nclears=%d\nblackholed=%d\nbest_score=%d\n"
	              "best_grade=%d\ncheat_seen=%d\neval_points=%d\nep_earned=%d\n"
	              "gear_owned=%u\ngear_equipped=%u\nlast_login=%.63s\n",
	              rec.runs, rec.clears, rec.blackholed, rec.bestScore,
	              rec.bestGrade, rec.cheatSeen ? 1 : 0, rec.evalPoints, rec.totalEpEarned,
	              rec.gearOwned, rec.gearEquipped, rec.lastLogin.c_str());
#if defined(PLATFORM_WEB)
	codamStorageSet(storageKey(user, game).c_str(), text);
#endif
	::mkdir(kSaveDir, 0755);
	FILE *f = std::fopen(pathFor(user, game).c_str(), "w");
	if (!f) return false;
	std::fputs(text, f);
	std::fclose(f);
	return true;
}

RunOutcome applyRun(SaveRecord &rec, const RunRecord &run) {
	RunOutcome o;
	o.previousBest      = rec.bestScore;
	o.previousBestGrade = rec.bestGrade;
	o.beatBest   = run.cleared && rec.bestScore > 0 && run.days < rec.bestScore;
	o.firstClear = run.cleared && rec.bestScore == 0;
	rec.runs++;
	if (run.cleared) {
		rec.clears++;
		if (rec.bestScore == 0 || run.days < rec.bestScore) rec.bestScore = run.days;
	}
	if (run.blackholed) rec.blackholed++;
	if (run.bestGrade > rec.bestGrade) rec.bestGrade = run.bestGrade;
	if (run.cheatSeen) rec.cheatSeen = true;
	rec.evalPoints    += run.epEarned;
	rec.totalEpEarned += run.epEarned;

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
	return o;
}

Loadout loadoutOf(const SaveRecord &rec) { return Loadout(rec.gearOwned & rec.gearEquipped); }

bool ownsEquipment(const SaveRecord &rec, int eq) { return Loadout(rec.gearOwned).has(eq); }

bool buyEquipment(SaveRecord &rec, int eq) {
	if (eq < 0 || eq >= EQ_COUNT || ownsEquipment(rec, eq)) return false;
	if (rec.evalPoints < equipmentDef(eq).cost) return false;
	rec.evalPoints   -= equipmentDef(eq).cost;
	rec.gearOwned    |= 1u << eq;
	rec.gearEquipped |= 1u << eq;
	return true;
}

bool toggleEquipment(SaveRecord &rec, int eq) {
	if (!ownsEquipment(rec, eq)) return false;
	rec.gearEquipped ^= 1u << eq;
	return true;
}

bool canAffordAnyEquipment(const SaveRecord &rec) {
	for (int i = 0; i < EQ_COUNT; ++i)
		if (!ownsEquipment(rec, i) && rec.evalPoints >= equipmentDef(i).cost) return true;
	return false;
}

uint64_t freshSeed() {
	std::random_device rd;
	const uint64_t now = static_cast<uint64_t>(
		std::chrono::high_resolution_clock::now().time_since_epoch().count());
	return mixSeed(rd(), now) & 0xFFFFFFFFu;
}

} // namespace codam
