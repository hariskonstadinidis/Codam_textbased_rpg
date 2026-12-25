#pragma once

// ============================================================================
//  Sound and screen preferences.  Kept apart from the run record: in the
//  browser's local storage on the web, in saves/settings.cfg natively.
// ============================================================================

#include <cstdio>
#include <cstring>
#include <sys/stat.h>

#if defined(PLATFORM_WEB)
#include <emscripten/emscripten.h>
#endif

namespace codam {

struct Settings {
	bool muted         = false;
	int  typingVolume  = 3; // 0..4
	int  uiVolume      = 3; // 0..4
	bool scanlines     = true;
	bool glow          = true;
	bool reducedMotion = false;
	bool daily         = false; // the daily rules, from the next run on

	int pack() const {
		return (muted ? 1 : 0) | typingVolume << 1 | uiVolume << 4 |
		       (scanlines ? 1 : 0) << 7 | (glow ? 1 : 0) << 8 |
		       (reducedMotion ? 1 : 0) << 9 | (daily ? 1 : 0) << 10;
	}
	void unpack(int v) {
		if (v < 0) return;
		muted = v & 1;
		typingVolume = (v >> 1) & 7; if (typingVolume > 4) typingVolume = 4;
		uiVolume     = (v >> 4) & 7; if (uiVolume > 4) uiVolume = 4;
		scanlines     = v >> 7 & 1;
		glow          = v >> 8 & 1;
		reducedMotion = v >> 9 & 1;
		daily         = v >> 10 & 1;
	}

	void load() {
		int v = -1;
#if defined(PLATFORM_WEB)
		v = EM_ASM_INT({
			try { var s = localStorage.getItem('codam.settings'); return s === null ? -1 : (s | 0); }
			catch (e) { return -1; }
		});
#else
		if (FILE *f = std::fopen("saves/settings.cfg", "r")) {
			if (std::fscanf(f, "%d", &v) != 1) v = -1;
			std::fclose(f);
		}
#endif
		unpack(v);
	}

	void store() const {
#if defined(PLATFORM_WEB)
		EM_ASM({ try { localStorage.setItem('codam.settings', $0); } catch (e) {} }, pack());
#else
		::mkdir("saves", 0755);
		if (FILE *f = std::fopen("saves/settings.cfg", "w")) {
			std::fprintf(f, "%d\n", pack());
			std::fclose(f);
		}
#endif
	}
};

} // namespace codam
