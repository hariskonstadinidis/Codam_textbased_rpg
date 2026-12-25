#pragma once

// ============================================================================
//  What the interface remembers between frames, and the small drawing helpers
//  every program shares.
// ============================================================================

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "../core/engine.h"
#include "../core/save.h"
#include "art.h"
#include "cellgrid.h"
#include "platform.h"
#include "settings.h"

namespace codam {

// Programs that can be opened over whatever the run is doing.  The rest of the
// OS (mail at the briefing, projects, terminal, skills) follows the game phase.
// APP_DESK is the bare desktop: no window open.  Phones do not have one.
enum App { APP_NONE, APP_DESK, APP_MAIL, APP_README, APP_SETTINGS, APP_RECORDS,
           APP_INTRA, APP_TERMINAL, APP_SKILLS, APP_LOCKER };

struct Rect { int x, y, w, h; };

// What does not fit a grid of characters -- pictures, headlines, ruled lines --
// is laid over it, in the same units (cells across, rows down) but at any point.
enum DrawKind { D_TEXT, D_BIG, D_SPRITE, D_ICON, D_LINE, D_DASH, D_FILL, D_MENUBAR };

// The three sizes of free text.
static const float TEXT_SMALL = 0.72f, TEXT_BODY = 1.0f, TEXT_LARGE = 1.18f;
struct Draw {
	DrawKind      kind;
	float         x, y, w, h;
	CellStyle     style;
	std::string   text;
	const Sprite *art;
};

struct Ui {
	Game        game;
	CellGrid    grid;
	SaveRecord  rec;
	Config      cfg;
	Settings    set;

	// login
	std::string loginBuf, passBuf;
	bool        onPassword   = false;
	bool        rootGagShown = false;
	std::string loginNotice;

	// selection
	int  targetBug = 0;
	int  menuIndex = 0;
	App  app       = APP_NONE;
	int  icon      = 1; // the selected one on the desktop
	int  menu      = 0; // the open menu, counted from 1
	int  menuPos   = 0;
	int  gearPos   = 0; // the item selected in the gear locker
	std::string gearSays; // what the last purchase or change did
	int  gearForced = -1; // --gear: this loadout, whatever the save says
	int  deadlineForced = 0; // --deadline
	bool sure      = false; // daily rules: the next command calls the bug's type
	bool tips      = false; // the terminal explains its commands
	int  lockedFolder = 0; // the milestone just refused, 0 for none

	// presentation
	size_t logShown_  = 0;
	int    revealCol_ = 0;
	float  revealAcc_ = 0.0f;
	float  shake_     = 0.0f;
	float  blink_     = 0.0f;
	float  bootTime_  = 0.0f;
	float  zoom_      = 0.0f; // 1 to 0 while a program opens from its icon
	Rect   zoomFrom   = {0, 0, 0, 0};
	Rect   cards[8]   = {};   // where each project was drawn
	bool   scripted   = false;
	bool   forceStill = false; // --reduced-motion, --script, or the OS asks

	uint64_t   seed = 1;
	RunOutcome outcome; // what the finished run changed in the record

	// Clickable regions, rebuilt on every compose.  A click or tap is turned
	// into the same key press the keyboard would send.
	std::vector<Target> targets;
	std::vector<Draw>   over; // drawn above the grid, in order

	Ui() : grid(93, 25) {}

	bool still() const { return forceStill || set.reducedMotion; }
	bool narrow() const { return grid.cols() < 60; }
	// How many cells wide a square one row high is.
	float rowCells() const { return narrow() ? 2.0f : 1.7f; }

	void hit(int x, int y, int w, int h, const char *key) {
		targets.push_back(Target{key, x, y, w, h});
	}
	// Each letter is `size` cells wide; the row it is centred in is always one high.
	void text(float x, float y, const std::string &s, CellStyle st, float size = TEXT_BODY) {
		over.push_back(Draw{D_TEXT, x, y, size, 1, st, s, nullptr});
	}
	// Pixel letters `h` rows tall.
	void big(float x, float y, float h, const std::string &s, CellStyle st) {
		over.push_back(Draw{D_BIG, x, y, 0, h, st, s, nullptr});
	}
	void art(const Sprite &a, float x, float y, float w, CellStyle st) {
		over.push_back(Draw{D_SPRITE, x, y, w, 0, st, "", &a});
	}
	// Centred on a point, in whole screen pixels so that it stays sharp.
	void pic(const Sprite &a, float cx, float cy, CellStyle st) {
		over.push_back(Draw{D_ICON, cx, cy, 0, 0, st, "", &a});
	}
	void line(float x0, float y0, float x1, float y1, CellStyle st, bool dashed = false) {
		over.push_back(Draw{dashed ? D_DASH : D_LINE, x0, y0, x1 - x0, y1 - y0, st, "", nullptr});
	}
	void frame(float x0, float y0, float x1, float y1, CellStyle st) {
		line(x0, y0, x1, y0, st); line(x0, y1, x1, y1, st);
		line(x0, y0, x0, y1, st); line(x1, y0, x1, y1, st);
	}
	void area(float x, float y, float w, float h, CellStyle st) {
		over.push_back(Draw{D_FILL, x, y, w, h, st, "", nullptr});
	}
	void hit(const Rect &r, const char *key) { hit(r.x, r.y, r.w, r.h, key); }

	// --- log/typewriter ---------------------------------------------------
	bool revealing() const { return logShown_ < game.log().size(); }
	void skipReveal() { logShown_ = game.log().size(); revealCol_ = 0; }

	// Returns how many visible (non-space) characters appeared this frame.
	int advanceReveal(float dt) {
		if (!revealing()) return 0;
		if (still()) { skipReveal(); return 0; }
		int typed = 0;
		revealAcc_ += dt * 450.0f; // characters per second
		while (revealAcc_ >= 1.0f && revealing()) {
			revealAcc_ -= 1.0f;
			const std::string &line = game.log()[logShown_].text;
			const std::vector<int> cps = CellGrid::decode(line);
			if (revealCol_ >= static_cast<int>(cps.size())) { logShown_++; revealCol_ = 0; }
			else { if (cps[revealCol_] != ' ') ++typed; revealCol_++; }
		}
		if (!revealing()) revealAcc_ = 0.0f;
		return typed;
	}

	void bump(float mag) { if (!still()) shake_ = std::max(shake_, mag); }

	// --- actions ----------------------------------------------------------
	Loadout loadout() const { return gearForced >= 0 ? Loadout(static_cast<uint32_t>(gearForced)) : loadoutOf(rec); }
	// The locker is open between runs only: gear is chosen before a run is played.
	bool canGear() const {
		const Phase p = game.phase();
		return !cfg.newCombat && (p == PHASE_MILESTONE_START || p == PHASE_RUN_SUMMARY || p == PHASE_BLACKHOLE);
	}
	bool newGear() const { return !cfg.newCombat && canAffordAnyEquipment(rec); }

	// Buys the selected item, or puts it on or off.
	void useGear() {
		const EquipmentDefinition &d = equipmentDef(gearPos);
		if (buyEquipment(rec, gearPos)) gearSays = std::string("Yours, and equipped: ") + d.shortName + ".";
		else if (toggleEquipment(rec, gearPos))
			gearSays = std::string(d.shortName) + (loadoutOf(rec).has(gearPos) ? " is on." : " is off.");
		else {
			gearSays = "You need " + std::to_string(d.cost - rec.evalPoints) + " more EP. Every run pays, lost ones too.";
			return;
		}
		storeSave(loginBuf, rec, saveGame());
		if (game.phase() != PHASE_MILESTONE_START) return;
		game.startRun(loginBuf, seed, cfg, loadout()); // the same run, with this gear
		game.dismissBoot();
		skipReveal();
	}

	// The next command would be a call (daily rules).
	bool calling() const { return sure && game.canCall(targetBug); }
	// What a hit with command `t` does now, on the bug aimed at.
	int power(int t) const {
		const bool known = game.knownFirst(targetBug) && bugDef(game.encounter().bugs[targetBug].def).category == t;
		return game.progressFor(t) + (known || (calling() && game.canCall(targetBug, t)) ? cfg.callPay : 0);
	}

	// Follows the switch in the settings.  Each set of rules has a record of its
	// own, gear included: a score only means something against its own rules.
	bool rulesDiffer() const { return !cfg.newCombat && cfg.dailyBoost != set.daily; }
	void takeRules() {
		if (!rulesDiffer()) return;
		cfg = set.daily ? dailyConfig() : Config();
		if (deadlineForced) cfg.milestoneDeadline = deadlineForced;
		loadSave(loginBuf.empty() ? "student" : loginBuf, rec, saveGame());
	}
	void switchRules() {
		if (cfg.newCombat) return;
		set.daily = !set.daily;
		set.store();
		if (game.phase() != PHASE_MILESTONE_START) return; // from the next run on
		takeRules();
		game.startRun(loginBuf, seed, cfg, loadout());
		game.dismissBoot();
		skipReveal();
	}

	void startRun() {
		takeRules();
		game.startRun(loginBuf, seed, cfg, loadout());
		logShown_ = 0;
		revealCol_ = 0;
		targetBug = 0;
		menuIndex = 0;
		app = APP_DESK; // with the new mail waiting
		icon = 1;
		menu = 0;
		outcome = RunOutcome();
	}

	// Straight back to the first choice: this player has seen the boot and mail.
	void runAgain() {
		seed++;
		startRun();
		bootTime_ = 99.0f;
		game.dismissBoot();
		game.beginMilestone();
		app = APP_NONE;
	}

	void doAction(const Action &a) {
		// A keypress during the typewriter both skips it and does the thing.
		// Waiting for an animation to finish before you may decide is exactly
		// what the brief forbids. (spec 9)
		if (revealing()) skipReveal();
		const int before = game.day();
		if (!game.apply(a)) return;
		if (game.day() != before) bump(a.kind == ACT_COMMAND ? 3.0f : 5.0f);
		if (game.phase() == PHASE_BLACKHOLE) bump(14.0f);
		lockedFolder = 0;
		tips = sure = false;
		if (a.kind == ACT_SELECT_PROJECT) { // a new board: aim at a bug that can be worked on
			zoom_ = still() ? 0.0f : 1.0f;
			zoomFrom = cards[a.project];
			targetBug = game.hiddenBy(0) > 0 ? game.hiddenBy(0) : 0;
		}
		// Keep the target on something that still needs work.
		if (game.phase() == PHASE_ENCOUNTER && game.encounter().bugs[targetBug].fixed) {
			for (int b = 0; b < game.openBugs(); ++b)
				if (!game.encounter().bugs[b].fixed) { targetBug = b; break; }
		}
		menuIndex = 0;
	}

	// The bug [D] would hack: the one aimed at, else the one that can be.
	int hackTarget() const {
		if (game.canHack(targetBug)) return targetBug;
		for (int b = 0; b < game.encounter().bugCount; ++b) if (game.canHack(b)) return b;
		return -1;
	}

	// Every set of rules keeps its own record.
	const char *saveGame() const { return cfg.newCombat ? kNewCombat : cfg.dailyBoost ? kDaily : ""; }

	void finishRunIntoSave() {
		outcome = applyRun(rec, game.record());
		storeSave(loginBuf, rec, saveGame());
	}
};

// ============================================================================
//  Small helpers
// ============================================================================

inline std::string fmt(const char *f, int a, int b = 0, int c = 0) {
	char buf[160];
	std::snprintf(buf, sizeof(buf), f, a, b, c);
	return buf;
}

inline std::string bugsPhrase(const Config &cfg) {
	static const char *kWord[] = {"no bugs", "one bug", "two bugs", "three bugs", "four bugs"};
	return kWord[std::max(0, std::min(cfg.bugsPerBoard, 4))];
}

// What the clock counts: days, or commands in the new combat.
inline std::string timeWord(const Game &g, int n) {
	return std::string(g.newCombat() ? "command" : "day") + (n == 1 ? "" : "s");
}
inline std::string timeOf(const Game &g, int n) { return fmt("%d ", n) + timeWord(g, n); }

// Body text never runs wider than 80 columns, however wide the window is.
inline int textWidth(int w) { return std::min(w, 80); }

// Wraps `s` into the rect from row `y` down.  Returns the first free row.
inline int para(CellGrid &gr, const Rect &r, int y, const std::string &s,
                CellStyle st, int indent = 0) {
	std::vector<std::string> lines;
	const int w = textWidth(r.w - indent);
	// A line that fits keeps its spacing (tables); wrapping would collapse it.
	if (CellGrid::visualWidth(s) <= w) lines.push_back(s);
	else CellGrid::wrap(s, w, lines);
	for (size_t i = 0; i < lines.size() && y < r.y + r.h; ++i)
		gr.textClipped(r.x + indent, y++, r.w - indent, lines[i], st);
	return y;
}

inline std::string upper(std::string s) {
	for (size_t i = 0; i < s.size(); ++i)
		if (s[i] >= 'a' && s[i] <= 'z') s[i] = static_cast<char>(s[i] - 32);
	return s;
}

// A button: framed, at least three rows so a thumb can hit it.
inline void button(Ui &ui, const Rect &r, std::string label, const char *key,
                   bool strong = false, bool dead = false) {
	CellGrid &gr = ui.grid;
	gr.box(r.x, r.y, r.w, r.h, dead ? CS_GHOST : strong ? CS_BRIGHT : CS_DIM);
	// Capitals on a wide screen, like the legends on the machine's own keys.
	if (!ui.narrow()) label = upper(label);
	const int tw = std::min(CellGrid::visualWidth(label), r.w - 2);
	gr.textClipped(r.x + (r.w - tw) / 2, r.y + r.h / 2, r.w - 2, label,
	               dead ? CS_GHOST : strong ? CS_BRIGHT : CS_NORMAL);
	ui.hit(r, key);
}

} // namespace codam
