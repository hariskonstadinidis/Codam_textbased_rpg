#pragma once

// ============================================================================
//  The little that differs between a window and a web page.
// ============================================================================

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#if defined(PLATFORM_WEB)
#include <emscripten/emscripten.h>
#endif

namespace codam {

// A clickable region in grid cells; `key` is the press it stands for.
struct Target {
	const char *key;
	int x, y, w, h;
};

#if defined(PLATFORM_WEB)
static const bool CAN_QUIT = false; // a page cannot close itself

// Clicks and taps arrive from the page's buttons (see web/shell.html).
static std::vector<std::string> gClicks;

extern "C" EMSCRIPTEN_KEEPALIVE void codam_click(int c) {
	gClicks.push_back(c == 10 ? std::string("Enter") : c == 27 ? std::string("Esc")
	                : c == 32 ? std::string("Space")
	                : std::string(1, static_cast<char>(c)));
}

static std::string platformPopClick() {
	if (gClicks.empty()) return std::string();
	const std::string out = gClicks.front();
	gClicks.erase(gClicks.begin());
	return out;
}

static bool platformReducedMotion() {
	return EM_ASM_INT({
		return window.matchMedia && matchMedia('(prefers-reduced-motion: reduce)').matches ? 1 : 0;
	}) != 0;
}

static void platformPublish(const char *phase, uint64_t seed, int runs, int day,
                            const std::vector<Target> &targets, int cols, int rows) {
	char buf[160];
	std::snprintf(buf, sizeof(buf),
	              "{\"phase\":\"%s\",\"seed\":%llu,\"runs\":%d,\"day\":%d,"
	              "\"cols\":%d,\"rows\":%d,\"targets\":[",
	              phase, static_cast<unsigned long long>(seed), runs, day, cols, rows);
	std::string json = buf;
	for (size_t i = 0; i < targets.size(); ++i) {
		const Target &t = targets[i];
		std::snprintf(buf, sizeof(buf), "%s[\"%s\",%d,%d,%d,%d]", i ? "," : "",
		              t.key, t.x, t.y, t.w, t.h);
		json += buf;
	}
	json += "]}";
	static std::string last;
	if (json == last) return;
	last = json;
	EM_ASM({ window.codamPublish(JSON.parse(UTF8ToString($0))); }, last.c_str());
}
#else
static const bool CAN_QUIT = true;
static std::string platformPopClick() { return std::string(); }
static bool platformReducedMotion() { return false; }
static void platformPublish(const char *, uint64_t, int, int,
                            const std::vector<Target> &, int, int) {}
#endif

} // namespace codam
