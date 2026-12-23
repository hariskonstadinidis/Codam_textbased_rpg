#pragma once

// ============================================================================
//  The desktop around the programs.  On a wide screen: tabs along the top, the
//  campus and the student on the left, one framed program, a footer.  On a
//  phone: one program and a taskbar.
// ============================================================================

#include "ui.h"

namespace codam {

struct AppInfo { App app; const char *key, *name; };

// Keys are chosen to stay clear of the game's own (1 2 3 v g s e r Enter).
static const AppInfo kApps[] = {
	{APP_INTRA,      "p", "INTRA"},
	{APP_MAIL,       "i", "MAIL"},
	{APP_TERMINAL,   "t", "TERMINAL"},
	{APP_EVALUATION, "y", "EVALUATION"},
	{APP_SKILLS,     "k", "SKILLS"},
	{APP_RECORDS,    "l", "ARCHIVE"},
	{APP_README,     "h", "MANUAL"},
	{APP_SETTINGS,   "o", "SETTINGS"},
};
static const int APP_TOTAL = 8;
static const int TAB_TOTAL = 4; // the first ones are the tabs

static const int SIDEW = 28; // the student's column on a wide screen, in cells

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

inline bool hasDesktop(Phase p) {
	return p != PHASE_LOGIN && p != PHASE_BOOT && p != PHASE_BLACKHOLE;
}

// Where a program window may draw.
inline Rect windowRect(const Ui &ui) {
	if (ui.narrow()) return Rect{0, 0, ui.grid.cols(), ui.grid.rows() - 3};
	return Rect{SIDEW, 3, ui.grid.cols() - SIDEW, 19};
}

// A dashed rule from x0 to x1 with a plus at each end; the dashes may stop short
// of either end to leave room for words.
inline void plusRule(Ui &ui, float x0, float x1, float y, CellStyle st,
                     float roomL = 0, float roomR = 0) {
	const float a = 0.42f, b = 0.25f; // half a plus, across and down
	ui.line(x0 + 2 * a + roomL, y, x1 - 2 * a - roomR, y, st, true);
	for (const float x : {x0, x1}) {
		ui.line(x - a, y, x + a, y, st);
		ui.line(x, y - b, x, y + b, st);
	}
}

// A window.  Wide screens frame it in dashes with its name in the top edge;
// phones give it a filled title bar.  Returns the area inside it.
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
	const float x0 = r.x + 0.5f, x1 = r.x + r.w - 0.5f, y0 = r.y + 0.5f, y1 = r.y + r.h - 0.5f;
	plusRule(ui, x0, x1, y0, CS_GHOST, title.empty() ? 0 : CellGrid::visualWidth(title) + 2.2f,
	         tag.empty() ? 0 : tw + 2.2f);
	plusRule(ui, x0, x1, y1, CS_GHOST);
	ui.line(x0, y0 + 0.5f, x0, y1 - 0.5f, CS_GHOST);
	ui.line(x1, y0 + 0.5f, x1, y1 - 0.5f, CS_GHOST);
	gr.text(r.x + 3, r.y, upper(title), CS_BRIGHT);
	gr.text(r.x + r.w - 3 - tw, r.y, tag, tagStyle == CS_BAR ? CS_DIM : tagStyle);
	return Rect{r.x + 2, r.y + 1, r.w - 4, r.h - 2};
}

inline void drawTabs(Ui &ui) {
	static const float kEdge[TAB_TOTAL + 1] = {28.85f, 42.75f, 55.1f, 71.2f, 89.2f};
	const App front = frontApp(ui);
	ui.frame(28.4f, 0.22f, 89.6f, 2.22f, CS_GHOST);
	for (int i = 0; i < TAB_TOTAL; ++i) {
		// Picking a skill is the end of an evaluation.
		const bool on = kApps[i].app == front ||
			(kApps[i].app == APP_EVALUATION && ui.game.phase() == PHASE_UPGRADE && ui.app == APP_NONE);
		const std::string label = fmt("0%d ", i + 1) + kApps[i].name;
		const float a = kEdge[i], w = kEdge[i + 1] - a;
		if (on) ui.area(a + (i ? 0.4f : 0), 0.45f, w - (i ? 0.8f : 0.6f), 1.6f, CS_INVERT);
		if (i) ui.line(a, 0.75f, a, 1.75f, CS_GHOST);
		ui.text(a + (w - CellGrid::visualWidth(label)) / 2, 0.75f, label, on ? CS_INVERT : CS_NORMAL);
		ui.hit(static_cast<int>(a), 0, static_cast<int>(a + w) - static_cast<int>(a), 3, kApps[i].key);
	}
}

// The campus, its three machines (one per project, lit once it is passed), and
// the student: level and experience come from the grades of this run.
inline void drawSide(Ui &ui) {
	const Game &g = ui.game;
	const RunRecord &rr = g.record();
	ui.line(27.1f, 0, 27.1f, 22, CS_GHOST, true);

	ui.art(kArtCampus, 1.9f, 0, 13.7f, CS_BRIGHT);
	ui.text(17.1f, 0.5f, "CAMPUS", CS_NORMAL);
	ui.text(17.1f, 1.55f, "NETWORK//", CS_NORMAL);
	ui.text(17.1f, 2.6f, "CONNECTED", CS_NORMAL);
	ui.line(8.8f, 4.0f, 8.8f, 5.9f, CS_DIM, true);
	ui.line(3.7f, 5.0f, 17.2f, 5.0f, CS_DIM, true);
	for (int i = 0; i < 3; ++i) {
		const float x = 2.1f + i * 6.7f;
		ui.line(x + 1.6f, 5.0f, x + 1.6f, 5.85f, CS_DIM, true);
		ui.art(i < rr.projectsDone ? kArtLaptopDone : kArtLaptop, x, 5.95f, 3.1f, CS_BRIGHT);
	}

	plusRule(ui, 0.5f, 25.8f, 8.4f, CS_GHOST);
	plusRule(ui, 0.5f, 25.8f, 21.8f, CS_GHOST);
	ui.line(0.4f, 8.9f, 0.4f, 21.4f, CS_GHOST);
	ui.line(25.7f, 8.9f, 25.7f, 21.4f, CS_GHOST);
	ui.frame(1.9f, 9.2f, 10.2f, 13.9f, CS_DIM);
	ui.art(kArtStudent, 2.05f, 9.35f, 8.1f, CS_BRIGHT);
	int exp = 0;
	for (int i = 0; i < rr.projectsDone; ++i) exp += rr.gradePerProject[i] * 200 / 125;
	ui.text(12, 9.15f, fmt("LEVEL %02d", 1 + rr.projectsDone), CS_BRIGHT);
	ui.frame(12, 10.7f, 25, 11.95f, CS_DIM);
	for (int i = 0; i < 10; ++i)
		if (exp >= (i + 1) * 60) ui.area(12.25f + i * 1.27f, 10.95f, 1.1f, 0.85f, CS_INVERT);
		else if (i) ui.line(12.15f + i * 1.27f, 10.7f, 12.15f + i * 1.27f, 11.95f, CS_GHOST);
	ui.text(12, 12.6f, "EXP", CS_NORMAL);
	const std::string of = fmt("%d / 600", exp);
	ui.text(25.2f - CellGrid::visualWidth(of), 12.6f, of, CS_NORMAL);

	ui.line(1.2f, 14.6f, 25.2f, 14.6f, CS_GHOST, true);
	ui.text(1.7f, 15.1f, "SKILLS", CS_BRIGHT);
	ui.line(8.3f, 15.6f, 25.2f, 15.6f, CS_GHOST, true);
	for (int c = 0; c < CAT_COUNT; ++c) {
		const int lv = g.stats().level[c];
		const float y = 16.7f + c * 1.55f;
		const CellStyle st = lv >= 2 ? CS_BRIGHT : CS_NORMAL;
		if (lv >= 2) ui.area(2.7f, y + 0.22f, 1.0f, 0.6f, CS_INVERT);
		else         ui.frame(2.7f, y + 0.22f, 3.6f, y + 0.75f, CS_DIM);
		ui.text(4.6f, y, std::string(categoryTag(c)) + " " + upper(categoryName(c)), st);
		ui.text(20.2f, y, fmt("Lv.%02d", lv), st);
	}
	ui.hit(0, 9, 26, 13, "k");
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

inline void drawFooter(Ui &ui) {
	const Game &g = ui.game;
	const App front = frontApp(ui);
	const float y = 23.32f;
	ui.line(0.1f, 22.85f, 89.9f, 22.85f, CS_NORMAL);
	ui.line(3, 24.9f, 87, 24.9f, CS_GHOST);
	std::string who = ui.loginBuf;
	if (who.size() > 8) who = who.substr(0, 7) + "~";
	ui.text(2.2f, y, who + "@codam", CS_NORMAL);

	static const struct { int app; const Sprite *art; float x, iconW, wordX; } kFoot[] = {
		{5, &kArtFloppy, 24.2f, 2.3f, 27.9f},
		{6, &kArtBook,   38.9f, 3.6f, 43.7f},
		{7, &kArtGear,   54.0f, 2.4f, 57.6f},
	};
	for (int i = 0; i < 3; ++i) {
		const AppInfo &a = kApps[kFoot[i].app];
		const bool on = a.app == front;
		const float end = kFoot[i].wordX + CellGrid::visualWidth(a.name);
		if (on) ui.area(kFoot[i].x - 0.6f, 23.05f, end - kFoot[i].x + 1.2f, 1.65f, CS_INVERT);
		ui.art(*kFoot[i].art, kFoot[i].x, 23.18f, kFoot[i].iconW, on ? CS_INVERT : CS_BRIGHT);
		ui.text(kFoot[i].wordX, y, a.name, on ? CS_INVERT : CS_NORMAL);
		if (i) ui.line(kFoot[i].x - 2.0f, 23.4f, kFoot[i].x - 2.0f, 24.3f, CS_GHOST);
		ui.hit(static_cast<int>(kFoot[i].x) - 1, 23, static_cast<int>(end - kFoot[i].x) + 3, 2, a.key);
	}
	ui.art(ui.set.muted ? kArtMuted : kArtSound, 69.8f, 23.25f, 2.3f, ui.set.muted ? CS_DIM : CS_BRIGHT);
	ui.hit(68, 23, 6, 2, "n");
	const bool panic = g.daysLeft() <= 2;
	const std::string day = std::string(panic ? "!! " : "") +
		fmt("DAY %02d / %d", std::min(g.day() + 1, g.deadline()), g.deadline());
	const float dx = 88.6f - CellGrid::visualWidth(day);
	ui.text(dx, y, day, panic ? CS_ACCENT : CS_NORMAL);
	for (int i = 0; i < 5; ++i) ui.text(16.4f + i, y, "\xC2\xB7", CS_DIM);
	for (float x = 73.4f; x < dx - 1.6f; x += 1) ui.text(x, y, "\xC2\xB7", CS_DIM);
}

} // namespace codam
