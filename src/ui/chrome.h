#pragma once

// ============================================================================
//  The desktop around the programs: icons, windows, taskbar.
// ============================================================================

#include "ui.h"

namespace codam {

struct AppInfo { App app; const char *key, *name; int icon; };

// Keys are chosen to stay clear of the game's own (1 2 3 v g s e r Enter).
static const AppInfo kApps[] = {
	{APP_INTRA,      "p", "intra",    0x25A0},
	{APP_TERMINAL,   "t", "terminal", 0x25B6},
	{APP_MAIL,       "i", "mail",     0x25A3},
	{APP_EVALUATION, "y", "evaluate", 0x25C6},
	{APP_SKILLS,     "k", "skills",   0x25B2},
	{APP_RECORDS,    "l", "records",  0x25A0},
	{APP_SETTINGS,   "o", "settings", 0x25C9},
	{APP_README,     "h", "readme",   0x25A3},
};
static const int APP_TOTAL = 8;

static const int ICONW = 11; // the icon column on a wide screen
// Taller under a thumb than under a mouse.
inline int barHeight(const Ui &ui) { return ui.narrow() ? 3 : 1; }

// The program the run itself is in: it is what shows when nothing is opened.
inline App phaseApp(Phase p) {
	switch (p) {
		case PHASE_MILESTONE_START: return APP_MAIL;
		case PHASE_PROJECT_SELECT:  return APP_INTRA;
		case PHASE_ENCOUNTER:       return APP_TERMINAL;
		case PHASE_UPGRADE:         return APP_SKILLS;
		case PHASE_RUN_SUMMARY:     return APP_RECORDS;
		default:                    return APP_NONE;
	}
}

inline bool hasDesktop(Phase p) {
	return p != PHASE_LOGIN && p != PHASE_BOOT && p != PHASE_BLACKHOLE;
}

// Where a program window may draw.
inline Rect windowRect(const Ui &ui) {
	const int x = ui.narrow() ? 0 : ICONW;
	return Rect{x, 0, ui.grid.cols() - x, ui.grid.rows() - barHeight(ui)};
}

// A window with a filled title bar.  Returns the area inside it.
inline Rect window(Ui &ui, const Rect &r, const std::string &title,
                   const std::string &tag = "", CellStyle tagStyle = CS_BAR) {
	CellGrid &gr = ui.grid;
	gr.fill(r.x, r.y, r.w, r.h, ' ', CS_NORMAL);
	gr.fill(r.x, r.y, r.w, 1, ' ', CS_BAR);
	gr.textClipped(r.x + 1, r.y, r.w - 2, title, CS_BAR);
	if (!tag.empty()) {
		const int tw = CellGrid::visualWidth(tag);
		gr.text(r.x + r.w - 1 - tw, r.y, tag, tagStyle);
	}
	if (ui.narrow()) return Rect{r.x + 1, r.y + 1, r.w - 2, r.h - 1};
	gr.vline(r.x, r.y + 1, r.h - 2, GL_V, CS_GHOST);
	gr.vline(r.x + r.w - 1, r.y + 1, r.h - 2, GL_V, CS_GHOST);
	gr.hline(r.x + 1, r.y + r.h - 1, r.w - 2, GL_H, CS_GHOST);
	gr.put(r.x, r.y + r.h - 1, GL_BL, CS_GHOST);
	gr.put(r.x + r.w - 1, r.y + r.h - 1, GL_BR, CS_GHOST);
	return Rect{r.x + 2, r.y + 1, r.w - 4, r.h - 2};
}

inline void drawIcons(Ui &ui) {
	CellGrid &gr = ui.grid;
	const App front = ui.app != APP_NONE ? ui.app : phaseApp(ui.game.phase());
	const int step = std::min(4, (gr.rows() - barHeight(ui)) / APP_TOTAL);
	for (int i = 0; i < APP_TOTAL; ++i) {
		const AppInfo &a = kApps[i];
		const int y = i * step;
		const bool on = a.app == front;
		const CellStyle st = on ? CS_INVERT : CS_NORMAL;
		if (on) gr.fill(0, y, ICONW - 1, std::min(step, 3), ' ', CS_INVERT);
		gr.put(4, y, a.icon, on ? CS_INVERT : CS_BRIGHT);
		const int len = CellGrid::visualWidth(a.name);
		gr.text((ICONW - 1 - len) / 2, y + 1, upper(a.name), st);
		if (step >= 3) gr.text(3, y + 2, std::string("(") + a.key + ")", on ? CS_INVERT : CS_NORMAL);
		ui.hit(0, y, ICONW - 1, std::min(step, 3), a.key);
	}
}

// Taskbar: what is running, the programs that must stay reachable, and mute.
inline void drawTaskbar(Ui &ui) {
	CellGrid &gr = ui.grid;
	const int bh = barHeight(ui), y = gr.rows() - bh, cols = gr.cols();
	gr.fill(0, y, cols, bh, ' ', CS_BAR);
	const std::string mute = ui.set.muted ? "sound off" : "sound on";
	if (ui.narrow()) {
		static const struct { const char *key; const char *name; App app; } kBar[] = {
			{"i", "mail", APP_MAIL}, {"l", "log", APP_RECORDS},
			{"h", "help", APP_README}, {"o", "set", APP_SETTINGS},
		};
		const int w = cols / 5;
		for (int i = 0; i < 4; ++i) {
			const bool on = ui.app == kBar[i].app;
			if (on) gr.fill(i * w, y, w, bh, ' ', CS_INVERT);
			const int len = CellGrid::visualWidth(kBar[i].name);
			gr.text(i * w + (w - len) / 2, y + 1, kBar[i].name, on ? CS_INVERT : CS_BAR);
			ui.hit(i * w, y, w, bh, kBar[i].key);
		}
		const char *m = ui.set.muted ? "mute" : "snd";
		gr.text(4 * w + (cols - 4 * w - CellGrid::visualWidth(m)) / 2, y + 1, m, CS_BAR);
		ui.hit(4 * w, y, cols - 4 * w, bh, "n");
		return;
	}
	gr.textClipped(1, y, ICONW + 2, ui.loginBuf + "@codam", CS_BAR);
	gr.textClipped(ICONW + 14, y, cols - ICONW - 31,
	               ui.app != APP_NONE ? "[esc] close window"
	                                  : "[h] help   [o] settings   [m] motion",
	               CS_BAR);
	const std::string label = "[n] " + mute;
	gr.text(cols - 1 - CellGrid::visualWidth(label), y, label, CS_BAR);
	ui.hit(cols - 16, y, 16, bh, "n");
}

} // namespace codam
