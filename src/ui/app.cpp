// ============================================================================
//  The terminal.  Everything here sits on top of CellGrid and nothing else.
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "raylib.h"

#if defined(PLATFORM_WEB)
#include <emscripten/emscripten.h>
#endif

#include "../core/engine.h"
#include "../core/save.h"
#include "cellgrid.h"
#include "platform.h"

namespace codam {

// --- geometry ---------------------------------------------------------------
static const int COLS = 104, ROWS = 36;
static const int CELLW = 12, CELLH = 22;
static const int FONTSIZE = 20;

// --- phosphor ---------------------------------------------------------------
// Brightness carries hierarchy; the accent is reserved for danger. (spec 9)
static Color kPalette[CS_COUNT] = {
	{  22,  46,  24, 255 }, // ghost   -- the bezel
	{  46, 118,  54, 255 }, // dim
	{  92, 200, 104, 255 }, // normal
	{ 190, 255, 196, 255 }, // bright
	{ 255, 176,  48, 255 }, // accent  -- amber, danger only
	{ 190, 255, 196, 255 }, // invert  -- drawn as a filled block
};
static const Color kBackground = {   5,  11,   6, 255 };
static const Color kBezel      = {   2,   5,   3, 255 };

// ============================================================================
//  Big block letters, for the one screen that has earned them.
// ============================================================================

struct BigGlyph { char ch; const char *rows[5]; };
static const BigGlyph kBig[] = {
	{'B', {"####.", "#...#", "####.", "#...#", "####."}},
	{'L', {"#....", "#....", "#....", "#....", "#####"}},
	{'A', {".###.", "#...#", "#####", "#...#", "#...#"}},
	{'C', {".####", "#....", "#....", "#....", ".####"}},
	{'K', {"#...#", "#..#.", "###..", "#..#.", "#...#"}},
	{'H', {"#...#", "#...#", "#####", "#...#", "#...#"}},
	{'O', {".###.", "#...#", "#...#", "#...#", ".###."}},
	{'E', {"#####", "#....", "####.", "#....", "#####"}},
	{'D', {"####.", "#...#", "#...#", "#...#", "####."}},
	{' ', {".....", ".....", ".....", ".....", "....."}},
};

static void drawBig(CellGrid &gr, int x, int y, const std::string &word, CellStyle s) {
	int cx = x;
	for (size_t i = 0; i < word.size(); ++i) {
		const BigGlyph *g = nullptr;
		for (size_t k = 0; k < sizeof(kBig) / sizeof(kBig[0]); ++k)
			if (kBig[k].ch == word[i]) { g = &kBig[k]; break; }
		if (g) {
			for (int r = 0; r < 5; ++r)
				for (int c = 0; c < 5; ++c)
					if (g->rows[r][c] == '#') gr.put(cx + c, y + r, GL_BLOCK, s);
		}
		cx += 6;
	}
}

// ============================================================================

struct Ui {
	Game        game;
	CellGrid    grid;
	SaveRecord  rec;
	Config      cfg;

	// login
	std::string loginBuf, passBuf;
	bool        onPassword   = false;
	bool        rootGagShown = false;
	std::string loginNotice;

	// selection
	int  targetBug   = 0;
	int  menuIndex   = 0;

	// presentation
	size_t logShown_   = 0;
	int    revealCol_  = 0;
	float  revealAcc_  = 0.0f;
	float  shake_      = 0.0f;
	float  blink_      = 0.0f;
	float  bootTime_   = 0.0f;
	bool   reducedMotion = false;
	int    lastGrade   = 0;

	uint64_t seed = 1;

	// Clickable regions, rebuilt on every compose.  A click or tap is turned
	// into the same key press the keyboard would send.
	std::vector<Target> targets;
	void hit(int x, int y, int w, int h, const char *key) {
		targets.push_back(Target{key, x, y, w, h});
	}

	Ui() : grid(COLS, ROWS) {}

	// --- log/typewriter ---------------------------------------------------
	bool revealing() const { return logShown_ < game.log().size(); }
	void skipReveal() { logShown_ = game.log().size(); revealCol_ = 0; }

	void advanceReveal(float dt) {
		if (!revealing()) return;
		if (reducedMotion) { skipReveal(); return; }
		revealAcc_ += dt * 900.0f; // characters per second
		while (revealAcc_ >= 1.0f && revealing()) {
			revealAcc_ -= 1.0f;
			const std::string &line = game.log()[logShown_].text;
			const int len = CellGrid::visualWidth(line);
			if (revealCol_ >= len) { logShown_++; revealCol_ = 0; }
			else                   { revealCol_++; }
		}
	}

	void bump(float mag) { if (!reducedMotion) shake_ = std::max(shake_, mag); }

	// --- actions ----------------------------------------------------------
	void startRun() {
		game.startRun(loginBuf, seed, cfg);
		logShown_ = 0;
		revealCol_ = 0;
		targetBug = 0;
		menuIndex = 0;
		lastGrade = 0;
	}

	void doAction(const Action &a) {
		// A keypress during the typewriter both skips it and does the thing.
		// Waiting for an animation to finish before you may decide is exactly
		// what the brief forbids. (spec 9)
		if (revealing()) skipReveal();
		const int before = game.day();
		const int gradeBefore = game.encounter().grade;
		if (!game.apply(a)) return;
		if (game.day() != before) bump(a.kind == ACT_COMMAND ? 3.0f : 5.0f);
		if (game.phase() == PHASE_BLACKHOLE) bump(14.0f);
		if (game.encounter().grade != gradeBefore) lastGrade = game.encounter().grade;
		// Keep the target on something that still needs work.
		if (game.phase() == PHASE_ENCOUNTER && game.encounter().bugs[targetBug].fixed) {
			for (int b = 0; b < game.encounter().bugCount; ++b)
				if (!game.encounter().bugs[b].fixed) { targetBug = b; break; }
		}
		menuIndex = 0;
	}

	void finishRunIntoSave() {
		applyRun(rec, game.record());
		storeSave(loginBuf, rec);
	}
};

// ============================================================================
//  Shared furniture
// ============================================================================

static void drawBezel(CellGrid &gr) {
	// A dim static frame carries the whole "person at a computer" layer at
	// zero cost. (spec 9)
	gr.hline(0, ROWS - 1, COLS, GL_H, CS_GHOST);
}

static std::string skillBlocks(int lv) {
	std::string s;
	for (int i = 0; i < 3; ++i) s += (i < lv) ? "\xE2\x96\x88" : "\xE2\x96\x91";
	return s;
}

static void drawHeader(Ui &ui, const std::string &leftLabel) {
	CellGrid &gr = ui.grid;
	Game &g = ui.game;
	const int left = g.daysLeft();
	const bool panic = left <= 2;

	gr.box(0, 0, COLS, 3, CS_GHOST, "CODAM \xE2\x94\x80 MILESTONE 1", CS_DIM,
	       ui.loginBuf + "@codam:~", CS_DIM);
	gr.textClipped(2, 1, 34, leftLabel, CS_BRIGHT);

	const int barW = 12;
	const int filled = std::min(barW, g.day() * barW / std::max(1, g.deadline()));
	int x = 44;
	x = gr.text(x, 1, "DEADLINE ", panic ? CS_ACCENT : CS_DIM);
	gr.put(x++, 1, '[', panic ? CS_ACCENT : CS_DIM);
	gr.bar(x, 1, barW, filled, panic ? CS_ACCENT : CS_NORMAL, CS_GHOST);
	x += barW;
	gr.put(x++, 1, ']', panic ? CS_ACCENT : CS_DIM);
	char buf[64];
	std::snprintf(buf, sizeof(buf), " day %d/%d",
	              std::min(g.day() + 1, g.deadline()), g.deadline());
	x = gr.text(x, 1, buf, panic ? CS_ACCENT : CS_BRIGHT);

	std::snprintf(buf, sizeof(buf), "%d project%s left",
	              static_cast<int>(g.projectsRemaining().size()),
	              g.projectsRemaining().size() == 1 ? "" : "s");
	gr.text(COLS - 2 - CellGrid::visualWidth(buf), 1, buf, CS_DIM);
}

static void drawConsole(Ui &ui, int y, int h) {
	CellGrid &gr = ui.grid;
	const std::vector<LogLine> &log = ui.game.log();
	const int innerW = COLS - 4;
	const int innerH = h - 2;

	// Flatten the tail of the log into wrapped rows, up to the reveal point.
	std::vector<std::pair<std::string, CellStyle> > rows;
	const size_t upto = std::min(ui.logShown_ + 1, log.size());
	const size_t from = (upto > 60) ? upto - 60 : 0;
	for (size_t i = from; i < upto; ++i) {
		std::string t = log[i].text;
		if (i == ui.logShown_) {
			// The line currently being typed out.
			std::vector<int> cps = CellGrid::decode(t);
			std::string partial;
			for (int k = 0; k < ui.revealCol_ && k < static_cast<int>(cps.size()); ++k) {
				const int cp = cps[k];
				if (cp < 0x80) partial.push_back(static_cast<char>(cp));
				else {
					// re-encode; the log is mostly ASCII so this is rare
					if (cp < 0x800) {
						partial.push_back(static_cast<char>(0xC0 | (cp >> 6)));
						partial.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
					} else {
						partial.push_back(static_cast<char>(0xE0 | (cp >> 12)));
						partial.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
						partial.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
					}
				}
			}
			t = partial;
		}
		std::vector<std::string> wrapped;
		CellGrid::wrap(t, innerW, wrapped);
		for (size_t k = 0; k < wrapped.size(); ++k)
			rows.push_back(std::make_pair(wrapped[k], styleOf(log[i].style)));
	}

	gr.box(0, y, COLS, h, CS_GHOST, "OUTPUT", CS_DIM,
	       ui.revealing() ? "[space] skip" : "", CS_GHOST);

	const int start = std::max(0, static_cast<int>(rows.size()) - innerH);
	for (int i = start; i < static_cast<int>(rows.size()); ++i)
		gr.textClipped(2, y + 1 + (i - start), innerW, rows[i].first, rows[i].second);

	// Cursor, on the last line, when nothing is being typed.
	if (!ui.revealing() && ui.blink_ < 0.5f) {
		const int lastRow = static_cast<int>(rows.size()) - start - 1;
		if (lastRow >= 0 && lastRow < innerH) {
			const int cx = 2 + CellGrid::visualWidth(rows.back().first);
			if (cx < COLS - 2) gr.put(cx, y + 1 + lastRow, GL_BLOCK, CS_DIM);
		}
	}
}

static void drawSkills(Ui &ui, int y) {
	CellGrid &gr = ui.grid;
	gr.box(0, y, COLS, 3, CS_GHOST, "SKILLS", CS_DIM);
	int x = 2;
	for (int c = 0; c < CAT_COUNT; ++c) {
		const int lv = ui.game.stats().level[c];
		const CellStyle st = lv >= 2 ? CS_BRIGHT : CS_DIM;
		x = gr.text(x, y + 1, categoryTag(c), st);
		x = gr.text(x, y + 1, " ", st);
		x = gr.text(x, y + 1, categoryGlyph(c), st);
		x = gr.text(x, y + 1, " ", st);
		x = gr.text(x, y + 1, categoryName(c), st);
		x = gr.text(x, y + 1, " Lv", CS_DIM);
		x = gr.text(x, y + 1, std::to_string(lv), st);
		x = gr.text(x, y + 1, " ", st);
		x = gr.text(x, y + 1, skillBlocks(lv), st);
		x = gr.text(x, y + 1, "   ", CS_DIM);
	}
	char buf[64];
	std::snprintf(buf, sizeof(buf), "aiming at BUG %d", ui.targetBug + 1);
	gr.text(COLS - 2 - CellGrid::visualWidth(buf), y + 1, buf, CS_BRIGHT);
}

// ============================================================================
//  Encounter
// ============================================================================

static void drawBugPanel(Ui &ui, int x, int y, int w, int h, int index) {
	CellGrid &gr = ui.grid;
	const EncounterState &e = ui.game.encounter();
	const BugState &b = e.bugs[index];
	const BugDefinition &bd = bugDef(b.def);
	const bool selected = (ui.targetBug == index) && !b.fixed;
	const int need = ui.game.needFor(index);

	char title[64];
	std::snprintf(title, sizeof(title), "BUG %d", index + 1);

	std::string tag;
	CellStyle tagStyle = CS_DIM;
	if (b.fixed) { tag = "FIXED"; tagStyle = CS_DIM; }
	else if (b.revealed) {
		tag = std::string(categoryTag(bd.category)) + " " + categoryGlyph(bd.category);
		tagStyle = CS_BRIGHT;
	} else {
		tag = "[???]";
		tagStyle = CS_DIM;
	}

	ui.hit(x, y, w, h, index == 0 ? "1" : index == 1 ? "2" : "3");
	gr.box(x, y, w, h, selected ? CS_NORMAL : CS_GHOST, title,
	       selected ? CS_BRIGHT : CS_DIM, tag, tagStyle);
	// Selection is carried by the border brightness plus one marker in the
	// margin -- never by colour alone, and never by a glyph that could be
	// mistaken for part of the frame.
	if (selected) gr.put(x + 1, y + 1, 0x25B6, CS_BRIGHT);

	const int iw = w - 6;
	int row = y + 1;
	std::vector<std::string> lines;
	CellGrid::wrap(bd.symptom, iw, lines);
	for (size_t i = 0; i < lines.size() && row < y + h - 4; ++i)
		gr.textClipped(x + 3, row++, iw, lines[i],
		               b.fixed ? CS_GHOST : (selected ? CS_BRIGHT : CS_NORMAL));

	row = y + h - 4;
	// What is still on the table.  Elimination made visible -- this is the
	// non-programmer's whole path through the game. (spec 5)
	if (!b.fixed && !b.revealed) {
		int cx = gr.text(x + 2, row, "could be ", CS_DIM);
		for (int c = 0; c < CAT_COUNT; ++c) {
			const bool out = b.ruledOut[c];
			cx = gr.text(cx, row, categoryTag(c), out ? CS_GHOST : CS_NORMAL);
			if (out) {
				// Struck through, so it reads as ruled out without colour.
				for (int k = 0; k < 5; ++k) gr.put(cx - 5 + k, row, GL_H, CS_GHOST);
			}
			cx = gr.text(cx, row, " ", CS_DIM);
		}
	} else if (!b.fixed) {
		gr.text(x + 2, row, std::string("confirmed ") + categoryName(bd.category), CS_DIM);
	}
	row++;

	if (!b.fixed && bd.escalates && ui.game.config().telegraphs) {
		const bool capped = b.extra >= ui.game.config().escalationCap;
		// A bug that maxes out in one turn of neglect reads as a different
		// kind of threat than one that gives you two -- not just present vs
		// absent escalation. (see GAME_DESIGN_AUDIT.md, trait 1)
		const bool fast = bugEscalationRate(ui.game.config(), bd) >= ui.game.config().escalationCap;
		const char *msg = capped ? "!! spreading -- as bad as it gets"
		                 : fast  ? "!! spreads FAST if you work elsewhere"
		                         : "!! spreads if you work elsewhere";
		gr.text(x + 2, row, msg, capped ? CS_DIM : CS_ACCENT);
	}
	row++;

	int cx = gr.text(x + 2, row, "progress ", b.fixed ? CS_GHOST : CS_DIM);
	gr.bar(cx, row, std::max(need, 2), std::min(b.progress, need),
	       b.fixed ? CS_DIM : CS_BRIGHT, CS_DIM);
	cx += std::max(need, 2);
	char pb[32];
	std::snprintf(pb, sizeof(pb), " %d/%d", std::min(b.progress, need), need);
	gr.text(cx, row, pb, b.fixed ? CS_GHOST : CS_NORMAL);
}

static void drawButtons(Ui &ui, int y) {
	CellGrid &gr = ui.grid;
	const ProjectDefinition &pd = projectDef(ui.game.encounter().project);
	const bool outOfDays = ui.game.day() >= ui.game.deadline();
	static const char kKeys[TOOL_COUNT] = {'V', 'G', 'S'};

	for (int t = 0; t < TOOL_COUNT; ++t) {
		const int x = t * 26;
		const bool dead = pd.toolDisabled[t] || outOfDays;
		const CellStyle frame = dead ? CS_GHOST : CS_DIM;
		char title[64];
		std::snprintf(title, sizeof(title), "[%c] %s", kKeys[t], toolCommand(t));
		ui.hit(x, y, 26, 4, t == 0 ? "v" : t == 1 ? "g" : "s");
		gr.box(x, y, 26, 4, frame, title, dead ? CS_GHOST : CS_BRIGHT);
		// The plain label gets the whole line; the category tag and glyph sit
		// with the arithmetic underneath, where they do not crowd it.
		gr.textClipped(x + 2, y + 1, 22, toolLabel(t), dead ? CS_GHOST : CS_NORMAL);
		int bx = gr.text(x + 2, y + 2, categoryTag(t), dead ? CS_GHOST : CS_DIM);
		bx = gr.text(bx, y + 2, " ", CS_DIM);
		bx = gr.text(bx, y + 2, categoryGlyph(t), dead ? CS_GHOST : CS_DIM);
		bx = gr.text(bx, y + 2, "  ", CS_DIM);
		if (dead) {
			gr.textClipped(bx, y + 2, x + 24 - bx,
			               pd.toolDisabled[t] ? "no code here" : "no days left",
			               CS_GHOST);
		} else {
			char eff[48];
			std::snprintf(eff, sizeof(eff), "Lv%d \xE2\x86\x92 %d",
			              ui.game.stats().level[t], ui.game.progressFor(t));
			gr.textClipped(bx, y + 2, x + 24 - bx, eff,
			               ui.game.stats().level[t] >= 2 ? CS_BRIGHT : CS_DIM);
		}
	}

	const int x = 78;
	const bool clear = [&]() {
		for (int b = 0; b < ui.game.encounter().bugCount; ++b)
			if (!ui.game.encounter().bugs[b].fixed) return false;
		return true;
	}();
	ui.hit(x, y, 26, 4, "e");
	gr.box(x, y, 26, 4, clear ? CS_NORMAL : CS_DIM, "[E] evaluate",
	       clear ? CS_BRIGHT : CS_NORMAL);
	gr.textClipped(x + 2, y + 1, 22, "Book the evaluation",
	               clear ? CS_BRIGHT : CS_NORMAL);
	gr.textClipped(x + 2, y + 2, 22,
	               clear ? "all fixed: free pass" : "a day, if it fails", CS_DIM);
}

static void drawEncounter(Ui &ui) {
	const ProjectDefinition &pd = projectDef(ui.game.encounter().project);
	drawHeader(ui, std::string("~/") + pd.id + "  " + pd.name);
	// One panel per bug on the board -- not just two.  See
	// GAME_DESIGN_AUDIT.md, "bugs per board".
	const int n = ui.game.encounter().bugCount;
	const int panelW = COLS / n;
	for (int i = 0; i < n; ++i) {
		const int x = i * panelW;
		const int w = (i == n - 1) ? (COLS - x) : panelW; // last panel eats the rounding remainder
		drawBugPanel(ui, x, 3, w, 10, i);
	}
	drawConsole(ui, 13, 15);
	drawSkills(ui, 28);
	drawButtons(ui, 31);
	std::string aimKeys;
	for (int i = 0; i < n; ++i) aimKeys += "[" + std::to_string(i + 1) + "]";
	ui.grid.text(2, 35, aimKeys + " aim   [V][G][S] run   [E] evaluate   "
	                    "[space] skip typing   [M] reduce motion", CS_GHOST);
}

// ============================================================================
//  Login / boot
// ============================================================================

static void drawLogin(Ui &ui) {
	CellGrid &gr = ui.grid;
	gr.box(26, 9, 52, 13, CS_DIM, "codam.nl", CS_NORMAL);
	gr.text(28, 11, "Codam Coding College", CS_BRIGHT);
	gr.text(28, 12, "Amsterdam \xE2\x80\x94 intra login required", CS_DIM);

	gr.text(28, 15, "login:", CS_NORMAL);
	gr.text(36, 15, ui.loginBuf, CS_BRIGHT);
	if (!ui.onPassword && ui.blink_ < 0.5f)
		gr.put(36 + CellGrid::visualWidth(ui.loginBuf), 15, GL_BLOCK, CS_BRIGHT);

	gr.text(28, 17, "passwd:", CS_NORMAL);
	std::string mask(ui.passBuf.size(), '*');
	gr.text(36, 17, mask, CS_BRIGHT);
	if (ui.onPassword && ui.blink_ < 0.5f)
		gr.put(36 + static_cast<int>(mask.size()), 17, GL_BLOCK, CS_BRIGHT);

	if (!ui.loginNotice.empty()) gr.text(28, 19, ui.loginNotice, CS_ACCENT);
	else if (!ui.rec.lastLogin.empty())
		gr.text(28, 19, "Last login: " + ui.rec.lastLogin, CS_GHOST);

	gr.text(28, 20, "[enter] continue", CS_DIM);
	ui.hit(26, 9, 52, 13, "Enter");
	gr.text(2, 31, "Type anything. Nobody is checking.", CS_DIM);
	gr.text(2, 33, "A fan project, not affiliated with Codam.", CS_NORMAL);
	gr.text(2, 34, "Do not type a real password.", CS_NORMAL);
}

static void drawBoot(Ui &ui) {
	CellGrid &gr = ui.grid;
	static const char *kBoot[] = {
		"codam-bios 4.2.1 (c) 42 Network",
		"cpu ......................... ok",
		"memory ...................... ok  (you will lose some of this)",
		"mounting /sgoinfre .......... ok",
		"mounting /nfs/homes ......... ok",
		"checking pace system ........ WARNING",
		"  milestone 1 deadline in %d days",
		"loading intra profile .......",
	};
	const int n = sizeof(kBoot) / sizeof(kBoot[0]);
	const int shown = std::min(n, static_cast<int>(ui.bootTime_ * 9.0f));
	char deadlineLine[64];
	std::snprintf(deadlineLine, sizeof(deadlineLine), kBoot[6], ui.game.deadline());
	for (int i = 0; i < shown; ++i) {
		const char *line = (i == 6) ? deadlineLine : kBoot[i];
		gr.text(4, 5 + i, line, std::strstr(line, "WARNING") ? CS_ACCENT : CS_DIM);
	}
	if (shown >= n) {
		gr.text(4, 5 + n + 1, "Welcome, " + ui.loginBuf + ".", CS_BRIGHT);
		gr.text(4, 5 + n + 3, "[enter] begin", CS_NORMAL);
	}
	ui.hit(0, 0, COLS, ROWS, "Enter");
}

static void drawMilestoneStart(Ui &ui) {
	CellGrid &gr = ui.grid;
	gr.box(12, 4, 80, 20, CS_DIM, "MILESTONE 1", CS_BRIGHT);
	gr.text(14, 6, "Three projects. One deadline. You pick the order.", CS_BRIGHT);
	gr.text(14, 8, "Every project hides two bugs and shows you the symptoms.", CS_NORMAL);
	gr.text(14, 9, "Read them. Run the command that finds that kind of bug.", CS_NORMAL);
	gr.text(14, 10, "Every command costs one day. So does a failed evaluation.", CS_NORMAL);
	char buf[96];
	std::snprintf(buf, sizeof(buf), "You have %d days. Clear all three or you blackhole.",
	              ui.game.deadline());
	gr.text(14, 11, buf, CS_ACCENT);

	const int sk = ui.game.startingSkill();
	gr.text(14, 14, "You survived the Piscine, so one skill is already sharp:", CS_DIM);
	int x = gr.text(14, 15, "  ", CS_DIM);
	x = gr.text(x, 15, categoryTag(sk), CS_BRIGHT);
	x = gr.text(x, 15, " ", CS_BRIGHT);
	x = gr.text(x, 15, categoryGlyph(sk), CS_BRIGHT);
	x = gr.text(x, 15, std::string(" ") + categoryName(sk) + " at Lv2 \xE2\x80\x94 ", CS_BRIGHT);
	gr.text(x, 15, std::string(toolCommand(sk)) + " kills one of those in a single day.",
	        CS_NORMAL);

	if (ui.rec.runs > 0) {
		std::snprintf(buf, sizeof(buf), "Runs: %d.  Cleared: %d.  Blackholed: %d.",
		              ui.rec.runs, ui.rec.clears, ui.rec.blackholed);
		gr.text(14, 18, buf, CS_DIM);
		if (ui.rec.bestScore > 0) {
			std::snprintf(buf, sizeof(buf), "Personal best: day %d.  Best grade: %d.",
			              ui.rec.bestScore, ui.rec.bestGrade);
			gr.text(14, 19, buf, CS_DIM);
		}
	}
	gr.text(14, 22, "[enter] pick your first project", CS_BRIGHT);
	ui.hit(12, 4, 80, 20, "Enter");
}

// ============================================================================
//  Project select / upgrade
// ============================================================================

static void drawProjectSelect(Ui &ui) {
	CellGrid &gr = ui.grid;
	drawHeader(ui, "choose a project");
	gr.text(4, 4, "Which one do you take on next?", CS_BRIGHT);
	gr.text(4, 5, "You cannot see their bugs yet -- only what each project tends to "
	              "be made of.", CS_DIM);

	const std::vector<int> &rem = ui.game.projectsRemaining();
	for (size_t i = 0; i < rem.size(); ++i) {
		const int p = rem[i];
		const ProjectDefinition &pd = projectDef(p);
		const int y = 7 + static_cast<int>(i) * 6;
		const bool sel = (ui.menuIndex == static_cast<int>(i));
		char title[64];
		std::snprintf(title, sizeof(title), "[%d] %s", static_cast<int>(i) + 1, pd.name);
		static const char *kNum[] = {"1", "2", "3"};
		ui.hit(4, y, COLS - 8, 5, kNum[i % 3]);
		gr.box(4, y, COLS - 8, 5, sel ? CS_NORMAL : CS_GHOST, title,
		       sel ? CS_BRIGHT : CS_DIM);
		gr.textClipped(6, y + 1, COLS - 12, pd.tagline, sel ? CS_NORMAL : CS_DIM);

		// Pool weighting, shown honestly: this is the only information the
		// player has before committing.  (Escalation used to be shown here
		// too, per project -- removed: every milestone-1 project's pool
		// escalates exactly 2 of 6 bugs, so the number never differed
		// between projects and never helped this decision. See
		// GAME_DESIGN_AUDIT.md, trait 4 correction.)
		int count[CAT_COUNT] = {0, 0, 0};
		for (int k = 0; k < pd.bugPoolSize; ++k) count[bugDef(pd.bugPool[k]).category]++;
		int x = gr.text(6, y + 2, "usually: ", CS_DIM);
		for (int c = 0; c < CAT_COUNT; ++c) {
			// Highlight what makes up half the pool or more, whatever its size.
			const bool heavy = count[c] * 2 >= pd.bugPoolSize;
			x = gr.text(x, y + 2, categoryTag(c), heavy ? CS_BRIGHT : CS_DIM);
			x = gr.text(x, y + 2, " ", CS_DIM);
			gr.bar(x, y + 2, pd.bugPoolSize, count[c],
			       heavy ? CS_BRIGHT : CS_DIM, CS_GHOST);
			x += pd.bugPoolSize + 3;
		}
		if (ui.game.stats().level[0] >= 2 || ui.game.stats().level[1] >= 2 ||
		    ui.game.stats().level[2] >= 2) {
			// Say the quiet part: which of your skills this project rewards.
			int bestC = 0;
			for (int c = 1; c < CAT_COUNT; ++c) if (count[c] > count[bestC]) bestC = c;
			const bool strong = ui.game.stats().level[bestC] >= 2;
			gr.textClipped(6, y + 3, COLS - 12,
			               strong ? std::string("your ") + toolCommand(bestC) +
			                        " is strong against what this usually holds"
			                      : std::string("you are weak against ") +
			                        categoryName(bestC) + " right now",
			               strong ? CS_NORMAL : CS_ACCENT);
		}
	}
	gr.text(2, 35, "[1][2][3] or [up][down] then [enter]", CS_GHOST);
}

// The evaluator's words for the project just passed.  They are the lines the
// last action produced, so they stay up until the next action.
static void drawEvaluation(Ui &ui, int x, int y, int w, int h) {
	CellGrid &gr = ui.grid;
	const RunRecord &r = ui.game.record();
	const std::vector<LogLine> &log = ui.game.log();
	char tag[48] = "";
	if (r.projectsDone > 0)
		std::snprintf(tag, sizeof(tag), "%s  %d/125",
		              projectDef(r.projectOrder[r.projectsDone - 1]).name,
		              r.gradePerProject[r.projectsDone - 1]);
	gr.box(x, y, w, h, CS_DIM, "EVALUATION: PASSED", CS_BRIGHT, tag, CS_BRIGHT);
	int row = y + 1;
	for (size_t i = ui.game.lastActionStart(); i < log.size() && row < y + h - 1; ++i) {
		if (log[i].text.empty() || log[i].text.find_first_not_of("-=\xE2\x94\x80 ") == std::string::npos)
			continue;
		if (log[i].text.find("$ book evaluation") != std::string::npos) continue;
		std::vector<std::string> wrapped;
		CellGrid::wrap(log[i].text, w - 4, wrapped);
		for (size_t k = 0; k < wrapped.size() && row < y + h - 1; ++k)
			gr.textClipped(x + 2, row++, w - 4, wrapped[k], styleOf(log[i].style));
	}
}

static void drawUpgrade(Ui &ui) {
	CellGrid &gr = ui.grid;
	drawHeader(ui, "level up");
	drawEvaluation(ui, 4, 3, COLS - 8, 7);
	gr.text(4, 10, "Pick what you got better at.  Lv2 halves your time against "
	              "that kind of bug.", CS_BRIGHT);

	int slot = 0;
	for (int c = 0; c < CAT_COUNT; ++c) {
		if (ui.game.stats().level[c] >= ui.game.config().maxLevel) continue;
		const int y = 11 + slot * 5;
		const bool sel = (ui.menuIndex == slot);
		const int lv = ui.game.stats().level[c];
		char title[96];
		std::snprintf(title, sizeof(title), "[%d] %s %s %s  Lv%d \xE2\x86\x92 Lv%d",
		              slot + 1, categoryTag(c), categoryGlyph(c), categoryName(c),
		              lv, lv + 1);
		static const char *kNum[] = {"1", "2", "3"};
		ui.hit(4, y, COLS - 8, 5, kNum[slot % 3]);
		gr.box(4, y, COLS - 8, 5, sel ? CS_NORMAL : CS_GHOST, title,
		       sel ? CS_BRIGHT : CS_DIM);
		gr.textClipped(6, y + 1, COLS - 12,
		               std::string("command: ") + toolCommand(c) + " -- " + toolLabel(c),
		               CS_DIM);
		const std::string effect =
			(lv + 1 == 2)
				? std::string("1 progress per day \xE2\x86\x92 2 progress per day. "
				              "One day per bug instead of two.")
				: std::string("Passive: every ") + categoryTag(c) + " bug is named "
				  "before you start, and any bug that is not one is ruled out for free.";
		std::vector<std::string> el;
		CellGrid::wrap(effect, COLS - 12, el);
		for (size_t k = 0; k < el.size() && k < 2; ++k)
			gr.textClipped(6, y + 2 + static_cast<int>(k), COLS - 12, el[k],
			               sel ? CS_BRIGHT : CS_NORMAL);
		slot++;
	}
	gr.box(4, 26, COLS - 8, 5, CS_GHOST, "STILL TO DO", CS_DIM);
	int ry = 27;
	for (size_t i = 0; i < ui.game.projectsRemaining().size() && ry < 30; ++i) {
		const ProjectDefinition &pd = projectDef(ui.game.projectsRemaining()[i]);
		int count[CAT_COUNT] = {0, 0, 0};
		for (int k = 0; k < pd.bugPoolSize; ++k) count[bugDef(pd.bugPool[k]).category]++;
		int bestC = 0;
		for (int c2 = 1; c2 < CAT_COUNT; ++c2) if (count[c2] > count[bestC]) bestC = c2;
		// Only call it even when it is: ft_printf leans without a majority.
		const bool mixed = count[0] == count[1] && count[1] == count[2];
		int x2 = gr.text(6, ry, pd.name, CS_NORMAL);
		x2 = gr.text(x2, ry, " ", CS_DIM);
		while (x2 < 30) x2 = gr.text(x2, ry, " ", CS_DIM);
		if (mixed) gr.text(x2, ry, "an even mix of all three", CS_DIM);
		else {
			x2 = gr.text(x2, ry, "mostly ", CS_DIM);
			bool first = true;
			for (int c2 = 0; c2 < CAT_COUNT; ++c2) {
				if (count[c2] != count[bestC]) continue;
				if (!first) x2 = gr.text(x2, ry, " and ", CS_DIM);
				first = false;
				x2 = gr.text(x2, ry, categoryTag(c2), CS_BRIGHT);
				x2 = gr.text(x2, ry, " ", CS_DIM);
				x2 = gr.text(x2, ry, categoryGlyph(c2), CS_BRIGHT);
			}
		}
		ry++;
	}
	gr.text(2, 35, "[1][2][3] or [up][down] then [enter]", CS_GHOST);
}

// ============================================================================
//  Endings
// ============================================================================

static void drawSummary(Ui &ui) {
	CellGrid &gr = ui.grid;
	const RunRecord &r = ui.game.record();

	gr.box(0, 0, COLS, 3, CS_GHOST, "RUN COMPLETE", CS_BRIGHT,
	       ui.loginBuf + "@codam:~", CS_DIM);
	char buf[128];
	std::snprintf(buf, sizeof(buf), "Milestone 1 cleared in %d days.  "
	              "The best possible line this run was %d.",
	              r.days, r.perfectDays);
	gr.text(2, 1, buf, r.days <= r.perfectDays ? CS_BRIGHT : CS_NORMAL);

	gr.box(0, 4, COLS, 12, CS_DIM, "WHERE THE DAYS WENT", CS_BRIGHT);
	gr.text(2, 5, "project           days   best possible   grade", CS_DIM);
	gr.hline(2, 6, COLS - 4, GL_H, CS_GHOST);
	for (int i = 0; i < r.projectsDone; ++i) {
		const int y = 7 + i * 2;
		const ProjectDefinition &pd = projectDef(r.projectOrder[i]);
		gr.text(2, y, pd.name, CS_BRIGHT);
		std::snprintf(buf, sizeof(buf), "%d", r.daysPerProject[i]);
		gr.text(20, y, buf, CS_BRIGHT);
		gr.bar(23, y, 8, std::min(8, r.daysPerProject[i]), CS_NORMAL, CS_GHOST);
		std::snprintf(buf, sizeof(buf), "%d", r.perfectPerProject[i]);
		gr.text(35, y, buf, CS_DIM);
		gr.bar(38, y, 8, std::min(8, r.perfectPerProject[i]), CS_GHOST, CS_GHOST);
		const int lost = r.daysPerProject[i] - r.perfectPerProject[i];
		std::snprintf(buf, sizeof(buf), "%d/125", r.gradePerProject[i]);
		gr.text(50, y, buf, r.gradePerProject[i] >= 125 ? CS_BRIGHT : CS_NORMAL);
		if (lost > 0) {
			std::snprintf(buf, sizeof(buf), "%d day%s to identification",
			              lost, lost == 1 ? "" : "s");
			gr.text(60, y, buf, CS_DIM);
		} else {
			gr.text(60, y, "clean", CS_BRIGHT);
		}
		// A close call reads as a close call, not just a slower time. (spec:
		// GAME_DESIGN_AUDIT.md, trait 3)
		if (r.maxExtraPerProject[i] >= ui.game.config().escalationCap &&
		    ui.game.config().telegraphs) {
			gr.textClipped(2, y + 1, COLS - 4,
			               "a bug spread all the way before you got to it",
			               CS_ACCENT);
		}
	}

	{
		const int ty = 7 + r.projectsDone * 2;
		gr.hline(2, ty, COLS - 4, GL_H, CS_GHOST);
		gr.text(2, ty + 1, "TOTAL", CS_BRIGHT);
		std::snprintf(buf, sizeof(buf), "%d", r.days);
		gr.text(20, ty + 1, buf, CS_BRIGHT);
		std::snprintf(buf, sizeof(buf), "%d", r.perfectDays);
		gr.text(35, ty + 1, buf, CS_DIM);
		const int slack = ui.game.deadline() - r.days;
		std::snprintf(buf, sizeof(buf), "%d day%s of the deadline left unused",
		              slack, slack == 1 ? "" : "s");
		gr.text(50, ty + 1, buf, CS_DIM);
	}

	gr.box(0, 17, 52, 8, CS_DIM, "YOUR RECORD", CS_BRIGHT);
	std::snprintf(buf, sizeof(buf), "this run      day %d", r.days);
	gr.text(2, 18, buf, CS_BRIGHT);
	if (ui.rec.bestScore > 0) {
		std::snprintf(buf, sizeof(buf), "personal best day %d", ui.rec.bestScore);
		gr.text(2, 19, buf, r.days < ui.rec.bestScore ? CS_ACCENT : CS_DIM);
		if (r.days < ui.rec.bestScore) gr.text(24, 19, "\xE2\x86\x90 beaten", CS_ACCENT);
	}
	std::snprintf(buf, sizeof(buf), "runs %d   cleared %d   blackholed %d",
	              ui.rec.runs, ui.rec.clears, ui.rec.blackholed);
	gr.text(2, 21, buf, CS_DIM);
	if (r.bestGrade >= 125)
		gr.text(2, 23, "125/125 -- Outstanding project!", CS_BRIGHT);

	gr.box(52, 17, 52, 8, CS_DIM, "WHAT WOULD HAVE BEEN FASTER", CS_BRIGHT);
	const int lost = r.days - r.perfectDays;
	if (lost <= 0) {
		gr.textClipped(54, 18, 48, "Nothing. That was the optimal line.", CS_BRIGHT);
		gr.textClipped(54, 19, 48, "Try a different project order next time.", CS_DIM);
	} else {
		std::snprintf(buf, sizeof(buf), "%d day%s spent finding out which bug was which.",
		              lost, lost == 1 ? "" : "s");
		gr.textClipped(54, 18, 48, buf, CS_NORMAL);
		gr.textClipped(54, 20, 48, "Every wrong command rules a category out --", CS_DIM);
		gr.textClipped(54, 21, 48, "so it is never wasted, only slower.", CS_DIM);
		gr.textClipped(54, 23, 48, "Levelling the skill you use most saves the most.",
		               CS_DIM);
	}

	drawEvaluation(ui, 0, 25, COLS, 8);
	gr.text(2, 33, "Score is the day you finished. Lower is better.", CS_DIM);
	gr.text(2, 34, CAN_QUIT ? "[R] run it again      [Q] quit" : "[R] run it again", CS_BRIGHT);
	ui.hit(0, 33, 40, 3, "r");
}

static void drawBlackhole(Ui &ui) {
	CellGrid &gr = ui.grid;
	drawBig(gr, 22, 8, "BLACKHOLED", CS_ACCENT);
	const std::string line = ui.loginBuf + " has been absorbed by the Black Hole.";
	gr.text((COLS - CellGrid::visualWidth(line)) / 2, 16, line, CS_ACCENT);
	char buf[128];
	std::snprintf(buf, sizeof(buf), "day %d of %d, with %d project%s unfinished",
	              ui.game.record().days, ui.game.deadline(),
	              static_cast<int>(ui.game.projectsRemaining().size()),
	              ui.game.projectsRemaining().size() == 1 ? "" : "s");
	gr.text((COLS - CellGrid::visualWidth(buf)) / 2, 18, buf, CS_DIM);
	std::snprintf(buf, sizeof(buf), "the best possible line this run was day %d",
	              ui.game.record().perfectDays);
	gr.text((COLS - CellGrid::visualWidth(buf)) / 2, 19, buf, CS_GHOST);
	std::snprintf(buf, sizeof(buf), "runs %d   cleared %d   blackholed %d",
	              ui.rec.runs, ui.rec.clears, ui.rec.blackholed);
	gr.text((COLS - CellGrid::visualWidth(buf)) / 2, 22, buf, CS_GHOST);
	gr.text((COLS - 30) / 2, 26, CAN_QUIT ? "[R] run it again      [Q] quit" : "        [R] run it again", CS_BRIGHT);
	ui.hit((COLS - 30) / 2 - 2, 25, 34, 3, "r");
}

// ============================================================================
//  Compose + blit
// ============================================================================

static void compose(Ui &ui) {
	ui.grid.clear();
	ui.targets.clear();
	switch (ui.game.phase()) {
		case PHASE_LOGIN:           drawLogin(ui);          break;
		case PHASE_BOOT:            drawBoot(ui);           break;
		case PHASE_MILESTONE_START: drawMilestoneStart(ui); break;
		case PHASE_PROJECT_SELECT:  drawProjectSelect(ui);  break;
		case PHASE_ENCOUNTER:       drawEncounter(ui);      break;
		case PHASE_UPGRADE:         drawUpgrade(ui);        break;
		case PHASE_RUN_SUMMARY:     drawSummary(ui);        break;
		case PHASE_BLACKHOLE:       drawBlackhole(ui);      break;
	}
	drawBezel(ui.grid);
}

static void blit(Ui &ui, const Font &font, float shakeX, float shakeY) {
	ClearBackground(kBezel);
	const int px = static_cast<int>(shakeX), py = static_cast<int>(shakeY);
	DrawRectangle(px, py, COLS * CELLW, ROWS * CELLH, kBackground);

	for (int y = 0; y < ROWS; ++y) {
		for (int x = 0; x < COLS; ++x) {
			const Cell &c = ui.grid.at(x, y);
			if (c.glyph == ' ' || c.glyph == 0) continue;
			const Vector2 pos = { static_cast<float>(px + x * CELLW),
			                      static_cast<float>(py + y * CELLH) };
			Color col = kPalette[c.style];
			// Phosphor bloom, but only where the eye is meant to go -- cheap,
			// and it keeps body text crisp.
			if (c.style == CS_BRIGHT || c.style == CS_ACCENT) {
				Color halo = col;
				halo.a = 46;
				for (int d = 0; d < 4; ++d) {
					const Vector2 o = { pos.x + (d == 0 ? -1.f : d == 1 ? 1.f : 0.f),
					                    pos.y + (d == 2 ? -1.f : d == 3 ? 1.f : 0.f) };
					DrawTextCodepoint(font, c.glyph, o, FONTSIZE, halo);
				}
			}
			DrawTextCodepoint(font, c.glyph, pos, FONTSIZE, col);
		}
	}

	// Scanlines and a soft vignette: the two cheapest things that say CRT.
	if (!ui.reducedMotion) {
		const Color line = { 0, 0, 0, 38 };
		for (int y = 0; y < ROWS * CELLH; y += 3)
			DrawRectangle(0, y, COLS * CELLW, 1, line);
	}
	for (int i = 0; i < 12; ++i) {
		const unsigned char a = static_cast<unsigned char>(40 - i * 3);
		const Color v = { 0, 0, 0, a };
		DrawRectangleLines(i, i, COLS * CELLW - i * 2, ROWS * CELLH - i * 2, v);
	}
}

// ============================================================================
//  Input
// ============================================================================

struct Keys {
	std::string chars;   // printable, lowercased
	bool enter = false, backspace = false, up = false, down = false;
	bool left = false, right = false, space = false, escape = false;
};

static Keys keysFor(const std::string &name) {
	Keys k;
	if (name == "Enter") k.enter = true;
	else k.chars = name;
	return k;
}

// Every press becomes its own Keys, read from raylib's queues rather than from
// key state: a tap that starts and ends between two frames still counts.
static std::vector<Keys> gatherKeys(Ui &ui, const std::string &script,
                                    size_t &scriptPos, bool scripted) {
	std::vector<Keys> out;
	if (scripted) {
		if (scriptPos < script.size()) {
			Keys k;
			const char c = script[scriptPos++];
			if      (c == '.')  { /* a deliberate pause */ }
			else if (c == '\n') k.enter = true;
			else if (c == '_')  k.space = true;
			else                k.chars.push_back(c);
			out.push_back(k);
		}
		return out;
	}
	int c;
	while ((c = GetKeyPressed()) != 0) {
		Keys k;
		if      (c == KEY_ENTER || c == KEY_KP_ENTER) k.enter = true;
		else if (c == KEY_BACKSPACE) k.backspace = true;
		else if (c == KEY_UP)        k.up = true;
		else if (c == KEY_DOWN)      k.down = true;
		else if (c == KEY_LEFT)      k.left = true;
		else if (c == KEY_RIGHT)     k.right = true;
		else if (c == KEY_SPACE)     k.space = true;
		else if (c == KEY_ESCAPE)    k.escape = true;
		else continue;
		out.push_back(k);
	}
	while ((c = GetCharPressed()) != 0) {
		if (c < 32 || c >= 127) continue;
		Keys k;
		k.chars.push_back(static_cast<char>(c));
		out.push_back(k);
	}

	std::string clicked;
	while (!(clicked = platformPopClick()).empty()) out.push_back(keysFor(clicked));
#if !defined(PLATFORM_WEB)
	if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
		const int mx = static_cast<int>(GetMousePosition().x) / CELLW;
		const int my = static_cast<int>(GetMousePosition().y) / CELLH;
		for (size_t i = ui.targets.size(); i-- > 0;) {
			const Target &t = ui.targets[i];
			if (mx >= t.x && mx < t.x + t.w && my >= t.y && my < t.y + t.h) {
				out.push_back(keysFor(t.key));
				break;
			}
		}
	}
#else
	(void)ui;
#endif
	return out;
}

static void handleInput(Ui &ui, const Keys &k, bool &quit) {
	for (size_t i = 0; i < k.chars.size(); ++i) {
		const char c = static_cast<char>(::tolower(k.chars[i]));
		if (c == 'm' && ui.game.phase() != PHASE_LOGIN) {
			ui.reducedMotion = !ui.reducedMotion;
			return;
		}
	}
	if (k.space && ui.revealing()) { ui.skipReveal(); return; }

	switch (ui.game.phase()) {
		case PHASE_LOGIN: {
			std::string &buf = ui.onPassword ? ui.passBuf : ui.loginBuf;
			for (size_t i = 0; i < k.chars.size(); ++i)
				if (buf.size() < 24) buf.push_back(k.chars[i]);
			if (k.backspace && !buf.empty()) buf.pop_back();
			if (k.enter) {
				if (!ui.onPassword) {
					if (ui.loginBuf.empty()) ui.loginBuf = "student";
					// The one-time gag. (spec 7)
					if (!ui.rootGagShown && sanitiseUser(ui.loginBuf) == "root") {
						ui.loginNotice = "root login is disabled. nice try.";
						ui.rootGagShown = true;
						ui.loginBuf.clear();
						return;
					}
					ui.loginBuf = sanitiseUser(ui.loginBuf);
					loadSave(ui.loginBuf, ui.rec);
					ui.onPassword = true;
				} else {
					ui.startRun();      // phase becomes PHASE_BOOT
					ui.bootTime_ = 0.0f;
				}
			}
			break;
		}
		case PHASE_BOOT:
			if (k.enter || k.space) {
				if (ui.bootTime_ < 1.2f) ui.bootTime_ = 99.0f; // skip the sequence
				else ui.game.dismissBoot();
			}
			break;
		case PHASE_MILESTONE_START:
			if (k.enter || k.space) ui.game.beginMilestone();
			break;
		case PHASE_PROJECT_SELECT: {
			const int n = static_cast<int>(ui.game.projectsRemaining().size());
			if (k.up)   ui.menuIndex = (ui.menuIndex + n - 1) % n;
			if (k.down) ui.menuIndex = (ui.menuIndex + 1) % n;
			for (size_t i = 0; i < k.chars.size(); ++i) {
				const int d = k.chars[i] - '1';
				if (d >= 0 && d < n) {
					Action a; a.kind = ACT_SELECT_PROJECT;
					a.project = ui.game.projectsRemaining()[d];
					ui.doAction(a);
					return;
				}
			}
			if (k.enter) {
				Action a; a.kind = ACT_SELECT_PROJECT;
				a.project = ui.game.projectsRemaining()[ui.menuIndex];
				ui.doAction(a);
			}
			break;
		}
		case PHASE_ENCOUNTER: {
			const EncounterState &e = ui.game.encounter();
			if (k.left || k.right) {
				for (int b = 0; b < e.bugCount; ++b) {
					const int cand = (ui.targetBug + 1 + b) % e.bugCount;
					if (!e.bugs[cand].fixed) { ui.targetBug = cand; break; }
				}
			}
			for (size_t i = 0; i < k.chars.size(); ++i) {
				const char c = static_cast<char>(::tolower(k.chars[i]));
				if (c >= '1' && c <= '0' + e.bugCount) {
					const int b = c - '1';
					if (!e.bugs[b].fixed) ui.targetBug = b;
				} else if (c == 'v' || c == 'g' || c == 's') {
					Action a; a.kind = ACT_COMMAND; a.bug = ui.targetBug;
					a.tool = (c == 'v') ? TOOL_VALGRIND : (c == 'g') ? TOOL_GDB : TOOL_STRACE;
					ui.doAction(a);
					return;
				} else if (c == 'e') {
					Action a; a.kind = ACT_EVALUATE;
					ui.doAction(a);
					return;
				}
			}
			break;
		}
		case PHASE_UPGRADE: {
			std::vector<int> avail;
			for (int c = 0; c < CAT_COUNT; ++c)
				if (ui.game.stats().level[c] < ui.game.config().maxLevel) avail.push_back(c);
			const int n = static_cast<int>(avail.size());
			if (n == 0) break;
			if (k.up)   ui.menuIndex = (ui.menuIndex + n - 1) % n;
			if (k.down) ui.menuIndex = (ui.menuIndex + 1) % n;
			for (size_t i = 0; i < k.chars.size(); ++i) {
				const int d = k.chars[i] - '1';
				if (d >= 0 && d < n) {
					Action a; a.kind = ACT_UPGRADE; a.skill = avail[d];
					ui.doAction(a);
					return;
				}
			}
			if (k.enter) {
				Action a; a.kind = ACT_UPGRADE; a.skill = avail[ui.menuIndex];
				ui.doAction(a);
			}
			break;
		}
		case PHASE_RUN_SUMMARY:
		case PHASE_BLACKHOLE:
			for (size_t i = 0; i < k.chars.size(); ++i) {
				const char c = static_cast<char>(::tolower(k.chars[i]));
				if (c == 'r') { ui.seed++; ui.startRun(); ui.bootTime_ = 99.0f; return; }
				if (c == 'q' && CAN_QUIT) { quit = true; return; }
			}
			if (k.escape && CAN_QUIT) quit = true;
			break;
	}
}

// ============================================================================

// The browser drives frames through a callback rather than a while loop, so
// everything the loop touches lives here instead of on runApp's stack.
struct AppRuntime {
	Ui          ui;
	Font        font;
	std::string screenshot, script;
	size_t      scriptPos    = 0;
	int         frameLimit   = 0;
	int         frame        = 0;
	bool        scripted     = false;
	bool        report       = false;
	bool        quit         = false;
	bool        savedThisRun = false;
};

static AppRuntime *gApp = nullptr;

// What the page (and the browser tests) may know about the game.
static void publish(Ui &ui) {
	static const char *kPhase[] = {"login", "boot", "milestone", "select",
	                               "encounter", "upgrade", "summary", "blackhole"};
	platformPublish(kPhase[ui.game.phase()], ui.seed, ui.rec.runs, ui.game.day(),
	                ui.targets, COLS, ROWS);
}

static void frameStep() {
	AppRuntime &A = *gApp;
	Ui &ui = A.ui;

	const float dt = A.scripted ? (1.0f / 60.0f) : GetFrameTime();
	ui.blink_ = std::fmod(ui.blink_ + dt, 1.0f);
	if (ui.game.phase() == PHASE_BOOT) ui.bootTime_ += dt;
	ui.advanceReveal(dt);
	if (ui.shake_ > 0.0f) ui.shake_ = std::max(0.0f, ui.shake_ - dt * 26.0f);

	if (!A.scripted || (A.frame % 2 == 0)) {
		const std::vector<Keys> keys = gatherKeys(ui, A.script, A.scriptPos, A.scripted);
		for (size_t i = 0; i < keys.size(); ++i) handleInput(ui, keys[i], A.quit);
	}

	if (ui.game.runOver() && !A.savedThisRun) {
		ui.finishRunIntoSave();
		A.savedThisRun = true;
	}
	if (!ui.game.runOver()) A.savedThisRun = false;

	float sx = 0.0f, sy = 0.0f;
	if (ui.shake_ > 0.0f) {
		sx = static_cast<float>((GetRandomValue(-100, 100) / 100.0f) * ui.shake_);
		sy = static_cast<float>((GetRandomValue(-100, 100) / 100.0f) * ui.shake_);
	}

	compose(ui);
	publish(ui);
	BeginDrawing();
	blit(ui, A.font, sx, sy);
	EndDrawing();

	A.frame++;
	if (A.frameLimit && A.frame >= A.frameLimit) {
		if (!A.screenshot.empty()) TakeScreenshot(A.screenshot.c_str());
		A.quit = true;
	}
}

// DejaVu Sans Mono is the reference face, but any monospace with box-drawing
// glyphs will do.  Tried in order so a local build works without setup.
static Font loadTerminalFont(const std::vector<int> &cps) {
	static const char *kPaths[] = {
#if defined(PLATFORM_WEB)
		"font.ttf",
#endif
		"assets/DejaVuSansMono.ttf",
		"/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
		"/usr/share/fonts/TTF/DejaVuSansMono.ttf",
		"/Library/Fonts/DejaVuSansMono.ttf",
		"/System/Library/Fonts/Menlo.ttc",
		"C:/Windows/Fonts/consola.ttf",
	};
	for (size_t i = 0; i < sizeof(kPaths) / sizeof(kPaths[0]); ++i) {
		Font f = LoadFontEx(kPaths[i], FONTSIZE,
		                    const_cast<int *>(cps.data()), static_cast<int>(cps.size()));
		if (f.texture.id != 0) return f;
	}
	return GetFontDefault();
}

int runApp(int argc, char **argv) {
	static AppRuntime app;
	gApp = &app;
	Ui &ui = app.ui;

	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if      (a == "--seed"       && i + 1 < argc) ui.seed = std::strtoull(argv[++i], nullptr, 10);
		else if (a == "--user"       && i + 1 < argc) { ui.loginBuf = argv[++i];
		                                                ui.onPassword = true; }
		else if (a == "--screenshot" && i + 1 < argc) app.screenshot = argv[++i];
		else if (a == "--frames"     && i + 1 < argc) app.frameLimit = std::atoi(argv[++i]);
		else if (a == "--script"     && i + 1 < argc) { app.script = argv[++i];
		                                                app.scripted = true;
		                                                ui.reducedMotion = true; }
		else if (a == "--deadline"   && i + 1 < argc) ui.cfg.milestoneDeadline = std::atoi(argv[++i]);
		else if (a == "--reduced-motion")             ui.reducedMotion = true;
		else if (a == "--report")                     app.report = true;
	}

	SetTraceLogLevel(LOG_ERROR);
#if !defined(PLATFORM_WEB)
	SetConfigFlags(FLAG_WINDOW_HIGHDPI);
#endif
	InitWindow(COLS * CELLW, ROWS * CELLH, "codam :: milestone 1");
#if !defined(PLATFORM_WEB)
	// Not on the web: there it makes raylib sleep mid-frame, and presses that
	// arrive during the sleep are thrown away.  The browser paces the loop.
	SetTargetFPS(60);
#endif
	SetExitKey(0);

	// ASCII plus the box-drawing and geometric shapes the UI is built from.
	std::vector<int> cps;
	for (int c = 32; c < 127; ++c) cps.push_back(c);
	cps.push_back(0x00B7);
	for (int c = 0x2190; c <= 0x2193; ++c) cps.push_back(c);
	for (int c = 0x2500; c <= 0x257F; ++c) cps.push_back(c);
	for (int c = 0x2580; c <= 0x259F; ++c) cps.push_back(c);
	for (int c = 0x25A0; c <= 0x25CF; ++c) cps.push_back(c);
	cps.push_back(0x2014);
	app.font = loadTerminalFont(cps);
	SetTextureFilter(app.font.texture, TEXTURE_FILTER_BILINEAR);

	loadSave(ui.loginBuf.empty() ? "student" : ui.loginBuf, ui.rec);

#if defined(PLATFORM_WEB)
	emscripten_set_main_loop(frameStep, 0, 1);
#else
	while (!WindowShouldClose() && !app.quit) frameStep();

	UnloadFont(app.font);
	CloseWindow();
	if (app.report) {
		static const char *kPhase[] = {"login", "boot", "milestone", "select",
		                               "encounter", "upgrade", "summary", "blackhole"};
		std::printf("phase=%s day=%d cleared=%d days=%d perfect=%d grade=%d\n",
		            kPhase[ui.game.phase()], ui.game.day(),
		            ui.game.record().cleared ? 1 : 0, ui.game.record().days,
		            ui.game.record().perfectDays, ui.game.record().bestGrade);
	}
#endif
	return 0;
}

} // namespace codam

int main(int argc, char **argv) { return codam::runApp(argc, argv); }
