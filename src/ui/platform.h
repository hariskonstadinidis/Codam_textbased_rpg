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
	                : c == 8 ? std::string("Back")
	                : c == 17 ? std::string("Left") : c == 18 ? std::string("Up")
	                : c == 19 ? std::string("Right") : c == 20 ? std::string("Down")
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

// The room the machine on the page leaves for the screen, in CSS pixels, and
// the pixel ratio.
static bool platformViewport(int &w, int &h, float &dpr) {
	w = EM_ASM_INT({ return window.codamRoom()[0]; });
	h = EM_ASM_INT({ return window.codamRoom()[1]; });
	dpr = EM_ASM_INT({ return Math.round((window.devicePixelRatio || 1) * 100); }) / 100.0f;
	return w > 0 && h > 0;
}

static bool platformDesktop() {
	return EM_ASM_INT({ return window.codamRoom()[2]; }) != 0;
}

// Shows the canvas at one device pixel per canvas pixel.
static void platformCanvasSize(float w, float h) {
	EM_ASM({
		var c = document.getElementById('canvas');
		c.style.width = $0 + 'px';
		c.style.height = $1 + 'px';
	}, static_cast<double>(w), static_cast<double>(h));
}

static bool platformCanFull() { return EM_ASM_INT({ return window.codamFull.can() ? 1 : 0; }) != 0; }
static bool platformFull()    { return EM_ASM_INT({ return window.codamFull.on() ? 1 : 0; }) != 0; }
static void platformSetFull(bool on) { EM_ASM({ window.codamFull.set(!!$0); }, on ? 1 : 0); }

static void platformPublish(const char *phase, uint64_t seed, int runs, int day, int volume, int typing, const char *boost,
                            const std::vector<Target> &targets, int cols, int rows) {
	char buf[200];
	std::snprintf(buf, sizeof(buf),
	              "{\"phase\":\"%s\",\"seed\":%llu,\"runs\":%d,\"day\":%d,\"volume\":%d,\"typing\":%d,\"boost\":\"%s\","
	              "\"cols\":%d,\"rows\":%d,\"targets\":[",
	              phase, static_cast<unsigned long long>(seed), runs, day, volume, typing, boost, cols, rows);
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
static bool gSized = false; // has the window ever been full screen?
static bool platformCanFull() { return true; }
static bool platformFull()    { return IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE); }
static void platformSetFull(bool on) {
	if (on == platformFull()) return;
	gSized = true;
	ToggleBorderlessWindowed();
}
// Full screen: the largest 93 x 25 grid that fits, in the drawing's 12 x 20.4
// proportions.  Otherwise the plain window.
static bool platformViewport(int &w, int &h, float &dpr) {
	if (!gSized) return false;
	dpr = 1.0f;
	w = 93 * 11;
	h = 25 * 22;
	if (platformFull()) {
		const float k = std::min(GetScreenWidth() / 1116.0f, GetScreenHeight() / 510.0f);
		w = 93 * std::max(1, static_cast<int>(12 * k));
		h = 25 * std::max(2, static_cast<int>(20.4f * k));
	}
	return true;
}
static void platformCanvasSize(float, float) {}
static bool platformDesktop() { return true; }
static void platformPublish(const char *, uint64_t, int, int, int, int, const char *,
                            const std::vector<Target> &, int, int) {}
#endif

} // namespace codam
