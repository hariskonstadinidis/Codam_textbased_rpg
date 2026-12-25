#pragma once

// ============================================================================
//  The desktop around the programs.  On a wide screen: a menu bar, an icon for
//  each program, one window, a status line.  On a phone: one program and a
//  taskbar.
// ============================================================================

#include "ui.h"

namespace codam {

struct AppInfo { App app; const char *key, *name; const Sprite *art; };

// The icons, two to a row.  Keys are chosen to stay clear of the game's own
// (1 2 3 v g s e r Enter).  Gear comes last: it is only there while the locker
// is open, and g is gdb once a project runs.
static const AppInfo kApps[] = {
	{APP_INTRA,    "p", "Projects", &kArtProjects},
	{APP_MAIL,     "i", "Mail",     &kArtLetter},
	{APP_TERMINAL, "t", "Terminal", &kArtTerminal},
	{APP_RECORDS,  "l", "Records",  &kArtRecords},
	{APP_SKILLS,   "k", "Skills",   &kArtSkills},
	{APP_SETTINGS, "o", "Settings", &kArtSettings},
	{APP_README,   "h", "Manual",   &kArtManual},
	{APP_LOCKER,   "g", "Gear",     &kArtGear},
};
static const int APP_ALL = 8;
inline int appTotal(const Ui &ui) { return ui.canGear() ? APP_ALL : APP_ALL - 1; }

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

inline App frontApp(const Ui &ui) {
	return ui.app != APP_NONE ? ui.app : phaseApp(ui.game.phase());
}

// What closing a window leaves: the program of the run if one is going on
// underneath, else the desktop.
inline App behind(const Ui &ui) {
	return !ui.narrow() && ui.game.phase() == PHASE_MILESTONE_START ? APP_DESK : APP_NONE;
}

inline bool hasDesktop(Phase p) {
	return p != PHASE_LOGIN && p != PHASE_BOOT && p != PHASE_BLACKHOLE;
}

// Where a program window may draw.
inline Rect windowRect(const Ui &ui) {
	if (ui.narrow()) return Rect{0, 0, ui.grid.cols(), ui.grid.rows() - 3};
	return Rect{18, 2, ui.grid.cols() - 19, 19};
}

// The project being debugged has the whole screen; anything else opened on top
// of it brings the desktop back.
inline bool fullScreen(const Ui &ui) {
	return !ui.narrow() && ui.game.phase() == PHASE_ENCOUNTER && ui.app == APP_NONE && !ui.menu;
}

// A window with its name in a filled title bar.  Returns the area inside it.
inline Rect window(Ui &ui, const Rect &r, const std::string &title,
                   const std::string &tag = "", CellStyle tagStyle = CS_BAR) {
	CellGrid &gr = ui.grid;
	gr.fill(r.x, r.y, r.w, r.h, ' ', CS_NORMAL);
	const int tw = CellGrid::visualWidth(tag);
	if (ui.narrow()) {
		gr.fill(r.x, r.y, r.w, 1, ' ', CS_BAR);
		gr.textClipped(r.x + 1, r.y, r.w - 2, title, CS_BAR);
		if (!tag.empty()) gr.text(r.x + r.w - 1 - tw, r.y, tag, tagStyle);
		return Rect{r.x + 1, r.y + 1, r.w - 2, r.h - 1};
	}
	const float x0 = r.x + 0.4f, x1 = r.x + r.w - 0.4f, y0 = r.y - 0.18f, y1 = r.y + r.h - 0.35f;
	ui.frame(x0, y0, x1, y1, CS_NORMAL);
	ui.area(x0, y0, x1 - x0, 1.08f, CS_INVERT);
	const bool closes = hasDesktop(ui.game.phase());
	if (closes) { // the close box
		ui.text(x0 + 0.6f, y0 + 0.02f, "[x]", CS_INVERT);
		ui.hit(r.x, r.y, 5, 1, "Esc");
	}
	ui.text(x0 + (closes ? 4.6f : 1.4f), y0 + 0.02f, title, CS_INVERT);
	ui.text(x1 - 1.2f - tw, y0 + 0.02f, tag, CS_INVERT);
	return Rect{r.x + 2, r.y + 1, r.w - 4, r.h - 2};
}

// The running project: its own bar where the menus were, and no frame, because
// the glass is the frame.  Returns the area under the bar.
inline Rect wholeScreen(Ui &ui, const std::string &title, const std::string &tag) {
	const int cols = ui.grid.cols();
	const float y = 0.38f;
	const std::string help = "[H] help";
	const float hx = cols - 3.4f - CellGrid::visualWidth(help) * TEXT_LARGE;
	ui.over.push_back(Draw{D_MENUBAR, 0, 0.15f, static_cast<float>(cols), 1.5f, CS_INVERT, "", nullptr});
	ui.text(3.4f, y, "[x] " + title, CS_INVERT, TEXT_LARGE);
	ui.text(hx - 4 - CellGrid::visualWidth(tag) * TEXT_LARGE, y, tag, CS_INVERT, TEXT_LARGE);
	ui.text(hx, y, help, CS_INVERT, TEXT_LARGE);
	ui.hit(0, 0, 9, 2, "Esc");
	ui.hit(static_cast<int>(hx) - 1, 0, cols - static_cast<int>(hx) + 1, 2, "h");
	return Rect{2, 2, cols - 4, 19};
}

// --- menus -------------------------------------------------------------------

struct MenuItem { std::string label, state; };
struct MenuInfo { const char *key, *name; float x; int w; };
static const int MENU_TOTAL = 3; // Help opens the manual, with no list
static const MenuInfo kMenus[MENU_TOTAL + 1] = {
	{"y", "System", 4.3f, 29}, {"f", "File", 14.3f, 25}, {"w", "View", 22.1f, 25}, {"h", "Help", 29.7f, 0},
};

inline std::vector<MenuItem> menuItems(const Ui &ui, int menu) {
	const auto onOff = [](bool b) { return std::string(b ? "on" : "off"); };
	std::vector<MenuItem> m;
	if (menu == 1) {
		m.push_back(MenuItem{"Settings", ""});
		m.push_back(MenuItem{"Sound", onOff(!ui.set.muted)});
		m.push_back(MenuItem{"Reduced motion", onOff(ui.still())});
	} else if (menu == 2) {
		m.push_back(MenuItem{std::string("Open ") + kApps[ui.icon].name, ""});
		m.push_back(MenuItem{"Close window", ""});
	} else if (menu == 3) {
		m.push_back(MenuItem{"Scanlines", onOff(ui.set.scanlines)});
		m.push_back(MenuItem{"Glow", onOff(ui.set.glow)});
		m.push_back(MenuItem{"Show desktop", ""});
		if (platformCanFull()) m.push_back(MenuItem{"Full screen", onOff(platformFull())});
	}
	return m;
}

inline void openApp(Ui &ui, App a) {
	ui.lockedFolder = 0;
	ui.app = a == phaseApp(ui.game.phase()) ? APP_NONE : a;
}

inline void chooseMenu(Ui &ui, int menu, int item) {
	const int at = menu * 10 + item;
	switch (at) {
		case 10: openApp(ui, APP_SETTINGS); break;
		case 11: ui.set.muted = !ui.set.muted; break;
		case 12: ui.set.reducedMotion = !ui.set.reducedMotion; break;
		case 20: openApp(ui, kApps[ui.icon].app); break;
		case 21: ui.app = ui.app == APP_NONE ? APP_DESK : behind(ui); break;
		case 30: ui.set.scanlines = !ui.set.scanlines; break;
		case 31: ui.set.glow = !ui.set.glow; break;
		case 32: ui.app = APP_DESK; break;
		case 33: platformSetFull(!platformFull()); break;
	}
	ui.set.store();
	ui.menu = 0;
}

inline void drawMenuBar(Ui &ui) {
	const float y = 0.38f;
	ui.over.push_back(Draw{D_MENUBAR, 0, 0.15f, static_cast<float>(ui.grid.cols()), 1.5f, CS_INVERT, "", nullptr});
	for (int i = 0; i <= MENU_TOTAL; ++i) {
		const MenuInfo &m = kMenus[i];
		const float w = CellGrid::visualWidth(m.name) * TEXT_LARGE;
		const bool on = ui.menu == i + 1;
		if (on) ui.area(m.x - 1, 0.15f, w + 2, 1.5f, CS_GHOST);
		ui.text(m.x, y, m.name, on ? CS_BRIGHT : CS_INVERT, TEXT_LARGE);
		ui.hit(static_cast<int>(m.x) - 1, 0, static_cast<int>(w) + 3, 2, m.key);
	}
	std::string who = ui.loginBuf;
	if (who.size() > 12) who = who.substr(0, 11) + "~";
	who += "@codam";
	ui.text(ui.grid.cols() - 3.4f - CellGrid::visualWidth(who) * TEXT_LARGE, y, who, CS_INVERT, TEXT_LARGE);
}

inline void drawOpenMenu(Ui &ui) {
	if (!ui.menu) return;
	const MenuInfo &m = kMenus[ui.menu - 1];
	static const char *kNum[] = {"1", "2", "3", "4"};
	const std::vector<MenuItem> items = menuItems(ui, ui.menu);
	const int x = static_cast<int>(m.x) - 1, y = 2, h = 2 * static_cast<int>(items.size());
	// While it is open only the menu, the bar and the icons take clicks.
	ui.area(x, 1.65f, m.w, h + 0.6f, CS_GHOST);
	ui.frame(x, 1.65f, x + m.w, h + 2.25f, CS_NORMAL);
	for (size_t i = 0; i < items.size(); ++i) {
		const float ty = y + 2.0f * i + 0.5f;
		const bool on = ui.menuPos == static_cast<int>(i);
		const CellStyle st = on ? CS_INVERT : CS_NORMAL;
		if (on) ui.area(x + 0.5f, y + 2.0f * i + 0.2f, m.w - 0.9f, 1.65f, CS_INVERT);
		ui.text(x + 1.4f, ty, std::string("[") + kNum[i] + "] " + items[i].label, st);
		ui.text(x + m.w - 1.4f - CellGrid::visualWidth(items[i].state), ty, items[i].state, st);
		ui.hit(x, y + 2 * static_cast<int>(i), m.w, 2, kNum[i]);
	}
}

// --- icons and status line -----------------------------------------------------

// The open program is the selected icon, also once it is put away.
inline void selectFront(Ui &ui) {
	const App front = frontApp(ui);
	for (int i = 0; i < APP_ALL; ++i) if (kApps[i].app == front) ui.icon = i;
	if (ui.icon >= appTotal(ui)) ui.icon = 0;
}

inline void drawIcons(Ui &ui) {
	for (int i = 0; i < appTotal(ui); ++i) {
		const AppInfo &a = kApps[i];
		const float cx = i % 2 ? 13.6f : 5.4f, cy = 5.45f + (i / 2) * 4.1f;
		ui.pic(*a.art, cx, cy, CS_BRIGHT);
		const float w = CellGrid::visualWidth(a.name) * TEXT_SMALL;
		const bool on = i == ui.icon;
		if (on) ui.area(cx - w / 2 - 0.35f, cy + 1.2f, w + 0.7f, 0.78f, CS_INVERT);
		ui.text(cx - w / 2, cy + 1.08f, a.name, on ? CS_INVERT : CS_BRIGHT, TEXT_SMALL);
		if (a.app == APP_MAIL && ui.game.phase() == PHASE_MILESTONE_START) { // unread
			ui.area(cx + 1.0f, cy - 1.35f, 1.7f, 1.05f, CS_GHOST);
			ui.area(cx + 1.2f, cy - 1.25f, 1.3f, 0.85f, CS_INVERT);
			ui.text(cx + 1.85f - TEXT_SMALL / 2, cy - 1.33f, "1", CS_INVERT, TEXT_SMALL);
		}
		ui.hit(static_cast<int>(cx) - 4 + (i % 2 ? 1 : 0), static_cast<int>(cy) - 2, 8, 4, a.key);
	}
}

// Level and experience come from the projects passed and their grades.
inline void drawStatus(Ui &ui) {
	const Game &g = ui.game;
	const RunRecord &rr = g.record();
	const float y = 22.6f, end = ui.grid.cols() - 2.4f;
	int xp = 0;
	for (int i = 0; i < rr.projectsDone; ++i) xp += rr.gradePerProject[i] * 200 / 125;
	ui.line(0.4f, 21.85f, ui.grid.cols() - 0.4f, 21.85f, CS_BRIGHT);
	ui.text(2.9f, y, fmt("LV %02d", 1 + rr.projectsDone), CS_NORMAL, TEXT_LARGE);
	ui.text(12.4f, y, fmt("XP %d/600", xp), CS_NORMAL, TEXT_LARGE);
	const bool lost = g.lost();
	// In a project, what the gear is doing takes the place of the milestone's name.
	std::string name = g.newCombat() ? "Milestone 1, new combat" : "Milestone 1";
	const bool today = g.boostToday() >= 0 && !g.runOver();
	if (today) name = std::string("today ") + toolCommand(g.boostToday()) + fmt(" +%d", g.config().boostPay);
	else if (g.phase() == PHASE_ENCOUNTER && g.loadout().mask) name = fmt("gear %d/6", g.loadout().count());
	if (g.firstFree()) name += " + make -j";
	if (g.phase() == PHASE_ENCOUNTER && g.freeMissReady()) name += " + free miss";
	const std::string mid = lost ? "!! CANNOT BE WON  [X] END IT"
	                      : name;
	const float wide = CellGrid::visualWidth(mid) * TEXT_LARGE, from = (ui.grid.cols() - wide) / 2;
	ui.text(from, y, mid, lost ? CS_ACCENT : CS_NORMAL, TEXT_LARGE);
	if (lost) ui.hit(static_cast<int>(from) - 1, 22, static_cast<int>(wide) + 3, 2, "x");
	const int left = g.daysLeft();
	const std::string days = std::string(left <= 2 ? "!! " : "") +
		upper(timeOf(g, left)) + " LEFT";
	const float x = end - CellGrid::visualWidth(days) * TEXT_LARGE;
	ui.pic(kArtHourglass, x - 2.4f, y + 0.5f, CS_BRIGHT);
	ui.text(x, y, days, CS_ACCENT, TEXT_LARGE);
}

// The narrow layout's bar: the programs that must stay reachable, and mute.
inline void drawTaskbar(Ui &ui) {
	CellGrid &gr = ui.grid;
	const int bh = 3, y = gr.rows() - bh, cols = gr.cols();
	gr.fill(0, y, cols, bh, ' ', CS_BAR);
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
}

} // namespace codam
