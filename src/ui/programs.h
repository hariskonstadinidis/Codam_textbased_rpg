#pragma once

// ============================================================================
//  The programs.  Every activity of the run lives in one of these.
// ============================================================================

#include <cstring>

#include "chrome.h"

namespace codam {

// --- shared pieces -----------------------------------------------------------

// Day counter and deadline bar.  Returns the next free row.
inline int drawDeadline(Ui &ui, const Rect &r, int y) {
	CellGrid &gr = ui.grid;
	const Game &g = ui.game;
	const bool panic = g.daysLeft() <= 2;
	const CellStyle st = panic ? CS_ACCENT : CS_DIM;
	const bool slim = ui.narrow();
	int x = gr.text(r.x, y, slim ? g.newCombat() ? (panic ? "!! " : "") : (panic ? "!! " : "DAY ")
	                             : (panic ? "!! DEADLINE " : "DEADLINE "), st);
	const bool fast = slim && g.boostToday() >= 0; // a phone has no status line to say it in
	const int barW = std::min(g.deadline(), fast ? 7 : slim ? 11 : 16);
	const int filled = std::min(barW, g.day() * barW / std::max(1, g.deadline()));
	gr.bar(x, y, barW, filled, panic ? CS_ACCENT : CS_NORMAL, CS_GHOST);
	x += barW + 1;
	if (g.newCombat()) gr.text(x, y, fmt(slim ? "%d cmds" : "%d commands left", g.daysLeft()), panic ? CS_ACCENT : CS_BRIGHT);
	else gr.text(x, y, fmt(slim ? "%d/%d" : "day %d/%d", std::min(g.day() + 1, g.deadline()),
	                  g.deadline()),
	        panic ? CS_ACCENT : CS_BRIGHT);
	const int left = static_cast<int>(g.projectsRemaining().size());
	const std::string rest = fast ? toolCommand(g.boostToday()) + fmt(" +%d", g.config().boostPay) : fmt(ui.narrow() ? "%d left" : left == 1 ? "%d project left"
	                             : "%d projects left", left);
	gr.text(r.x + r.w - CellGrid::visualWidth(rest), y, rest, fast ? CS_BRIGHT : CS_DIM);
	++y;
	if (slim && g.lost()) { // a wide screen says it in the status line
		const std::string end = "!! CANNOT BE WON: TAP TO END";
		gr.fill(r.x, y, r.w, 1, ' ', CS_BAR);
		gr.textClipped(r.x + std::max(0, (r.w - CellGrid::visualWidth(end)) / 2), y, r.w, end, CS_BAR);
		ui.hit(r.x, y - 1, r.w, 2, "x");
		++y;
	}
	return y;
}

// Where a finished run's days went.
inline std::string dayStory(const Game &g) {
	const RunRecord &r = g.record();
	std::string s = fmt("%d fixing, %d ruling things out", r.daysFixing, r.daysRuling);
	if (r.daysFailed) s += fmt(r.daysFailed == 1 ? ", %d failed evaluation" : ", %d failed evaluations", r.daysFailed);
	if (r.stolen) s += fmt(", %d stolen", r.stolen);
	s = timeOf(g, r.days) + ": " + s + ".";
	if (r.calls) s += fmt(" Called %d, %d right.", r.calls, r.callsRight);
	if (r.hacks) s += fmt(r.hacks == 1 ? " %d hack, %d caught." : " %d hacks, %d caught.", r.hacks, r.hacksCaught);
	if (r.spreadWork) s += fmt(g.newCombat() ? " Bugs grew by %d." : " Spreading added %d work.", r.spreadWork);
	return s;
}

struct Mix { int count[CAT_COUNT] = {0, 0, 0}; int size = 0, best = 0; bool even = false; };

inline Mix mixOf(const ProjectDefinition &pd) {
	Mix m;
	m.size = pd.bugPoolSize;
	for (int k = 0; k < pd.bugPoolSize; ++k) m.count[bugDef(pd.bugPool[k]).category]++;
	for (int c = 1; c < CAT_COUNT; ++c) if (m.count[c] > m.count[m.best]) m.best = c;
	m.even = m.count[0] == m.count[1] && m.count[1] == m.count[2];
	return m;
}

inline std::string mostly(const ProjectDefinition &pd) {
	const Mix m = mixOf(pd);
	if (m.even) return "an even mix of all three";
	std::string out = "mostly ";
	bool first = true;
	for (int c = 0; c < CAT_COUNT; ++c) {
		if (m.count[c] != m.count[m.best]) continue;
		if (!first) out += " and ";
		first = false;
		out += std::string(categoryTag(c)) + " " + categoryGlyph(c);
	}
	return out;
}

// Pixel letters `h` rows tall, centred.  A letter is as wide as it is tall, and
// a row is about 1.7 cells wide on a desk and 2 on a phone.
inline void headline(Ui &ui, float y, float h, const std::string &s, CellStyle st) {
	const float w = h * s.size() * ui.rowCells();
	ui.big((ui.grid.cols() - w) / 2, y, h, s, st);
}

// The top of a page on a wide screen: what this is, and the days that are left.
// Returns the first free row.
inline int pageHead(Ui &ui, const Rect &r, const std::string &title) {
	ui.big(r.x + 0.2f, r.y + 0.25f, 1.25f, "> " + title, CS_BRIGHT);
	const int left = ui.game.daysLeft();
	const std::string days = upper(timeOf(ui.game, left)) + " REMAINING";
	const float x = r.x + r.w - CellGrid::visualWidth(days) - 3;
	ui.text(x - 3, r.y + 0.4f, "//", CS_DIM);
	ui.text(x, r.y + 0.4f, days, CS_ACCENT);
	ui.text(r.x + r.w - 2, r.y + 0.4f, "//", CS_DIM);
	ui.line(r.x, r.y + 2, r.x + r.w, r.y + 2, CS_GHOST, true);
	return r.y + 2;
}

// New combat: a command in one breath, its side effect included.
inline std::string combatTip(const Ui &ui, int t) {
	const bool two = ui.game.stats().level[t] >= 2;
	const std::string kind = std::string(categoryTag(t)) + ". Also ";
	if (t == TOOL_VALGRIND) return kind + (two ? "takes 1 shield or growth off both." : "takes 1 shield or growth off.");
	if (t == TOOL_GDB)      return kind + (two ? "holds both bugs tonight." : "holds its bug tonight.");
	return kind + (two ? "names every bug; on a named one, 2 on the other." : "names every bug; on a named one, 1 on the other.");
}

// The commands that start at Lv2: "gdb", or "gdb and strace" with .zshrc.
inline std::string sharpTools(const Game &g) {
	std::string s = toolCommand(g.startingSkill());
	if (g.secondStartingSkill() >= 0) s += std::string(" and ") + toolCommand(g.secondStartingSkill());
	return s;
}

// The gear of this run, for the briefing.  Empty without any.
inline std::string threeProjects(const Game &g) {
	return g.daily() ? "Every day one command does 1 more. Sure of a bug? Call it."
	                 : "Three projects. One deadline. You pick the order.";
}

inline std::string gearList(const Game &g) {
	static const char *const kWord[EQ_COUNT] = {"mug", "duck", "headphones", ".zshrc", "monitor", "sanitizer"};
	std::string s;
	for (int i = 0; i < EQ_COUNT; ++i)
		if (g.loadout().has(i)) s += (s.empty() ? "Gear on: " : ", ") + std::string(kWord[i]);
	return s.empty() ? s : s + ".";
}

inline std::string epLine(const Ui &ui) {
	if (ui.narrow()) return fmt("+%d EP, balance %d EP.", ui.game.record().epEarned, ui.rec.evalPoints);
	return fmt(ui.game.record().cleared ? "+%d EP earned. Balance: %d EP." : "+%d EP salvaged. Balance: %d EP.",
	           ui.game.record().epEarned, ui.rec.evalPoints);
}

// "[R] run it again" with the way to the gear locker beside it, across `r`.
inline void endButtons(Ui &ui, const Rect &r) {
	if (!ui.canGear()) { button(ui, r, "[R] run it again", "r", true); return; }
	const int half = r.w / 2;
	const bool slim = half < 18;
	button(ui, Rect{r.x, r.y, half, r.h}, slim ? "[R] again" : "[R] run it again", "r", true);
	button(ui, Rect{r.x + half, r.y, r.w - half, r.h}, ui.newGear() ? "[G] new gear!" : slim ? "[G] gear" : "[G] gear locker", "g", ui.newGear());
}

// The log, typed out, newest at the bottom.
inline void drawConsole(Ui &ui, const Rect &r) {
	CellGrid &gr = ui.grid;
	const std::vector<LogLine> &log = ui.game.log();
	gr.hline(r.x, r.y, r.w, GL_HH, CS_GHOST);
	const int night = ui.game.untilNight();
	if (ui.game.newCombat() && !ui.narrow()) // a phone has it in the title
		gr.text(r.x + 1, r.y, fmt(night == 1 ? " NIGHT FALLS AFTER THE NEXT COMMAND " : " NIGHT FALLS IN %d COMMANDS ", night), night == 1 ? CS_ACCENT : CS_NORMAL);
	else gr.text(r.x + 1, r.y, " OUTPUT ", CS_DIM);
	if (ui.revealing()) {
		const char *skip = ui.narrow() ? " tap to skip " : " [space] skip ";
		gr.text(r.x + r.w - CellGrid::visualWidth(skip) - 1, r.y, skip, CS_DIM);
		ui.hit(r, "Space");
	} else {
		const std::string tip = ui.tips ? " [?] output " : ui.narrow() ? " [?] commands " : " [?] what the commands do ";
		const int w = CellGrid::visualWidth(tip);
		gr.text(r.x + r.w - w - 1, r.y, tip, CS_DIM);
		ui.hit(r.x + r.w - w - 2, r.y, w + 2, 1, "?");
		if (ui.tips) {
			const Rect in{r.x, r.y + 1, r.w, r.h - 1};
			int y = in.y;
			for (int t = 0; t < TOOL_COUNT && y < r.y + r.h; ++t)
				y = para(gr, in, y, std::string(toolCommand(t)) + ": " + (ui.game.newCombat() ? combatTip(ui, t) : !ui.narrow() ? toolTooltip(t)
				         : t == TOOL_VALGRIND ? "check memory, and if the other bug is Memory" : toolLabel(t)), CS_NORMAL);
			return;
		}
	}
	const int innerH = r.h - 1, innerW = textWidth(r.w);

	std::vector<std::pair<std::string, CellStyle> > rows;
	const size_t upto = std::min(ui.logShown_ + 1, log.size());
	const size_t from = (upto > 60) ? upto - 60 : 0;
	for (size_t i = from; i < upto; ++i) {
		std::string t = log[i].text;
		if (i == ui.logShown_) { // the line being typed: cut at a UTF-8 boundary
			int n = 0;
			size_t b = 0;
			while (b < t.size()) {
				if ((static_cast<unsigned char>(t[b]) & 0xC0) != 0x80 && n++ == ui.revealCol_) break;
				++b;
			}
			t.resize(b);
		}
		std::vector<std::string> wrapped;
		CellGrid::wrap(t, innerW, wrapped);
		for (size_t k = 0; k < wrapped.size(); ++k)
			rows.push_back(std::make_pair(wrapped[k], styleOf(log[i].style)));
	}

	const int start = std::max(0, static_cast<int>(rows.size()) - innerH);
	for (int i = start; i < static_cast<int>(rows.size()); ++i)
		gr.textClipped(r.x, r.y + 1 + (i - start), innerW, rows[i].first, rows[i].second);

	if (!ui.revealing() && !rows.empty() && (ui.still() || ui.blink_ < 0.5f)) {
		const int last = static_cast<int>(rows.size()) - start - 1;
		const int cx = r.x + CellGrid::visualWidth(rows.back().first);
		if (last < innerH && cx < r.x + r.w) gr.put(cx, r.y + 1 + last, GL_BLOCK, CS_DIM);
	}
}

// --- login and boot ----------------------------------------------------------

static const char *kDisclaimer =
	"A fan project, not affiliated with Codam. Do not type a real password.";

inline void drawLogin(Ui &ui) {
	CellGrid &gr = ui.grid;
	const int w = std::min(52, gr.cols()), h = 15;
	const int x = (gr.cols() - w) / 2, y = std::max(1, (gr.rows() - h - 5) / 2);
	const Rect in = window(ui, Rect{x, y, w, h}, "intra login");
	const Rect body{x + 2, in.y, w - 4, h - 1};
	gr.text(body.x, y + 2, "Codam Coding College", CS_BRIGHT);
	gr.text(body.x, y + 3, "Amsterdam", CS_DIM);

	const bool cursor = ui.still() || ui.blink_ < 0.5f;
	gr.text(body.x, y + 5, "login:", CS_NORMAL);
	gr.textClipped(body.x + 8, y + 5, body.w - 9, ui.loginBuf, CS_BRIGHT);
	if (!ui.onPassword && cursor)
		gr.put(body.x + 8 + CellGrid::visualWidth(ui.loginBuf), y + 5, GL_BLOCK, CS_BRIGHT);
	gr.text(body.x, y + 7, "passwd:", CS_NORMAL);
	const std::string mask(ui.passBuf.size(), '*');
	gr.textClipped(body.x + 8, y + 7, body.w - 9, mask, CS_BRIGHT);
	if (ui.onPassword && cursor)
		gr.put(body.x + 8 + static_cast<int>(mask.size()), y + 7, GL_BLOCK, CS_BRIGHT);

	if (!ui.loginNotice.empty()) para(gr, body, y + 8, ui.loginNotice, CS_ACCENT);
	else if (!ui.rec.lastLogin.empty())
		para(gr, body, y + 8, "Last login: " + ui.rec.lastLogin, CS_DIM);

	button(ui, Rect{body.x, y + 10, body.w, 3},
	       ui.onPassword ? "[enter] log in" : "[enter] continue", "Enter", true);
	// Tapping the login field asks the page for a keyboard (touch screens).
	if (!ui.onPassword) ui.hit(body.x, y + 4, body.w, 3, "?");

	const Rect foot{body.x, 0, body.w, gr.rows()};
	int row = para(gr, foot, y + h + 1, "Type anything. Nobody is checking.", CS_DIM);
	para(gr, foot, row + 1, kDisclaimer, CS_NORMAL);
}

inline void drawBoot(Ui &ui) {
	CellGrid &gr = ui.grid;
	static const char *kBoot[] = {
		"codam-bios 4.2.1 (c) 42 Network",
		"cpu .................... ok",
		"memory ................. ok",
		"mounting /sgoinfre ..... ok",
		"mounting /nfs/homes .... ok",
		"checking pace system ... WARNING",
		0, // the deadline
		"loading intra profile ......",
	};
	const int n = sizeof(kBoot) / sizeof(kBoot[0]);
	const int shown = ui.still() ? n : std::min(n, static_cast<int>(ui.bootTime_ * 9.0f));
	const int x = ui.narrow() ? 1 : 4;
	for (int i = 0; i < shown; ++i) {
		const std::string line = kBoot[i] ? kBoot[i]
			: "  deadline in " + timeOf(ui.game, ui.game.deadline());
		gr.text(x, 3 + i, line, std::strstr(line.c_str(), "WARNING") ? CS_ACCENT : CS_DIM);
	}
	if (shown >= n) {
		gr.textClipped(x, 3 + n + 1, gr.cols() - x, "Welcome, " + ui.loginBuf + ".", CS_BRIGHT);
		button(ui, Rect{x, 3 + n + 3, 24, 3}, "[enter] begin", "Enter", true);
	}
	ui.hit(0, 0, gr.cols(), gr.rows(), "Enter");
}

// --- mail --------------------------------------------------------------------

inline void drawMailDesk(Ui &ui, bool briefing) {
	const Rect r = window(ui, windowRect(ui), "Mail", "1 message");
	const Game &g = ui.game;
	// Placed freely rather than on rows: a letter is read, not scanned.
	const float x = r.x + 0.9f, end = r.x + r.w - 0.4f, mid = r.x + r.w / 2.0f;
	float y = r.y + 0.35f;
	ui.text(mid - 15.6f, y + 0.12f, "[", CS_BRIGHT);
	ui.art(kArtEnvelope, mid - 14.4f, y + 0.02f, 3.3f, CS_BRIGHT);
	ui.text(mid - 10.9f, y + 0.12f, "]", CS_BRIGHT);
	ui.big(mid - 8.0f, y, 1.25f, "NEW MESSAGE", CS_BRIGHT);
	for (int i = 0; i < 9; ++i) {
		ui.text(mid - 29 + i * 1.25f, y + 0.1f, "\xC2\xB7", CS_DIM);
		ui.text(mid + 18 + i * 1.25f, y + 0.1f, "\xC2\xB7", CS_DIM);
	}
	pageHead(ui, Rect{r.x, r.y + 2, r.w, r.h}, "MILESTONE 1");
	y = r.y + 4.3f;
	ui.text(x, y, "FROM    :", CS_NORMAL);
	ui.text(x + 10.4f, y, "pace system", CS_NORMAL);
	ui.text(x, y + 1.05f, "SUBJECT :", CS_NORMAL);
	ui.text(x + 10.4f, y + 1.05f, "Milestone 1", CS_NORMAL);
	const int sk = g.startingSkill();
	ui.text(x + 34, y, "TO      : " + ui.loginBuf, CS_NORMAL);
	ui.text(x + 34, y + 1.05f, "SKILL   :", CS_NORMAL);
	const int sk2 = g.secondStartingSkill();
	ui.text(x + 44, y + 1.05f, std::string(categoryTag(sk)) + (sk2 >= 0 ? std::string(" and ") + categoryTag(sk2) + " Lv2"
	        : std::string(" ") + categoryName(sk) + " Lv2"), CS_BRIGHT);
	ui.line(r.x, y + 2.35f, r.x + r.w, y + 2.35f, CS_GHOST, true);
	y += 2.65f;
	const std::string worn = gearList(g);
	ui.text(x, y, worn.empty() ? threeProjects(ui.game) : worn, worn.empty() ? CS_NORMAL : CS_BRIGHT);
	ui.text(x, y + 1.05f, "Each one hides " + bugsPhrase(g.config()) +
	        (g.newCombat() ? ". Every night they strike back." : ". Every command costs a day."), CS_NORMAL);

	y += 2.5f;
	ui.frame(x - 0.2f, y, end, y + 2.75f, CS_NORMAL);
	ui.line(x + 0.4f, y + 1.25f, end - 0.6f, y + 1.25f, CS_GHOST);
	ui.text((x + end) / 2 - 10.5f, y + 0.15f, "> CURRENT OBJECTIVE <", CS_BRIGHT);
	const bool done = g.projectsRemaining().empty();
	if (done) ui.area(x + 1.4f, y + 1.72f, 1.0f, 0.6f, CS_INVERT);
	else      ui.frame(x + 1.4f, y + 1.72f, x + 2.4f, y + 2.27f, CS_BRIGHT);
	ui.text(x + 3.6f, y + 1.5f, "Clear all three within " + timeOf(g, g.deadline()) + ", or you blackhole.", CS_NORMAL);

	y += 3.05f;
	const RunRecord &rr = g.record();
	int n = 0;
	const auto row = [&](int project, const std::string &state, CellStyle st) {
		const std::string name = projectDef(project).name;
		ui.text(x + 0.4f, y, fmt("[%d]", ++n), st);
		ui.text(x + 5.4f, y, name, st);
		const float from = x + 6.4f + CellGrid::visualWidth(name);
		const float to = end - CellGrid::visualWidth(state) - 1.2f;
		for (float d = to - 1; d >= from; d -= 1) ui.text(d, y, ".", CS_DIM);
		ui.text(to + 0.8f, y, state, st);
		y += 1.03f;
	};
	for (int i = 0; i < rr.projectsDone; ++i)
		row(rr.projectOrder[i], "[ PASSED  ]", CS_DIM);
	for (int p : g.projectsRemaining()) row(p, "[ PENDING ]", CS_BRIGHT);

	const std::string go = briefing ? "[ENTER] OPEN PROJECTS" : "[ESC] CLOSE";
	const int gy = r.y + r.h - 1;
	ui.area(mid - 13, gy - 0.12f, 26, 1.1f, CS_INVERT);
	ui.text(mid - CellGrid::visualWidth(go) / 2.0f, gy - 0.08f, go, CS_INVERT);
	const bool gear = ui.canGear();
	ui.hit(static_cast<int>(mid) - (gear ? 14 : 19), gy - 1, gear ? 28 : 38, 2, briefing ? "Enter" : "Esc");
	if (!gear) return;
	const std::string locker = (ui.newGear() ? "[G] NEW GEAR! " : fmt("[G] GEAR %d/6  ", g.loadout().count())) + fmt("%d EP", ui.rec.evalPoints);
	const float lx = end - CellGrid::visualWidth(locker);
	ui.text(lx, gy - 0.08f, locker, CS_BRIGHT);
	ui.hit(static_cast<int>(lx) - 1, gy - 1, static_cast<int>(end - lx) + 2, 2, "g");
}

// The briefing.  At the start of a run it is the activity; later it can be
// reopened from the taskbar.
inline void drawMail(Ui &ui, bool briefing) {
	if (!ui.narrow()) { drawMailDesk(ui, briefing); return; }
	CellGrid &gr = ui.grid;
	const Rect win = window(ui, windowRect(ui), "mail", "1 message");
	// The button owns the bottom rows; a short screen gets less air, not overlap.
	const Rect r{win.x, win.y, win.w, win.h - 3};
	const bool tight = r.h < 30;
	const int gap = tight ? 0 : 1;
	int y = r.y;
	if (!tight) y = para(gr, r, y, "From: pace system", CS_DIM);
	y = para(gr, r, y, "Subject: Milestone 1", CS_BRIGHT);
	gr.hline(r.x, y, r.w, GL_HH, CS_NORMAL);
	y += 1 + gap;
	const std::string worn = gearList(ui.game);
	y = para(gr, r, y, worn.empty() ? threeProjects(ui.game) : worn, worn.empty() ? CS_NORMAL : CS_BRIGHT);
	y = para(gr, r, y + gap, "Every project hides " + bugsPhrase(ui.game.config()) + " and shows you the symptoms. "
	                         "Read them, then run the command that finds that kind of bug.",
	         CS_NORMAL);
	const bool combat = ui.game.newCombat();
	y = para(gr, r, y, combat ? "Two commands make a day. Every night the bugs strike back."
	                          : "Every command costs one day. So does a failed evaluation.", CS_NORMAL);
	y = para(gr, r, y + gap, "You have " + timeOf(ui.game, ui.game.deadline()) +
	                         ". Clear all three or you blackhole.", CS_ACCENT);
	const int sk = ui.game.startingSkill(), at = y + gap;
	if (ui.game.secondStartingSkill() >= 0)
		y = para(gr, r, at, "Your " + sharpTools(ui.game) + (ui.game.daily() ? " start at Lv2: they work twice as hard." : " start at Lv2: each kills its kind of bug in a single day."), CS_BRIGHT);
	else {
	y = para(gr, r, at, std::string("Your Piscine skill: ") + categoryTag(sk) + " " +
	         categoryGlyph(sk) + " " + categoryName(sk) + " at Lv2. " + toolCommand(sk) +
	         (combat || ui.game.daily() ? " works harder on those." : " kills one of those in a single day."), CS_NORMAL);
	gr.text(r.x + 20, at, categoryTag(sk), CS_BRIGHT); // the one word to remember
	}
	if (ui.rec.runs > 0) {
		y = para(gr, r, y + gap, fmt("Runs: %d.  Cleared: %d.  Blackholed: %d.",
		                             ui.rec.runs, ui.rec.clears, ui.rec.blackholed), CS_DIM);
		if (ui.rec.bestScore > 0)
			y = para(gr, r, y, fmt(combat ? "Personal best: %d commands.  Best grade: %d." : "Personal best: day %d.  Best grade: %d.",
			                       ui.rec.bestScore, ui.rec.bestGrade), CS_DIM);
	}
	const Rect b{r.x, std::min(y + gap, win.y + win.h - 3), std::min(r.w, 46), 3};
	if (briefing && ui.canGear()) {
		const int half = r.w / 2;
		button(ui, Rect{r.x, b.y, r.w - half, 3}, "[enter] start", "Enter", true);
		button(ui, Rect{r.x + r.w - half, b.y, half, 3}, ui.newGear() ? "new gear!" : "[G] gear", "g", ui.newGear());
	}
	else if (briefing) button(ui, b, "[enter] open projects", "Enter", true);
	else          button(ui, b, "[esc] close", "Esc");
}

// --- intra -------------------------------------------------------------------

// The folder of a milestone: the other milestones are folders in it, its
// projects are programs.  `pick` is whether one can be opened now.

static const int kMilestones = 6; // only the first one is in this version

// Keys 4 to 8 try the folders that are still shut.
inline bool tryFolder(Ui &ui, char c) {
	const int milestone = c - '2';
	if (milestone < 2 || milestone > kMilestones) return false;
	ui.lockedFolder = milestone;
	return true;
}

inline void drawFolders(Ui &ui, const Rect &r, float y) {
	static const char *kKey[] = {"", "", "4", "5", "6", "7", "8"};
	const float each = static_cast<float>(r.w) / kMilestones;
	const float size = ui.narrow() ? TEXT_BODY : TEXT_SMALL;
	for (int m = 1; m <= kMilestones; ++m) {
		const float cx = r.x + each * (m - 0.5f);
		const std::string name = fmt(ui.narrow() ? "m%d" : "milestone_%d", m);
		const float w = CellGrid::visualWidth(name) * size;
		const bool open = m == 1, tried = m == ui.lockedFolder;
		ui.pic(open ? kArtFolder : kArtLocked, cx, y + 1.0f, CS_BRIGHT);
		if (open) ui.area(cx - w / 2 - 0.35f, y + 2.05f, w + 0.7f, 0.9f, CS_INVERT);
		ui.text(cx - w / 2, y + 2.0f, name, open ? CS_INVERT : tried ? CS_ACCENT : CS_DIM, size);
		if (!open) ui.hit(static_cast<int>(cx - each / 2), static_cast<int>(y), static_cast<int>(each), 3, kKey[m]);
	}
}

// What a project tends to be made of: all there is to know before opening it.
inline int drawMix(Ui &ui, const Rect &in, int row, const Mix &m) {
	CellGrid &gr = ui.grid;
	int x = in.x;
	for (int c = 0; c < CAT_COUNT; ++c) {
		const CellStyle st = m.count[c] * 2 >= m.size ? CS_BRIGHT : CS_DIM;
		if (ui.narrow()) {
			x = gr.text(x, row, categoryTag(c), st);
			x = gr.text(x, row, fmt(" %d ", m.count[c]), st) + 1;
		} else { // one segment for each bug it can hold
			x = gr.text(in.x, row, categoryTag(c), st) + 1;
			gr.fill(x, row, m.count[c], 1, GL_BLOCK, st);
			gr.text(x + m.count[c] + 1, row++, fmt("%d", m.count[c]), st);
		}
	}
	return ui.narrow() ? row + 1 : row;
}

inline void drawFolder(Ui &ui, bool pick) {
	CellGrid &gr = ui.grid;
	const Game &g = ui.game;
	const bool wide = !ui.narrow();
	const Rect r = window(ui, windowRect(ui), wide ? "Projects  ~/milestone_1" : "~/milestone_1",
	                      wide ? "6 folders, 3 programs" : "");
	const RunRecord &rr = g.record();
	const std::vector<int> &rem = g.projectsRemaining();
	const int total = milestone1ProjectCount();

	// A second run skips the mail, so the first choice repeats what it said.
	std::string say = "Its bugs stay hidden. You see what it is usually made of.";
	CellStyle style = CS_NORMAL;
	if (ui.lockedFolder) {
		say = fmt("milestone_%d is locked. ", ui.lockedFolder) + (wide ? "Only milestone_1 is in this version." : "Not in this version.");
		style = CS_ACCENT;
	} else if (!pick) {
		say = g.phase() == PHASE_MILESTONE_START ? "Read your mail first: it starts the milestone." : "Nothing to open right now.";
		if (g.phase() == PHASE_ENCOUNTER) say = std::string(projectDef(g.encounter().project).name) + " is running. Click it to go back.";
	} else if (g.firstFree()) {
		say = "make -j: first command free.";
	} else if (rr.projectsDone == 0) {
		const bool two = g.secondStartingSkill() >= 0;
		say = "Your " + sharpTools(g) + (two ? " start at Lv2." : " starts at Lv2.");
		if (wide) say += " Open the project you want to do first.";
	} else if (!wide) {
		say = "Open the next project.";
	}

	int y;
	if (wide) {
		y = pageHead(ui, r, pick ? "PICK A PROJECT" : "MILESTONE 1");
		drawFolders(ui, r, y + 0.35f);
		ui.line(r.x, y + 3.6f, r.x + r.w, y + 3.6f, CS_GHOST, true);
		ui.text(r.x, y + 3.85f, say, style);
		y += 5;
	} else {
		y = drawDeadline(ui, r, r.y);
		drawFolders(ui, r, y);
		y = para(gr, r, y + 3, say, style == CS_NORMAL ? CS_BRIGHT : style);
		for (int i = 0; i < rr.projectsDone; ++i)
			y = para(gr, r, y, std::string("./") + projectDef(rr.projectOrder[i]).id +
			         fmt("  PASSED %d", rr.gradePerProject[i]), CS_DIM);
	}

	static const char *kNum[] = {"1", "2", "3"};
	const int each = r.w / total;
	const int h = wide ? r.y + r.h - y : std::max(4, std::min(8, (r.y + r.h - y) / std::max(1, static_cast<int>(rem.size()))));
	for (int p = 0; p < total; ++p) {
		const ProjectDefinition &pd = projectDef(p);
		int slot = -1, grade = 0;
		for (size_t i = 0; i < rem.size(); ++i) if (rem[i] == p) slot = static_cast<int>(i);
		for (int i = 0; i < rr.projectsDone; ++i) if (rr.projectOrder[i] == p) grade = rr.gradePerProject[i];
		if (slot < 0 && !wide) continue;
		const bool sel = pick && slot >= 0 && ui.menuIndex == slot;
		const bool running = g.phase() == PHASE_ENCOUNTER && g.encounter().project == p;
		const Rect box = wide ? Rect{r.x + p * each, y, p == total - 1 ? r.w - p * each : each, h}
		                      : Rect{r.x, y, r.w, h};
		ui.cards[p] = box;
		if (pick && slot >= 0) ui.hit(box, kNum[slot % 3]);
		if (running) ui.hit(box, "p"); // back to it
		gr.box(box.x, box.y, box.w, box.h, sel ? CS_BRIGHT : CS_GHOST,
		       (pick && slot >= 0 ? fmt("[%d] ", slot + 1) : std::string()) + (wide ? "" : "./") + pd.id,
		       sel ? CS_BRIGHT : slot >= 0 ? CS_NORMAL : CS_DIM, running ? "OPEN" : "", CS_BRIGHT);
		const Rect in{box.x + 2, box.y + 1, box.w - 4, box.h - 2};
		int row = in.y;
		if (wide) {
			ui.pic(kArtProgram, box.x + box.w / 2.0f, box.y + 2.3f, CS_BRIGHT);
			row += 3;
			if (slot < 0) {
				gr.text(in.x, row, "PASSED", CS_BRIGHT);
				gr.text(in.x, row + 1, fmt("%d/125", grade), CS_NORMAL);
				continue;
			}
		} else {
			if (in.h >= 4) row = para(gr, Rect{in.x, in.y, in.w, in.h - 3}, row, pd.tagline, sel ? CS_NORMAL : CS_DIM);
			y += h;
		}
		const Mix m = mixOf(pd);
		row = drawMix(ui, in, row, m);
		if (row >= in.y + in.h) continue;
		// Say the quiet part: which of your skills this project rewards.
		const bool strong = g.stats().level[m.best] >= 2;
		if (m.even) para(gr, in, row, wide ? "an even mix" : "an even mix of all three", CS_DIM);
		else        para(gr, in, row, std::string(strong ? "strong for you: " : "weak spot: ") +
			                 categoryName(m.best), strong ? CS_NORMAL : CS_ACCENT);
	}
}

// --- terminal ----------------------------------------------------------------

// The one line under a bug that says what it does if you leave it: spread,
// and hide or help the other bug.  Empty for a bug that just sits there.
struct BugNote { std::string text; CellStyle style; };

inline BugNote bugNote(const Ui &ui, int index, int iw) {
	const Config &cfg = ui.game.config();
	const BugState &b = ui.game.encounter().bugs[index];
	BugNote n = {"", CS_ACCENT};
	if (b.fixed) return n;
	const std::string other = ui.game.encounter().bugCount == 2 ? fmt("BUG %d", 2 - index) : "the rest";
	if (ui.game.newCombat()) {
		const bool alone = ui.game.encounter().bugs[1 - index].fixed;
		const bool grown = b.extra >= cfg.growCap;
		if (index >= ui.game.encounter().bugCount) return n;
		if (b.pinned) { n.text = iw >= 34 ? "held: does nothing tonight" : "held tonight"; n.style = CS_BRIGHT; return n; }
		switch (b.traits.attack) {
			case ATTACK_GROW:   n.text = grown ? "cannot grow any more" : "!! tonight: grows by 1"; break;
			case ATTACK_STEAL:  n.text = iw >= 34 ? "!! tonight: steals 1 command from you" : "!! tonight: steals 1 cmd"; break;
			case ATTACK_SHIELD: n.text = alone ? "nobody left to shield" : "!! tonight: shields " + other; break;
			case ATTACK_UNDO:   n.text = alone ? "nobody left to help" : (iw >= 30 ? "!! tonight: undoes 1 on " : "!! tonight: helps ") + other; break;
			case ATTACK_NONE:   break;
		}
		if (n.text.compare(0, 2, "!!")) n.style = CS_DIM;
		return n;
	}
	const Link link = b.traits.link;
	const bool spreads = b.traits.rate && cfg.telegraphs;
	const bool capped = b.extra >= ui.game.escalationCap();
	const bool fast = b.traits.rate >= cfg.escalationCap && ui.game.escalationCap() > 1; // headphones slow them all
	if (spreads && link != LINK_NONE)
		n.text = std::string(capped ? (iw >= 28 ? "!! at its worst, " : "!! worst, ")
		                     : fast ? (iw >= 28 ? "!! spreads FAST, " : "!! FAST, ") : "!! spreads, ") +
		         (link == LINK_HIDES ? "hides " : "helps ") + other;
	else if (link == LINK_HIDES)
		n.text = "!! hides " + other + (iw >= 28 ? " until fixed" : "");
	else if (link == LINK_HELPS) {
		n.text = "fixing it helps " + other;
		n.style = CS_BRIGHT;
	} else if (spreads) {
		if (iw >= 40) n.text = capped ? "!! spreading -- as bad as it gets"
		                     : fast ? "!! spreads FAST if you work elsewhere"
		                            : "!! spreads if you work elsewhere";
		else n.text = capped ? "!! as bad as it gets"
		            : fast ? "!! spreads FAST if left" : "!! spreads if left";
		if (capped) n.style = CS_DIM;
	}
	return n;
}

// One bug on the board.  Returns the height used.
inline int bugPanelHeight(const Ui &ui, int index, int w) {
	const BugDefinition &bd = bugDef(ui.game.encounter().bugs[index].def);
	const BugState &b = ui.game.encounter().bugs[index];
	if (b.fixed && ui.narrow()) return 3; // done: it gives its room to the output
	std::vector<std::string> lines;
	CellGrid::wrap(bd.symptom, w - 4, lines);
	// frame, could-be, progress, and a warning line only where there is one
	return static_cast<int>(lines.size()) + (bugNote(ui, index, w - 4).text.empty() ? 4 : 5);
}

inline void drawBugPanel(Ui &ui, const Rect &r, int index) {
	CellGrid &gr = ui.grid;
	const EncounterState &e = ui.game.encounter();
	const BugState &b = e.bugs[index];
	const BugDefinition &bd = bugDef(b.def);
	const bool selected = (ui.targetBug == index) && !b.fixed;
	const int need = ui.game.needFor(index);

	std::string tag;
	if (b.fixed) tag = b.hacked ? "HACKED" : "FIXED";
	else if (b.revealed) tag = std::string(categoryTag(bd.category)) + " " +
	                           categoryGlyph(bd.category);
	else tag = "[???]";

	static const char *kNum[] = {"1", "2", "3"};
	ui.hit(r, kNum[index % 3]);
	// Selection is carried by the border plus a marker and a word -- never by
	// colour alone.
	gr.box(r.x, r.y, r.w, r.h, selected ? CS_BRIGHT : CS_GHOST,
	       (selected ? "\xE2\x96\xB6 " : "") +
	       (index == e.bugCount ? std::string("BONUS PART") : fmt("BUG %d", index + 1)),
	       selected ? CS_BRIGHT : CS_DIM, tag, b.revealed ? CS_BRIGHT : CS_DIM);

	const int iw = r.w - 4;
	std::vector<std::string> lines;
	CellGrid::wrap(bd.symptom, iw, lines);
	int row = r.y + 1;
	if (r.h == 3) {
		gr.textClipped(r.x + 2, row, iw, lines.empty() ? "" : lines[0], CS_GHOST);
		return;
	}
	const BugNote note = bugNote(ui, index, iw);
	const int tail = note.text.empty() ? 3 : 4; // rows under the symptom, with the frame
	for (size_t i = 0; i < lines.size() && row < r.y + r.h - tail; ++i) {
		const bool cut = ui.game.newCombat() && i + 1 < lines.size() && row + 1 >= r.y + r.h - tail;
		if (cut) lines[i] = lines[i].substr(0, static_cast<size_t>(std::max(0, iw - 3))) + "...";
		gr.textClipped(r.x + 2, row++, iw, lines[i], b.fixed ? CS_GHOST : CS_NORMAL);
	}

	row = r.y + r.h - tail;
	// What is still on the table.  Elimination made visible -- this is the
	// non-programmer's whole path through the game. (spec 5)
	if (!b.fixed && !b.revealed) {
		int cx = gr.text(r.x + 2, row, "could be ", CS_DIM);
		for (int c = 0; c < CAT_COUNT; ++c) {
			const bool out = b.ruledOut[c];
			// Crossed off but still readable, and not by colour alone.
			std::string tag = categoryTag(c);
			if (out) tag = "x" + tag.substr(1, 3) + " ";
			cx = gr.text(cx, row, tag, out ? CS_GHOST : CS_NORMAL) + 1;
		}
	} else if (!b.fixed) {
		gr.text(r.x + 2, row, std::string("confirmed ") + categoryName(bd.category), CS_DIM);
	}
	++row;

	if (!note.text.empty()) gr.textClipped(r.x + 2, row++, iw, note.text, note.style);

	int cx = gr.text(r.x + 2, row, ui.game.newCombat() ? "work " : "progress ", b.fixed ? CS_GHOST : CS_DIM);
	gr.bar(cx, row, std::max(need, 2), std::min(b.progress, need),
	       b.fixed ? CS_DIM : CS_BRIGHT, CS_DIM);
	cx += std::max(need, 2);
	cx = gr.text(cx, row, fmt(" %d/%d", std::min(b.progress, need), need),
	             b.fixed ? CS_GHOST : CS_NORMAL);
	if (b.shield && !b.fixed)
		gr.text(cx, row, fmt(b.shield == 1 ? " +%d shield" : " +%d shields", b.shield), CS_ACCENT);
	const bool hacks = ui.hackTarget() == index;
	if (ui.game.knownFirst(index) && r.x + r.w - 3 - cx >= 9)
		gr.text(r.x + r.w - 11, row, "known: +1", CS_NORMAL);
	if (selected && ui.game.canCall(index)) { // sure of it?  Then say so first.
		const int space = r.x + r.w - 3 - cx - (hacks ? 4 : 0); // a gap before it
		const bool on = ui.calling();
		const std::string call = space >= 22 ? (on ? "[C] SURE: +1 or grows" : "[C] I'm sure")
		                       : space >= 9 ? (on ? "[C] SURE!" : "[C] sure?")
		                       : space >= 7 ? (on ? "C SURE!" : "C sure?") : on ? "[C]!" : "[C]";
		const int w = CellGrid::visualWidth(call), at = r.x + r.w - 2 - w - (hacks ? 4 : 0);
		gr.text(at, row, call, on ? CS_INVERT : CS_BRIGHT);
		ui.hit(at - 1, row, w + 2, 2, "c");
		if (hacks) cx = r.x + r.w - 2 - 4;
	}
	if (!hacks) return;
	// One progress to go: it can be papered over.  The odds sit on [E].
	const int room = r.x + r.w - 2 - cx;
	const std::string hack = room >= 18 ? "[D] dirty hack" : room >= 9 ? "[D] hack" : "[D]";
	const int hx = r.x + r.w - 2 - CellGrid::visualWidth(hack);
	gr.text(hx, row, hack, CS_BRIGHT);
	ui.hit(hx - 1, row, r.x + r.w - hx + 1, 2, "d");
}

// New combat: what a command does besides its work, on the bug aimed at.
inline std::string sideEffect(const Ui &ui, int t) {
	const Game &g = ui.game;
	const EncounterState &e = g.encounter();
	const bool two = g.stats().level[t] >= 2 && !e.bonusOpen && !e.bugs[0].fixed && !e.bugs[1].fixed;
	if (e.lastTool == t)    return "+ nothing more today";
	if (t == TOOL_VALGRIND) return two ? "+ cleans both" : "+ cleans it";
	if (t == TOOL_GDB)      return two ? "+ holds both" : "+ holds it tonight";
	if (!e.bugs[ui.targetBug].revealed) return e.bonusOpen ? "+ names it" : "+ names every bug";
	if (e.bonusOpen || e.bugs[1 - ui.targetBug].fixed) return "";
	return fmt("+ %d on the other bug", two ? 2 : 1);
}

inline void drawTool(Ui &ui, const Rect &r, int t) {
	CellGrid &gr = ui.grid;
	const ProjectDefinition &pd = projectDef(ui.game.encounter().project);
	const bool outOfDays = ui.game.day() >= ui.game.deadline();
	const bool dead = pd.toolDisabled[t] || outOfDays;
	static const char *kKey[] = {"v", "g", "s"};
	static const char *kUp[] = {"V", "G", "S"};
	ui.hit(r, kKey[t]);
	const bool fast = !dead && ui.game.boostToday() == t;
	gr.box(r.x, r.y, r.w, r.h, dead ? CS_GHOST : fast ? CS_BRIGHT : CS_DIM,
	       (r.w >= 16 ? std::string("[") + kUp[t] + "] " : std::string(kUp[t]) + " ") +
	       toolCommand(t) + (fast && r.w >= 22 ? " TODAY" : ""), dead ? CS_GHOST : CS_BRIGHT);
	const int iw = r.w - 2;
	const std::string tag = std::string(categoryTag(t)) + " " + categoryGlyph(t);
	const EncounterState &e = ui.game.encounter();
	const bool combat = ui.game.newCombat(), spent = combat && e.lastTool == t;
	const bool free = combat ? e.startedFree && !e.bonusOpen && e.commandsRun < ui.game.config().bonusFreeCommands
	                         : ui.game.firstFree() && e.commandsRun == 0;
	const std::string out = combat ? "no time" : "no days";
	const std::string eff = pd.toolDisabled[t] ? "no code here"
	                      : outOfDays ? out + " left" : free ? "FREE: make -j"
	                      : fmt("Lv%d \xE2\x86\x92 %d", ui.game.stats().level[t],
	                            ui.power(t));
	const std::string brief = pd.toolDisabled[t] ? "no code" : outOfDays ? out : free ? "FREE"
	                        : fast ? fmt("+%d\xE2\x86\x92%d", ui.game.config().boostPay, ui.power(t)) // today's command
	                        : fmt("Lv%d\xE2\x86\x92%d", ui.game.stats().level[t], ui.power(t));
	const CellStyle es = dead ? CS_GHOST : fast || ui.power(t) > ui.game.progressFor(t) || ui.game.stats().level[t] >= 2 ? CS_BRIGHT : CS_DIM;
	if (r.h >= 4) {
		std::vector<std::string> label;
		static const char *const kShort[] = {"Check memory", "Step the code", "Watch the machine"};
		CellGrid::wrap(combat ? kShort[t] : toolLabel(t), iw, label); // one line, or the side effect has no room
		for (int i = 0; i < static_cast<int>(label.size()) && i < r.h - 3; ++i)
			gr.textClipped(r.x + 1, r.y + 1 + i, iw, label[i], dead ? CS_GHOST : CS_NORMAL);
		if (t == TOOL_VALGRIND && ui.game.config().valgrindHints && !ui.game.encounter().bonusOpen && label.size() == 1 && r.h >= 5)
			gr.textClipped(r.x + 1, r.y + 2, iw, "+ hint on other", dead ? CS_GHOST : CS_DIM);
		if (combat && label.size() == 1 && r.h >= 5)
			gr.textClipped(r.x + 1, r.y + 2, iw, sideEffect(ui, t), dead || spent ? CS_GHOST : CS_NORMAL);
		gr.textClipped(r.x + 1, r.y + r.h - 2, iw, tag + " " + brief, es);
	} else {
		// Half a phone wide: the box title already names the command.
		if (spent && !dead) gr.textClipped(r.x + 1, r.y + 1, iw, std::string(categoryGlyph(t)) + " no extra", CS_DIM);
		else gr.textClipped(r.x + 1, r.y + 1, iw, (iw >= 13 ? tag : std::string(categoryTag(t))) + " " + (iw >= 18 ? eff : brief), es);
	}
}

// How often this evaluator finds a hack: "1 in 3".
inline std::string hackOdds(const Ui &ui) {
	const int k = ui.game.hackOdds(ui.game.encounter().project);
	return k == 3 ? "1 in 2" : fmt("%d in %d", k % 2 ? k : k / 2, k % 2 ? 6 : 3);
}

inline void drawEvaluate(Ui &ui, const Rect &r) {
	CellGrid &gr = ui.grid;
	bool clear = true;
	for (int b = 0; b < ui.game.encounter().bugCount; ++b)
		if (!ui.game.encounter().bugs[b].fixed) clear = false;
	ui.hit(r, "e");
	gr.box(r.x, r.y, r.w, r.h, clear ? CS_BRIGHT : CS_DIM,
	       r.w >= 16 ? "[E] evaluate" : "E evaluate",
	       clear ? CS_BRIGHT : CS_NORMAL);
	const int iw = r.w - 2;
	const char *note = clear ? (ui.game.bonusDone() ? "now: 125/125" : ui.game.hackPending() ? ui.game.newCombat() ? "100/100 or -1" : "100/100 or -1 day" : "now: 100/100")
	                 : ui.game.newCombat() ? (iw >= 21 ? "a command, if it fails" : "fails: -1") : iw >= 18 ? "a day, if it fails"
	                                                          : "fail: -1 day";
	// Only when a hack is on the table: what this evaluator would make of it.
	const bool hack = ui.game.hackPending() || ui.hackTarget() >= 0;
	if (r.h >= 4) {
		gr.textClipped(r.x + 1, r.y + 1, iw, "Book it", clear ? CS_BRIGHT : CS_NORMAL);
		if (hack && r.h >= 5) gr.textClipped(r.x + 1, r.y + 2, iw, "hack seen " + hackOdds(ui), CS_ACCENT);
		gr.textClipped(r.x + 1, r.y + r.h - 2, iw, note, CS_DIM);
	} else {
		gr.textClipped(r.x + 1, r.y + 1, iw, hack ? (iw >= 16 ? "hack seen " : "seen ") + hackOdds(ui) : std::string(note),
		               hack ? CS_ACCENT : clear ? CS_BRIGHT : CS_DIM);
	}
}

inline void drawTerminal(Ui &ui) {
	const ProjectDefinition &pd = projectDef(ui.game.encounter().project);
	const bool bonus = ui.game.encounter().bonusOpen;
	const std::string aim = bonus ? "both fixed" : fmt("aiming at BUG %d", ui.targetBug + 1);
	const bool full = fullScreen(ui);
	const bool night = ui.narrow() && ui.game.newCombat(); // the title counts down to it
	Rect r = full ? wholeScreen(ui, std::string("~/milestone_1/") + pd.id, aim)
	       : ui.narrow() && ui.game.loadout().mask ? window(ui, windowRect(ui), std::string("~/") + pd.id,
	                 ui.game.freeMissReady() ? std::string("free miss") : fmt("gear %d/6", ui.game.loadout().count()))
	       : night ? window(ui, windowRect(ui), std::string("~/") + pd.id, fmt("night in %d", ui.game.untilNight()))
	              : window(ui, windowRect(ui), std::string(ui.narrow() ? "terminal  ~/" : "Terminal  ~/") + pd.id,
	                       ui.narrow() ? "" : aim, CS_BRIGHT);
	// The bonus part takes the place of the two bugs that are done.
	const int from = bonus ? ui.game.encounter().bugCount : 0;
	const int n = bonus ? 1 : ui.game.encounter().bugCount;
	// A wide screen has the days in its footer and the skills at its side.
	int y = ui.narrow() ? drawDeadline(ui, r, r.y) : r.y;

	if (ui.narrow()) {
		// One bug per row, then what happened, then four thumb-sized buttons.
		int h[4], total = 0;
		for (int i = 0; i < n; ++i) total += h[i] = bugPanelHeight(ui, from + i, r.w);
		// Every bug has one line more in the new combat.  Where that is too much, the
		// bug not aimed at gives up lines of its symptom: a tap brings them back.
		for (int k = 0; k < 2 && n == 2 && ui.game.newCombat(); ++k) {
			const int i = k ? ui.targetBug : 1 - ui.targetBug;
			const int over = total - (r.y + r.h - 6 - y), least = ui.game.encounter().bugs[i].fixed ? 3 : 6;
			const int cut = std::max(0, std::min(over, h[i] - least));
			h[i] -= cut;
			total -= cut;
		}
		for (int i = 0; i < n; ++i) {
			drawBugPanel(ui, Rect{r.x, y, r.w, h[i]}, from + i);
			y += h[i];
		}
		const int by = r.y + r.h - 6;
		if (by - y >= 2) drawConsole(ui, Rect{r.x, y, r.w, by - y});
		else if (ui.revealing()) ui.skipReveal(); // no room to type it out
		const int half = r.w / 2;
		drawTool(ui, Rect{r.x, by, half, 3}, 0);
		drawTool(ui, Rect{r.x + half, by, r.w - half, 3}, 1);
		drawTool(ui, Rect{r.x, by + 3, half, 3}, 2);
		drawEvaluate(ui, Rect{r.x + half, by + 3, r.w - half, 3});
		return;
	}

	r.x -= 1; // up to the frame: every column counts here
	r.w += 2;
	const int pw = r.w / n;
	int ph = 0;
	for (int i = 0; i < n; ++i) ph = std::max(ph, bugPanelHeight(ui, from + i, pw));
	for (int i = 0; i < n; ++i)
		drawBugPanel(ui, Rect{r.x + i * pw, y, i == n - 1 ? r.w - i * pw : pw, ph}, from + i);
	y += ph;

	const int by = r.y + r.h - 5;
	drawConsole(ui, Rect{r.x + 1, y, r.w - 2, by - y});
	const int bw = r.w / 4;
	for (int t = 0; t < TOOL_COUNT; ++t) drawTool(ui, Rect{r.x + t * bw, by, bw, 5}, t);
	drawEvaluate(ui, Rect{r.x + 3 * bw, by, r.w - 3 * bw, 5});
}

// --- evaluation and skills ---------------------------------------------------

// The evaluator's words for the project just passed.  Returns the height used.
inline int drawVerdict(Ui &ui, const Rect &r) {
	CellGrid &gr = ui.grid;
	const std::vector<LogLine> &said = ui.game.lastEvaluation();
	std::vector<std::pair<std::string, CellStyle> > rows;
	for (size_t i = 0; i < said.size(); ++i) {
		const std::string &t = said[i].text;
		if (t.find_first_not_of("-= ") == std::string::npos) continue;
		if (t.find("$ book evaluation") != std::string::npos) continue;
		if (t.compare(0, 3, "\xE2\x94\x80") == 0) continue; // a rule
		std::vector<std::string> wrapped;
		CellGrid::wrap(t, textWidth(r.w - 4), wrapped);
		for (size_t k = 0; k < wrapped.size(); ++k)
			rows.push_back(std::make_pair(wrapped[k], styleOf(said[i].style)));
	}
	if (rows.empty()) return 0;
	const int h = std::min(r.h, static_cast<int>(rows.size()) + 2);
	const RunRecord &rr = ui.game.record();
	std::string tag;
	if (rr.projectsDone > 0)
		tag = fmt("%d/125", rr.gradePerProject[rr.projectsDone - 1]);
	gr.box(r.x, r.y, r.w, h, CS_DIM, "EVALUATION: PASSED", CS_BRIGHT, tag, CS_BRIGHT);
	for (int i = 0; i < h - 2; ++i)
		gr.textClipped(r.x + 2, r.y + 1 + i, r.w - 4, rows[i].first, rows[i].second);
	return h;
}

inline void drawUpgrade(Ui &ui) {
	CellGrid &gr = ui.grid;
	const Rect r = window(ui, windowRect(ui), ui.narrow() ? "evaluation + skills" : "Skills",
	                      ui.narrow() ? "" : "pick one");
	int y = ui.narrow() ? drawDeadline(ui, r, r.y) : r.y;
	y += drawVerdict(ui, Rect{r.x, y, r.w, ui.narrow() ? 8 : 6});
	y = para(gr, r, y, ui.narrow() ? "Pick what you got better at."
	         : ui.game.newCombat() ? "Pick what you got better at. A command at Lv2 works harder."
	         : ui.game.loadout().has(EQ_SANITIZER) || ui.game.daily() ? "Pick what you got better at. Lv2 hits harder, Lv3 names bugs for you."
	         : "Pick what you got better at. Lv2 halves your time on those bugs.", CS_BRIGHT);

	static const char *kNum[] = {"1", "2", "3"};
	int avail = 0;
	for (int c = 0; c < CAT_COUNT; ++c)
		if (ui.game.stats().level[c] < ui.game.config().maxLevel) ++avail;
	const int todo = static_cast<int>(ui.game.projectsRemaining().size());
	const bool list = !ui.narrow() && r.y + r.h - y >= 3 * avail + todo + 1;
	const int room = r.y + r.h - y - (list ? todo + 1 : 0);
	const int h = std::max(3, std::min(ui.narrow() ? 7 : 5, room / std::max(1, avail)));

	int slot = 0;
	for (int c = 0; c < CAT_COUNT; ++c) {
		if (ui.game.stats().level[c] >= ui.game.config().maxLevel) continue;
		const bool sel = ui.menuIndex == slot;
		const int lv = ui.game.stats().level[c];
		const Rect box{r.x, y, r.w, h};
		ui.hit(box, kNum[slot % 3]);
		gr.box(box.x, box.y, box.w, box.h, sel ? CS_BRIGHT : CS_GHOST,
		       fmt("[%d] ", slot + 1) + categoryGlyph(c) + " " + categoryName(c) +
		       fmt(" Lv%d \xE2\x86\x92 %d", lv, lv + 1),
		       sel ? CS_BRIGHT : CS_NORMAL);
		const Rect in{box.x + 2, box.y + 1, box.w - 4, box.h - 2};
		static const char *const kFurther[] = {"cleans both bugs", "holds both bugs", "does 2 on the other bug"};
		const std::string effect = ui.game.newCombat() && lv + 1 == 2
			? std::string(toolCommand(c)) + " does 3 work, not 2, and " + kFurther[c] + "."
			: lv + 1 == 2 && (ui.game.loadout().has(EQ_SANITIZER) || ui.game.daily())
			? std::string(toolCommand(c)) + fmt(" does %d progress a day, not %d.", ui.game.baseProgress(c) + 1, ui.game.baseProgress(c))
			: !ui.narrow() // one line
			? (lv + 1 == 2 ? std::string(toolCommand(c)) + " works twice as fast: one day per bug."
			   : std::string(categoryTag(c)) + " bugs are named, or ruled out, before you start.")
			: lv + 1 == 2
			? std::string(toolCommand(c)) + " does 2 progress a day, not 1: one day per bug."
			: std::string("Every ") + categoryTag(c) + " bug is named before you start; "
			  "the others are ruled out as " + categoryName(c) + " for free.";
		para(gr, in, in.y, effect, sel ? CS_NORMAL : CS_DIM);
		y += h;
		++slot;
	}
	if (list) {
		y = para(gr, r, y, "Still to do:", CS_DIM);
		for (int i = 0; i < todo && y < r.y + r.h; ++i, ++y) {
			const ProjectDefinition &pd = projectDef(ui.game.projectsRemaining()[i]);
			gr.text(r.x + 2, y, pd.name, CS_NORMAL);
			gr.text(r.x + 20, y, mostly(pd), CS_DIM);
		}
	}
}

inline void drawSkillsInfo(Ui &ui) {
	CellGrid &gr = ui.grid;
	const Rect r = window(ui, windowRect(ui), ui.narrow() ? "skills" : "Skills", "esc closes");
	int y = r.y + 1;
	for (int c = 0; c < CAT_COUNT; ++c) {
		const int lv = ui.game.stats().level[c];
		y = para(gr, r, y, std::string(categoryTag(c)) + " " + categoryGlyph(c) + " " +
		         categoryName(c) + fmt("  Lv%d", lv), lv >= 2 ? CS_BRIGHT : CS_NORMAL);
		y = para(gr, r, y, std::string(toolCommand(c)) + ": " + (ui.game.newCombat() ? combatTip(ui, c) : toolTooltip(c)), CS_DIM, 2) + 1;
	}
	button(ui, Rect{r.x, y, std::min(r.w, 36), 3}, "[esc] close", "Esc");
}

// The terminal, opened when no project is.
inline void drawIdle(Ui &ui) {
	CellGrid &gr = ui.grid;
	const Rect r = window(ui, windowRect(ui), ui.narrow() ? "terminal" : "Terminal", "esc closes");
	int y = drawDeadline(ui, r, r.y) + 1;
	y = para(gr, r, y, "$ _", CS_BRIGHT);
	y = para(gr, r, y, "No project open. Pick one in projects.", CS_DIM);
	button(ui, Rect{r.x, y + 1, std::min(r.w, 36), 3}, "[esc] close", "Esc");
}

// --- records, settings, readme -----------------------------------------------

inline void drawReport(Ui &ui) {
	CellGrid &gr = ui.grid;
	const RunRecord &r = ui.game.record();
	const bool slim = ui.narrow();
	const Rect w = window(ui, windowRect(ui), slim ? "records" : "Records", "RUN COMPLETE");
	const Rect t{w.x, w.y, w.w, w.h - 3}; // the button owns the bottom rows
	int y = para(gr, w, w.y, (slim ? "Milestone 1 cleared in " : "Cleared in ") + timeOf(ui.game, r.days) +
	         fmt(slim ? ". Best without hacks: %d." : ". Best possible without hacks: %d.", r.perfectDays), CS_BRIGHT);
	y = para(gr, w, y + 1, ui.game.newCombat() ? slim ? "project        cmds best grade" : "project           cmds   best   grade"
	                     : slim ? "project        days best grade"
	                            : "project           days   best   grade", CS_DIM);
	gr.hline(w.x, y++, textWidth(w.w), GL_HH, CS_GHOST);
	const int c1 = slim ? 15 : 18, c2 = slim ? 20 : 25, c3 = slim ? 25 : 32;
	for (int i = 0; i < r.projectsDone; ++i) {
		const ProjectDefinition &pd = projectDef(r.projectOrder[i]);
		gr.text(w.x, y, pd.name, CS_NORMAL);
		gr.text(w.x + c1, y, fmt("%d", r.daysPerProject[i]), CS_BRIGHT);
		gr.text(w.x + c2, y, fmt("%d", r.perfectPerProject[i]), CS_DIM);
		gr.text(w.x + c3, y, fmt(w.w < 32 ? "%d" : "%d/125", r.gradePerProject[i]),
		        r.gradePerProject[i] >= 125 ? CS_BRIGHT : CS_NORMAL);
		const int lost = r.daysPerProject[i] - r.perfectPerProject[i];
		if (!slim)
			gr.text(w.x + 43, y, lost > 0 ? timeOf(ui.game, lost) + " over the best" : "as fast as it gets", lost > 0 ? CS_DIM : CS_BRIGHT);
		++y;
		// A close call reads as a close call, not just a slower time.
		if (r.maxExtraPerProject[i] >= ui.game.escalationCap() &&
		    ui.game.config().telegraphs)
			y = para(gr, w, y, "!! a bug spread all the way", CS_ACCENT, 2);
	}
	const int slack = ui.game.deadline() - r.days;
	y = para(gr, w, y, fmt("TOTAL %d. ", r.days) + timeOf(ui.game, slack) + " of the deadline left.", CS_NORMAL);

	const int lost = r.days - r.perfectDays;
	y = para(gr, w, y + 1, lost < 0 ? "Faster than honest work allows. " + dayStory(ui.game)
	         : lost == 0 && !r.hacks ? std::string("That was the optimal line.")
	         : dayStory(ui.game), CS_NORMAL);
	if (!ui.game.newCombat()) y = para(gr, t, y, epLine(ui), CS_BRIGHT);
	// The record already includes this run; the outcome says what it changed.
	if (ui.outcome.beatBest)
		y = para(gr, t, y, fmt(ui.game.newCombat() ? "New personal best: %d commands, was %d." : "New personal best: day %d, was day %d.", r.days,
		                       ui.outcome.previousBest), CS_ACCENT);
	else if (ui.outcome.firstClear)
		y = para(gr, t, y, "Your first clear. That is the one to beat.", CS_BRIGHT);
	else if (ui.outcome.previousBest > 0)
		y = para(gr, t, y, fmt(ui.game.newCombat() ? "Personal best: %d commands." : "Personal best: day %d.", ui.outcome.previousBest), CS_DIM);
	y = para(gr, t, y, fmt("runs %d  cleared %d  blackholed %d",
	                       ui.rec.runs, ui.rec.clears, ui.rec.blackholed), CS_DIM);

	const int by = w.y + w.h - 3;
	if (by - y > 3) drawVerdict(ui, Rect{w.x, y + 1, w.w, by - y - 1});
	endButtons(ui, Rect{w.x, by, ui.canGear() ? std::min(w.w, 50) : std::min(w.w, 32), 3});
	if (CAN_QUIT && !slim) button(ui, Rect{w.x + (ui.canGear() ? 52 : 34), by, ui.canGear() ? 16 : 20, 3}, "[Q] quit", "q");
}

inline void drawRecords(Ui &ui) {
	CellGrid &gr = ui.grid;
	const Rect r = window(ui, windowRect(ui), ui.narrow() ? "records" : "Records", "esc closes");
	int y = para(gr, r, r.y + 1, ui.loginBuf + "'s record", CS_BRIGHT);
	y = para(gr, r, y + 1, fmt("runs        %d", ui.rec.runs), CS_NORMAL);
	y = para(gr, r, y, fmt("cleared     %d", ui.rec.clears), CS_NORMAL);
	y = para(gr, r, y, fmt("blackholed  %d", ui.rec.blackholed), CS_NORMAL);
	y = para(gr, r, y, ui.rec.bestScore ? fmt(ui.game.newCombat() ? "best        %d commands" : "best        day %d", ui.rec.bestScore)
	                                    : std::string("best        not yet"), CS_NORMAL);
	y = para(gr, r, y, fmt("best grade  %d/125", ui.rec.bestGrade), CS_NORMAL);
	if (!ui.game.newCombat())
		y = para(gr, r, y, fmt("eval points %d, %d ever earned", ui.rec.evalPoints, ui.rec.totalEpEarned), CS_NORMAL);
	y = para(gr, r, y + 1, ui.game.newCombat() ? "Score is the commands you needed. Lower is better." : "Score is the day you finished. Lower is better.", CS_DIM);
	button(ui, Rect{r.x, y + 1, std::min(r.w, 36), 3}, "[esc] close", "Esc");
}

inline void drawSettings(Ui &ui) {
	const Rect r = window(ui, windowRect(ui), ui.narrow() ? "settings" : "Settings", "esc closes");
	const bool wide = !ui.narrow();
	const Settings &s = ui.set;
	const auto onOff = [](bool b) { return std::string(b ? "on" : "off"); };
	const std::string rows[] = {
		"[1] sound          " + onOff(!s.muted),
		"[2] typing volume  " + fmt("%d/4", s.typingVolume),
		"[3] ui volume      " + fmt("%d/4", s.uiVolume),
		"[4] scanlines      " + (ui.narrow() ? std::string("n/a") : onOff(s.scanlines)),
		"[5] glow           " + onOff(s.glow),
		"[6] reduced motion " + onOff(ui.still()),
		"[7] daily rules    " + onOff(s.daily) + (ui.rulesDiffer() ? wide ? " (next run)" : ", next run" : ""),
	};
	const int total = ui.cfg.newCombat ? 6 : 7;
	static const char *kNum[] = {"1", "2", "3", "4", "5", "6", "7"};
	const int w = std::min(r.w, 44);
	int y = r.y + 1;
	if (wide) { // two columns
		const int half = r.w / 2;
		for (int i = 0; i < 6; ++i)
			button(ui, Rect{r.x + i % 2 * half, y + i / 2 * 4, half - i % 2, 3}, rows[i], kNum[i]);
		if (total > 6) button(ui, Rect{r.x, y + 12, half, 3}, rows[6], kNum[6]);
		button(ui, Rect{total > 6 ? r.x + half : r.x, y + 12, total > 6 ? half - 1 : half, 3}, "[esc] close", "Esc");
		return;
	}
	const int gap = r.h >= 3 * total + 5 ? 1 : 0;
	if (!gap) y = r.y;
	for (int i = 0; i < total; ++i, y += 3) button(ui, Rect{r.x, y, w, 3}, rows[i], kNum[i]);
	button(ui, Rect{r.x, y + gap, w, 3}, "[esc] close", "Esc");
}

inline void drawReadme(Ui &ui) {
	CellGrid &gr = ui.grid;
	const Rect r = window(ui, windowRect(ui), ui.narrow() ? "readme.txt" : "Manual", "esc closes");
	int y = r.y;
	const int gap = 1;
	const bool combat = ui.game.newCombat();
	if (combat) {
		const bool slim = ui.narrow();
		y = para(gr, r, r.y, "Two commands, then night: every bug does what its line says.", CS_BRIGHT);
		y = para(gr, r, y, slim ? "Right command: 2 work. Wrong one: 0, and that kind is out."
		         : "The right command does 2 work. A wrong one does 0, but rules that out.", CS_NORMAL);
		for (int t = 0; t < TOOL_COUNT; ++t)
			y = para(gr, r, y, std::string(toolCommand(t)) + ": " + combatTip(ui, t), CS_NORMAL);
		y = para(gr, r, y, slim ? "Twice a day: no extra." : "A command run twice in one day does no extra the second time.", CS_NORMAL);
		y = para(gr, r, y, slim ? "Bonus part: 125 and make -j, a free first day later on."
		         : "The bonus part: 125/125, and make -j, a free first day in later projects.", CS_NORMAL);
		y = para(gr, r, y, slim ? "2 work to go? Hack it, free. If seen, it is back."
		         : "2 work to go, no shield? Hack it, free. If seen: a command, and it is back.", CS_NORMAL);
	} else {
		const bool slim = ui.narrow();
		y = para(gr, r, y, "You fight projects with commands. Your deadline is your health bar.", CS_BRIGHT);
		const std::string bugs = "Every project hides " + bugsPhrase(ui.game.config()) + ". Read the symptoms, run the command that finds that ";
		y = para(gr, r, y, bugs + (slim ? "kind, then evaluate. A miss rules a kind out."
		         : "kind of bug, then book the evaluation. A command that "
		           "finds nothing rules that kind out. valgrind also says if the other bug is Memory."), CS_NORMAL);
		if (ui.game.daily()) {
			y = para(gr, r, y, slim ? "Daily rules: each day one command does 1 more. Know a bug before its first hit: +1. Not certain? Say sure first. If wrong, it grows by 1."
			         : "Daily rules: each day one command does 1 more. Know a bug's type before "
			           "its first hit: +1. Not shown, but sure? [C]. If wrong, it grows.", CS_BRIGHT);
			y = para(gr, r, y, slim ? "Bonus part: 125 and make -j. 1 to go? Hack it, if nobody looks."
			         : "Bonus part: 125/125 and a free first command later. 1 to go? "
			           "Hack it for no day. If seen: a day, and it is back.", CS_NORMAL);
		} else {
			y = para(gr, r, y, slim ? "Both fixed: 100. Bonus part: 125 and make -j, a free first command later on."
			         : "Both fixed: 100/100. The bonus part makes it 125, and the first one earns "
			           "make -j: the first command in every later project is free.", CS_NORMAL);
			y = para(gr, r, y, slim ? "One progress to go? Hack it, free. If seen: a day, and it is back."
			         : "One progress to go? Hack it for no day. If the evaluator reads the code, a "
			           "day is lost and the bug is back.", CS_NORMAL);
		}
		y = para(gr, r, y, slim ? "Every run pays Eval Points. Spend them on gear."
		         : "Every run pays Eval Points, lost ones too. Spend them on [G] gear.", CS_NORMAL);
	}
	if (!ui.narrow()) {
		y = para(gr, r, y, "[1][2] aim at a bug  [V] valgrind  [G] gdb  [S] strace  [D] hack", CS_DIM);
		y = para(gr, r, y, combat ? "[E] evaluate: passes a clean board, costs a command if a bug is left"
		         : "[E] evaluate: passes a clean board, costs a day if a bug is left", CS_DIM);
		y = para(gr, r, y, "[P] projects  [I] mail  [K] skills  [L] records  [Esc] close", CS_DIM);
	} else if (r.h > 26) {
		y = para(gr, r, y + 1, "Tap a bug to aim at it, then tap a command.", CS_DIM);
	}
	y = para(gr, r, y + (ui.narrow() && r.h > 26 ? gap : 0), kDisclaimer, CS_ACCENT);
	const int by = std::min(y + 1, r.y + r.h - 3);
	button(ui, Rect{r.x, by, std::min(r.w, 36), 3}, "[esc] close", "Esc");
}

// --- blackhole ---------------------------------------------------------------

inline void centred(Ui &ui, int y, const std::string &t, CellStyle s) {
	std::vector<std::string> lines;
	CellGrid::wrap(t, ui.grid.cols() - 2, lines);
	for (size_t i = 0; i < lines.size(); ++i)
		ui.grid.text((ui.grid.cols() - CellGrid::visualWidth(lines[i])) / 2,
		             y + static_cast<int>(i), lines[i], s);
}

// What the bugs of the unfinished project were.  Returns the next free row.
inline int drawLeftovers(Ui &ui, const Rect &r) {
	CellGrid &gr = ui.grid;
	const EncounterState &e = ui.game.encounter();
	// Lost on the bonus part: that is the bug worth showing.
	const int from = e.bonusOpen ? e.bugCount : 0, to = ui.game.openBugs();
	std::vector<std::vector<std::string> > lines(to);
	int h = 2;
	for (int i = from; i < to; ++i) {
		CellGrid::wrap(bugDef(e.bugs[i].def).symptom, r.w - 4, lines[i]);
		h += 1 + static_cast<int>(lines[i].size());
	}
	gr.box(r.x, r.y, r.w, h, CS_DIM, ui.narrow() ? projectDef(e.project).name
	       : std::string("WHAT WAS WRONG WITH ") + projectDef(e.project).name, CS_BRIGHT);
	int y = r.y + 1;
	for (int i = from; i < to; ++i) {
		const BugState &b = e.bugs[i];
		const int c = bugDef(b.def).category;
		gr.text(r.x + 2, y, fmt(r.w < 33 ? "%d " : "BUG %d ", i + 1) + categoryTag(c) + " " +
		        categoryGlyph(c) + " " + toolCommand(c), CS_BRIGHT);
		const std::string state = b.fixed ? "FIXED"
			: fmt("%d/%d", std::min(b.progress, ui.game.needFor(i)), ui.game.needFor(i));
		gr.text(r.x + r.w - 2 - CellGrid::visualWidth(state), y++, state, b.fixed ? CS_DIM : CS_ACCENT);
		for (size_t k = 0; k < lines[i].size(); ++k) gr.text(r.x + 2, y++, lines[i][k], CS_NORMAL);
	}
	return r.y + h;
}

inline void drawBlackhole(Ui &ui) {
	CellGrid &gr = ui.grid;
	const RunRecord &rr = ui.game.record();
	const bool slim = ui.narrow();
	int y = 1;
	if (slim) {
		headline(ui, y, 2.4f, "BLACK", CS_ERROR);
		headline(ui, y + 3, 2.4f, "HOLED", CS_ERROR);
		y += 7;
	} else {
		headline(ui, y, 4, "BLACKHOLED", CS_ERROR);
		y += 5;
	}
	const int w = std::min(80, gr.cols() - (slim ? 2 : 6));
	const Rect r{(gr.cols() - w) / 2, y, w, gr.rows() - y};
	const int left = static_cast<int>(ui.game.projectsRemaining().size());
	const auto say = [&](const std::string &t, CellStyle st) {
		std::vector<std::string> lines;
		CellGrid::wrap(t, gr.cols() - 2, lines); // as centred() does
		centred(ui, y, t, st);
		y += static_cast<int>(lines.size());
	};
	if (!slim) say(ui.loginBuf + " has been absorbed by the Black Hole.", CS_ERROR);
	say(fmt(ui.game.newCombat() ? rr.gaveUp ? "ended after %d of %d commands, " : "%d of %d commands, "
	        : rr.gaveUp ? "ended on day %d of %d, " : "day %d of %d, ", rr.days, ui.game.deadline()) +
	    fmt(left == 1 ? "%d project unfinished" : "%d projects unfinished", left), CS_NORMAL);
	say(dayStory(ui.game), CS_NORMAL);
	y += slim ? 0 : 1;
	const EncounterState &e = ui.game.encounter();
	if (e.project >= 0 && !e.passed) y = drawLeftovers(ui, Rect{r.x, y, w, 0});
	if (!ui.game.newCombat()) say(epLine(ui), CS_BRIGHT);
	if (!slim) say(fmt("Runs %d, cleared %d, blackholed %d.", ui.rec.runs, ui.rec.clears,
	                   ui.rec.blackholed), CS_DIM);
	const int bw = std::min(ui.canGear() ? 50 : 32, gr.cols() - 2);
	endButtons(ui, Rect{(gr.cols() - bw) / 2, std::min(y + (slim ? 0 : 1), gr.rows() - 3), bw, 3});
}

// --- gear locker -------------------------------------------------------------

inline void drawLocker(Ui &ui) {
	CellGrid &gr = ui.grid;
	const bool slim = ui.narrow();
	const Loadout on = loadoutOf(ui.rec);
	const int have = ui.rec.evalPoints;
	Rect at = windowRect(ui);
	if (!slim && !hasDesktop(ui.game.phase())) at.x = (gr.cols() - at.w) / 2; // no icons beside it
	const Rect r = window(ui, at, slim ? "gear locker" : "Gear locker",
	                      slim ? fmt("%d EP  %d/6", have, on.count()) : fmt("%d EP | equipped %d/6", have, on.count()));
	static const char *kNum[] = {"1", "2", "3", "4", "5", "6"};
	const int across = slim ? 1 : 2, w = r.w / across, h = slim ? 3 : 4;
	for (int i = 0; i < EQ_COUNT; ++i) {
		const EquipmentDefinition &d = equipmentDef(i);
		const bool owned = ownsEquipment(ui.rec, i), sel = i == ui.gearPos, can = !owned && have >= d.cost;
		const Rect b{r.x + i % across * w, r.y + i / across * h, w, h};
		const std::string state = on.has(i) ? (slim ? "ON" : "EQUIPPED") : owned ? (slim ? "OFF" : "OWNED (off)")
		                        : can && slim ? fmt("BUY %d", d.cost) : fmt("%d EP", d.cost) + (can ? " [BUY]" : "");
		ui.hit(b, kNum[i]);
		gr.box(b.x, b.y, b.w, b.h, sel ? CS_BRIGHT : CS_GHOST, (sel ? "\xE2\x96\xB6 " : "") + (slim ? std::string(d.shortName) : fmt("[%d] ", i + 1) + d.slot),
		       sel ? CS_BRIGHT : CS_NORMAL, state, on.has(i) || can ? CS_BRIGHT : CS_DIM);
		if (!slim) gr.textClipped(b.x + 2, b.y + 1, b.w - 4, d.name, owned || can ? CS_BRIGHT : CS_NORMAL);
		gr.textClipped(b.x + 2, b.y + h - 2, b.w - 4, d.brief, sel || owned ? CS_NORMAL : CS_DIM);
	}
	const EquipmentDefinition &d = equipmentDef(ui.gearPos);
	const int by = r.y + r.h - 3;
	int y = r.y + EQ_COUNT / across * h;
	const Rect text{r.x, y, r.w, by - y};
	y = para(gr, text, y, ui.gearSays.empty() ? d.effect : ui.gearSays, CS_BRIGHT);
	std::vector<std::string> flavor;
	CellGrid::wrap(d.flavor, textWidth(r.w), flavor);
	if (static_cast<int>(flavor.size()) <= by - y) para(gr, text, y, d.flavor, CS_DIM); // whole or not at all

	const bool owned = ownsEquipment(ui.rec, ui.gearPos), can = have >= d.cost;
	const std::string act = owned ? (on.has(ui.gearPos) ? "take it off" : "put it on")
	                      : can ? fmt("buy: %d EP", d.cost) : fmt("%d EP short", d.cost - have);
	const int a = slim ? r.w / 2 : 26, c = slim ? r.w - a : 20;
	button(ui, Rect{r.x, by, a, 3}, slim ? act : "[enter] " + act, "Enter", owned || can, !owned && !can);
	if (!slim) button(ui, Rect{r.x + a, by, r.w - a - c, 3}, ui.game.phase() == PHASE_MILESTONE_START ? "[R] start run" : "[R] run it again", "r");
	button(ui, Rect{r.x + r.w - c, by, c, 3}, "[esc] close", "Esc");
}

// ============================================================================

// A program opens by growing out of its icon: outlines only, nothing waits.
inline void drawZoom(Ui &ui) {
	const Rect &a = ui.zoomFrom;
	for (int i = 0; i < 4 && ui.zoom_ > 0.0f && a.w; ++i) {
		const float t = 1.0f - ui.zoom_ - 0.12f * i;
		if (t < 0.0f) break;
		const float x0 = a.x * (1 - t) + 0.4f * t, y0 = a.y * (1 - t);
		const float x1 = (a.x + a.w) * (1 - t) + (ui.grid.cols() - 0.4f) * t, y1 = (a.y + a.h) * (1 - t) + 21.6f * t;
		ui.frame(x0, y0, x1, y1, i ? CS_DIM : CS_BRIGHT);
	}
}

inline void compose(Ui &ui) {
	ui.grid.clear();
	ui.targets.clear();
	ui.over.clear();
	const Phase p = ui.game.phase();
	if (p == PHASE_LOGIN)     { drawLogin(ui);     return; }
	if (p == PHASE_BOOT)      { drawBoot(ui);      return; }
	const bool gone = p == PHASE_BLACKHOLE;
	if (gone && ui.app != APP_LOCKER) { drawBlackhole(ui); return; }
	if (ui.narrow()) { // no desktop, no menus
		if (ui.app == APP_DESK) ui.app = APP_NONE;
		ui.menu = 0;
	}

	switch (ui.app) {
		case APP_MAIL:       drawMail(ui, false);    break;
		case APP_README:     drawReadme(ui);         break;
		case APP_SETTINGS:   drawSettings(ui);       break;
		case APP_RECORDS:    drawRecords(ui);        break;
		case APP_SKILLS:     drawSkillsInfo(ui);     break;
		case APP_INTRA:      drawFolder(ui, false);  break;
		case APP_TERMINAL:   drawIdle(ui);           break;
		case APP_LOCKER:     drawLocker(ui);         break;
		case APP_DESK:       break;
		case APP_NONE:
			switch (p) {
				case PHASE_MILESTONE_START: drawMail(ui, true); break;
				case PHASE_PROJECT_SELECT:  drawFolder(ui, true); break;
				case PHASE_ENCOUNTER:       drawTerminal(ui);   break;
				case PHASE_UPGRADE:         drawUpgrade(ui);    break;
				case PHASE_RUN_SUMMARY:     drawReport(ui);     break;
				default: break;
			}
	}
	if (gone) return; // there is no desktop to go back to
	if (ui.narrow()) { drawTaskbar(ui); return; }
	if (ui.menu) { // a click beside an open menu closes it
		ui.targets.clear();
		ui.hit(0, 0, ui.grid.cols(), ui.grid.rows(), "Esc");
	}
	selectFront(ui);
	if (fullScreen(ui)) { drawStatus(ui); drawZoom(ui); return; }
	drawIcons(ui);
	drawStatus(ui);
	drawMenuBar(ui);
	drawOpenMenu(ui);
}

} // namespace codam
