// ============================================================================
//  The loop, the input and the pixels.  The screen is an old PC: the desktop
//  (chrome.h) and its programs (programs.h) sit on a CellGrid and nothing else.
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "raylib.h"

#include "programs.h"
#include "sound.h"

namespace codam {

// --- geometry ----------------------------------------------------------------
// One cell is 11x22 CSS pixels with 18px text.  The canvas is drawn in device
// pixels, so these are those numbers times the screen's pixel ratio.
static int CELLW = 11, CELLH = 22;
// Of the font's whole line, which is 1.32 times the size of its letters.
static int FONTSIZE = 24;

// --- phosphor -----------------------------------------------------------------
// Green only; amber is kept for danger.  Every colour that carries text is at
// least 4.5:1 against the background.
#if defined(PLATFORM_WEB)
// The page adds the canvas to the glass behind it as light, so black is clear.
static const Color kBackground = {   0,   0,   0, 255 };
#else
static const Color kBackground = {   5,  11,   6, 255 }; // #050B06
#endif
static const Color kBarFill    = {  18,  70,  22, 255 };
static const Color kLitFill    = { 150, 238, 124, 255 };
static const Color kFrame      = { 128, 200, 102, 255 }; // lines, never text
static const Color kPalette[CS_COUNT] = {
	{  74, 146,  70, 255 }, // ghost   -- struck-out and finished things
	{ 126, 200, 108, 255 }, // dim
	{ 158, 240, 130, 255 }, // normal
	{ 186, 252, 154, 255 }, // bright
	{ 255, 188,  10, 255 }, // accent  #FFBC0A danger
	{   5,  11,   6, 255 }, // invert  on a lit cell
	{ 255, 188,  10, 255 }, // error   amber too, always with a word
	{ 186, 252, 154, 255 }, // bar     on kBarFill
};

static bool isRule(int glyph) { return glyph >= 0x2500 && glyph < 0x2580; }

// Rules are drawn rather than typed, joined exactly to their neighbours at every
// size: single ones solid, for boxes, double ones a dash per cell, to separate.
static void drawRule(int glyph, int x, int y, Color col, bool strong) {
	const int t = std::max(1, (CELLH + 8) / (strong ? 11 : 14));
	const int mx = x + (CELLW - t) / 2, my = y + (CELLH - t) / 2;
	const int gap = std::max(2, CELLW / 4), vgap = std::max(2, CELLH / 6);
	bool l = false, r = false, u = false, d = false;
	switch (glyph) {
		case GL_H:  DrawRectangle(x, my, CELLW, t, col); return;
		case GL_V:  DrawRectangle(mx, y, t, CELLH, col); return;
		case GL_HH:
			DrawRectangle(x + gap / 2, my, CELLW - gap, t, col); return;
		case GL_VV:
			DrawRectangle(mx, y + vgap / 2, t, CELLH - vgap, col); return;
		case GL_TL: r = d = true; break;
		case GL_TR: l = d = true; break;
		case GL_BL: r = u = true; break;
		case GL_BR: l = u = true; break;
		default:    l = r = u = d = true; break;
	}
	if (l) DrawRectangle(x, my, mx + t - x, t, col);
	if (r) DrawRectangle(mx, my, x + CELLW - mx, t, col);
	if (u) DrawRectangle(mx, y, t, my + t - y, col);
	if (d) DrawRectangle(mx, my, t, y + CELLH - my, col);
}

// The outlined icons are drawn too: from a font they fill in at this size.
static bool isIcon(int glyph) { return glyph == 0x25A0 || glyph == 0x25A1 || glyph == 0x25A3 || glyph == 0x25C9; }

static void drawIcon(int glyph, int x, int y, Color col) {
	const int side = std::max(7, CELLH * 7 / 10), t = std::max(2, (side + 2) / 4);
	const int left = x + (CELLW - side) / 2, top = y + (CELLH - side) / 2;
	if (glyph == 0x25C9) { // settings: a dial
		const Vector2 mid = { left + side / 2.0f, top + side / 2.0f };
		DrawRing(mid, side / 2.0f - t * 0.75f, side / 2.0f, 0, 360, 48, col);
		DrawCircleV(mid, side / 7.0f, col);
		return;
	}
	if (glyph == 0x25A0) {
		DrawRectangle(left, top, side, side, col);
		return;
	}
	DrawRectangle(left, top, side, t, col);
	DrawRectangle(left, top + side - t, side, t, col);
	DrawRectangle(left, top + t, t, side - 2 * t, col);
	DrawRectangle(left + side - t, top + t, t, side - 2 * t, col);
	if (glyph == 0x25A3) // mail: a slot with something in it
		DrawRectangle(left + side / 2 - side / 5, top + (side - t) / 2, side / 5 * 2, t, col);
}

// One segment of a meter: lit, or only its outline.
static void drawSegment(int x, int y, Color col, bool lit) {
	const int gap = std::max(1, CELLW / 8), top = CELLH / 6;
	const int w = CELLW - gap, h = CELLH - 2 * top, t = std::max(1, CELLH / 18);
	if (lit) { DrawRectangle(x, y + top, w, h, col); return; }
	DrawRectangle(x, y + top, w, t, col);
	DrawRectangle(x, y + top + h - t, w, t, col);
	DrawRectangle(x, y + top, t, h, col);
	DrawRectangle(x + w - t, y + top, t, h, col);
}

static void drawPixels(const char *const *rows, int w, int h, float x, float y,
                       float px, float py, Color lit, Color half) {
	for (int j = 0; j < h; ++j) {
		const int y0 = static_cast<int>(y + j * py + 0.5f), y1 = static_cast<int>(y + (j + 1) * py + 0.5f);
		for (int i = 0; i < w;) { // runs of one shade in one go
			int e = i;
			while (e < w && rows[j][e] == rows[j][i]) ++e;
			const int x0 = static_cast<int>(x + i * px + 0.5f), x1 = static_cast<int>(x + e * px + 0.5f);
			if (rows[j][i] == '#')      DrawRectangle(x0, y0, x1 - x0, y1 - y0, lit);
			else if (rows[j][i] == '+') DrawRectangle(x0, y0, x1 - x0, y1 - y0, half);
			i = e;
		}
	}
}

static bool heavyStyle(int s) { return s != CS_GHOST && s != CS_DIM && s != CS_NORMAL; }

// One atlas for each size of text, so that none is stretched.
struct Faces { Font font, bold, small, large, largeBold; };
static int sizeOf(float scale) { return std::max(1, static_cast<int>(FONTSIZE * scale + 0.5f)); }

// Pictures, headlines and ruled lines, over the grid.
static void blitOver(const Ui &ui, const Faces &f, float ox, float oy) {
	const int t = std::max(1, (CELLH + 8) / 14);
	for (const Draw &d : ui.over) {
		const float x = ox + d.x * CELLW, y = oy + d.y * CELLH;
		const float w = d.w * CELLW, h = d.h * CELLH;
		const bool ink = d.kind == D_LINE || d.kind == D_DASH;
		const Color col = ink && d.style == CS_GHOST ? kFrame : kPalette[d.style];
		switch (d.kind) {
			case D_TEXT: {
				const std::vector<int> cps = CellGrid::decode(d.text);
				const bool heavy = heavyStyle(d.style);
				const Font &face = d.w == TEXT_SMALL ? f.small : d.w == TEXT_LARGE
					? (heavy ? f.largeBold : f.large) : heavy ? f.bold : f.font;
				const float size = static_cast<float>(sizeOf(d.w));
				for (size_t i = 0; i < cps.size(); ++i)
					if (cps[i] != ' ')
						DrawTextCodepoint(face, cps[i], Vector2{std::floor(x + i * CELLW * d.w + 0.5f),
						                  std::floor(y + (CELLH - size) / 2 + 0.5f)}, size, col);
				break;
			}
			case D_BIG: {
				const float px = h / 8;
				float at = x;
				for (size_t i = 0; i < d.text.size(); ++i, at += 8 * px)
					for (const BigGlyph &g : kBig)
						if (g.ch == d.text[i]) drawPixels(g.rows, 7, 8, at, y, px, px, col, col);
				break;
			}
			case D_SPRITE: {
				const float px = w / d.art->w;
				const Color half = { static_cast<unsigned char>(col.r * 2 / 5), static_cast<unsigned char>(col.g / 2),
				                     static_cast<unsigned char>(col.b * 2 / 5), 255 };
				drawPixels(d.art->rows, d.art->w, d.art->h, x, y, px, px,
				           d.style == CS_BRIGHT ? kLitFill : col, half);
				break;
			}
			case D_ICON: {
				const float px = std::max(1.0f, std::floor(CELLH / 20.4f + 0.45f));
				const Color half = { 62, 120, 54, 255 };
				drawPixels(d.art->rows, d.art->w, d.art->h, std::floor(x - d.art->w * px / 2),
				           std::floor(y - d.art->h * px / 2), px, px, kLitFill, half);
				break;
			}
			case D_MENUBAR: { // follows the glass round its corners; a fine weave of dots
				const int n = static_cast<int>(h), step = std::max(3, CELLH / 5);
				const auto inset = [&](int j) {
					const float t = 1.0f - static_cast<float>(j) / n;
					return static_cast<int>(CELLW * (0.2f + 2.4f * t * t));
				};
				for (int j = 0; j < n; ++j)
					DrawRectangle(static_cast<int>(x) + inset(j), static_cast<int>(y) + j,
					              static_cast<int>(w) - 2 * inset(j), 1, kLitFill);
				const int dot = std::max(1, CELLH / 20);
				for (int j = 1, k = 0; j + dot < n; j += step / 2 + 1, ++k)
					for (int i = inset(j) + (k % 2) * step / 2; i < w - inset(j) - dot; i += step)
						DrawRectangle(static_cast<int>(x) + i, static_cast<int>(y) + j, dot, dot,
						              Color{ 118, 204, 96, 255 });
				break;
			}
			case D_LINE:
				DrawRectangle(static_cast<int>(x), static_cast<int>(y), std::max(t, static_cast<int>(w) + t * (h == 0)),
				              std::max(t, static_cast<int>(h) + t * (w == 0)), col);
				break;
			case D_DASH: {
				const bool across = w >= h;
				const float len = across ? w : h, dash = CELLW * 0.62f, step = CELLW * 0.9f;
				for (float at = 0; at < len; at += step) {
					const int n = static_cast<int>(std::min(dash, len - at));
					if (across) DrawRectangle(static_cast<int>(x + at), static_cast<int>(y), n, t, col);
					else        DrawRectangle(static_cast<int>(x), static_cast<int>(y + at), t, n, col);
				}
				break;
			}
			case D_FILL:
				DrawRectangle(static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h),
				              d.style == CS_BAR ? kBarFill : d.style == CS_GHOST ? kBackground : kLitFill);
				break;
		}
	}
}

// Where the grid starts: in the middle of a full screen window.
static Vector2 gridOrigin(const Ui &ui) {
#if !defined(PLATFORM_WEB)
	if (platformFull())
		return Vector2{std::max(0.0f, std::floor((GetScreenWidth() - ui.grid.cols() * CELLW) / 2.0f)),
		               std::max(0.0f, std::floor((GetScreenHeight() - ui.grid.rows() * CELLH) / 2.0f))};
#endif
	(void)ui;
	return Vector2{0.0f, 0.0f};
}

static void blit(Ui &ui, const Faces &faces, float shakeX, float shakeY) {
	const Font &font = faces.font, &bold = faces.bold;
	ClearBackground(kBackground);
	const int cols = ui.grid.cols(), rows = ui.grid.rows();
	// Text sits in the middle of a line that may be taller than it.
	const float drop = (CELLH - FONTSIZE) / 2.0f;
	const int px = static_cast<int>(shakeX), py = static_cast<int>(shakeY);

	for (int y = 0; y < rows; ++y) {
		for (int x = 0; x < cols; ++x) {
			const Cell &c = ui.grid.at(x, y);
			Vector2 pos = { static_cast<float>(px + x * CELLW),
			                      static_cast<float>(py + y * CELLH) + drop };
			if (c.style == CS_INVERT)
				DrawRectangle(px + x * CELLW, py + y * CELLH, CELLW, CELLH, kLitFill);
			else if (c.style == CS_BAR)
				DrawRectangle(px + x * CELLW, py + y * CELLH, CELLW, CELLH, kBarFill);
			if (c.glyph == ' ' || c.glyph == 0) continue;
			const bool rule = isRule(c.glyph);
			const Color col = (rule && c.style == CS_GHOST) ? kFrame : kPalette[c.style];
			if (rule) {
				if (ui.set.glow && c.style == CS_BRIGHT) {
					Color halo = col;
					halo.a = 40;
					drawRule(c.glyph, px + x * CELLW, py + y * CELLH - 1, halo, true);
					drawRule(c.glyph, px + x * CELLW, py + y * CELLH + 1, halo, true);
				}
				drawRule(c.glyph, px + x * CELLW, py + y * CELLH, col, c.style == CS_BRIGHT);
				continue;
			}
			if (c.glyph == GL_BLOCK || c.glyph == GL_SHADE1) {
				drawSegment(px + x * CELLW, py + y * CELLH, col, c.glyph == GL_BLOCK);
				continue;
			}
			if (isIcon(c.glyph)) {
				drawIcon(c.glyph, px + x * CELLW, py + y * CELLH, c.style == CS_BRIGHT ? kLitFill : col);
				continue;
			}
			const bool heavy = heavyStyle(c.style);
			const Font &face = heavy ? bold : font;
			// Icons and category shapes fill their cell and a little more.
			const bool shape = c.glyph >= 0x25A0 && c.glyph <= 0x25CF;
			const float size = shape ? FONTSIZE * 1.15f : FONTSIZE;
			if (shape) {
				pos.x -= FONTSIZE * 0.034f;
				pos.y -= FONTSIZE * 0.075f;
			}
			// Phosphor bloom, but only where the eye is meant to go -- cheap,
			// and it keeps body text crisp.
			if (ui.set.glow && (c.style == CS_BRIGHT || c.style == CS_ACCENT ||
			                    c.style == CS_ERROR)) {
				Color halo = col;
				halo.a = 30;
				const float s = std::max(1.0f, CELLH / 22.0f);
				for (int d = 0; d < 4; ++d) {
					const Vector2 o = { pos.x + (d == 0 ? -s : d == 1 ? s : 0.f),
					                    pos.y + (d == 2 ? -s : d == 3 ? s : 0.f) };
					DrawTextCodepoint(face, c.glyph, o, size, halo);
				}
			}
			DrawTextCodepoint(face, c.glyph, pos, size, shape && c.style == CS_BRIGHT ? kLitFill : col);
		}
	}

	blitOver(ui, faces, static_cast<float>(px), static_cast<float>(py));

	// Scanlines: under 8% and never on a small screen.
	if (ui.set.scanlines && !ui.narrow()) {
		const Color line = { 0, 0, 0, 20 };
		for (int y = 0; y < rows * CELLH; y += 3)
			DrawRectangle(0, y, cols * CELLW, 1, line);
	}
}

// ============================================================================
//  Input
// ============================================================================

struct Keys {
	std::string chars;   // printable, lowercased
	bool enter = false, backspace = false, up = false, down = false;
	bool left = false, right = false, space = false, escape = false;
	bool clicked = false; // by a mouse, which makes its own sound
};

static Keys keysFor(const std::string &name) {
	Keys k;
	if (name == "Enter")      k.enter = true;
	else if (name == "Esc")   k.escape = true;
	else if (name == "Space") k.space = true;
	else if (name == "Back")  k.backspace = true;
	else if (name == "Left")  k.left = true;
	else if (name == "Right") k.right = true;
	else if (name == "Up")    k.up = true;
	else if (name == "Down")  k.down = true;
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
		const Vector2 at = gridOrigin(ui);
		const int mx = static_cast<int>(GetMousePosition().x - at.x) / CELLW;
		const int my = static_cast<int>(GetMousePosition().y - at.y) / CELLH;
		for (size_t i = ui.targets.size(); i-- > 0;) {
			const Target &t = ui.targets[i];
			if (mx >= t.x && mx < t.x + t.w && my >= t.y && my < t.y + t.h) {
				out.push_back(keysFor(t.key));
				out.back().clicked = true;
				break;
			}
		}
	}
#else
	(void)ui;
#endif
	return out;
}

// The gear locker.  Returns true if the press was used up.
static bool handleLocker(Ui &ui, const Keys &k, char c) {
	if (ui.app != APP_LOCKER) {
		if (c != 'g' || !ui.canGear()) return false;
		ui.app = APP_LOCKER;
		ui.gearSays.clear();
		return true;
	}
	const int across = ui.narrow() ? 1 : 2;
	int to = ui.gearPos;
	if (c >= '1' && c < '1' + EQ_COUNT) to = c - '1';
	else if (k.up)    to -= across;
	else if (k.down)  to += across;
	else if (k.left)  to -= 1;
	else if (k.right) to += 1;
	else if (k.enter || k.space) { ui.useGear(); return true; }
	else if (c == 'g' || k.escape) { ui.app = behind(ui); return true; }
	else if (c == 'r') {
		if (ui.game.phase() != PHASE_MILESTONE_START) { ui.runAgain(); return true; }
		ui.app = APP_NONE;
		ui.game.beginMilestone();
		return true;
	}
	else return false;
	if (to >= 0 && to < EQ_COUNT && to != ui.gearPos) {
		ui.gearPos = to;
		ui.gearSays.clear();
	}
	return true;
}

// The keys that belong to the desktop rather than to the run.  Returns true if
// the press was used up.
static bool handleDesktop(Ui &ui, const Keys &k) {
	const Phase p = ui.game.phase();
	if (p == PHASE_LOGIN) return false; // every letter is part of the name
	const char c = k.chars.empty() ? 0 : static_cast<char>(::tolower(k.chars[0]));
	if (c == 'm') { ui.set.reducedMotion = !ui.set.reducedMotion; ui.set.store(); return true; }
	if (c == 'n') { ui.set.muted = !ui.set.muted; ui.set.store(); return true; }
	if (!ui.menu && handleLocker(ui, k, c)) return true;
	if (!hasDesktop(p)) return false;
	const bool wide = !ui.narrow();
	if (c == 'x' && ui.game.lost()) { // from any window
		Action a; a.kind = ACT_GIVE_UP;
		ui.doAction(a);
		ui.menu = 0;
		return true;
	}
	if (wide && ui.menu) {
		const int n = static_cast<int>(menuItems(ui, ui.menu).size());
		if (k.up || k.down) { ui.menuPos = (ui.menuPos + (k.down ? 1 : n - 1)) % n; return true; }
		if (k.left || k.right) {
			ui.menu = (ui.menu - 1 + (k.right ? 1 : MENU_TOTAL - 1)) % MENU_TOTAL + 1;
			ui.menuPos = 0;
			return true;
		}
		if (k.enter)              { chooseMenu(ui, ui.menu, ui.menuPos); return true; }
		if (c >= '1' && c < '1' + n) { chooseMenu(ui, ui.menu, c - '1'); return true; }
		const int was = ui.menu;
		ui.menu = 0;
		if (!c || c == kMenus[was - 1].key[0]) return true; // Esc, or its own key again
	}
	for (int i = 0; wide && i < MENU_TOTAL; ++i)
		if (c && c == kMenus[i].key[0]) { ui.menu = i + 1; ui.menuPos = 0; return true; }
	if (wide && ui.app == APP_DESK) { // the bare desktop: pick an icon
		if (k.up && ui.icon >= 2)                       ui.icon -= 2;
		else if (k.down && ui.icon + 2 < appTotal(ui))     ui.icon += 2;
		else if (k.left && ui.icon % 2)                 --ui.icon;
		else if (k.right && !(ui.icon % 2) && ui.icon + 1 < appTotal(ui)) ++ui.icon;
		else if (k.enter) {
			openApp(ui, kApps[ui.icon].app);
			return true; // opening it is all this press does
		}
	} else if (k.escape && ui.app != APP_NONE) {
		ui.app = behind(ui);
		return true;
	} else if (k.escape && wide) {
		ui.app = APP_DESK;
		return true;
	}
	for (int i = 0; i < APP_ALL - 1; ++i) { // the locker has seen its key
		if (c != kApps[i].key[0]) continue;
		const App a = kApps[i].app;
		// Choosing the program the run is in just brings it back.
		if (a == ui.app) ui.app = behind(ui);
		else openApp(ui, a);
		return true;
	}
	if (ui.app == APP_INTRA && tryFolder(ui, c)) return true;
	if (ui.app == APP_SETTINGS && c >= '1' && c <= (ui.cfg.newCombat ? '6' : '7')) {
		Settings &s = ui.set;
		switch (c) {
			case '1': s.muted = !s.muted; break;
			case '2': s.typingVolume = (s.typingVolume + 1) % 5; break;
			case '3': s.uiVolume = (s.uiVolume + 1) % 5; break;
			case '4': s.scanlines = !s.scanlines; break;
			case '5': s.glow = !s.glow; break;
			case '6': s.reducedMotion = !s.reducedMotion; break;
			case '7': ui.switchRules(); break;
		}
		s.store();
		return true;
	}
	// An open window covers the run: it must not be played blind.
	return ui.app != APP_NONE;
}

static void handleInput(Ui &ui, const Keys &k, bool &quit) {
	if (k.space && ui.revealing()) { ui.skipReveal(); return; }
	if (handleDesktop(ui, k)) return;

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
					ui.rec = SaveRecord(); // nobody inherits another login's record
					loadSave(ui.loginBuf, ui.rec, ui.saveGame());
					ui.onPassword = true;
				} else {
					ui.startRun();      // phase becomes PHASE_BOOT
					ui.bootTime_ = 0.0f;
					// Returning players have seen the boot.
					if (ui.rec.runs > 0 && !ui.scripted) ui.game.dismissBoot();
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
			if (k.up || k.left)    ui.menuIndex = (ui.menuIndex + n - 1) % n;
			if (k.down || k.right) ui.menuIndex = (ui.menuIndex + 1) % n;
			for (size_t i = 0; i < k.chars.size(); ++i) {
				const int d = k.chars[i] - '1';
				if (tryFolder(ui, k.chars[i])) return;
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
				for (int b = 0; b < ui.game.openBugs(); ++b) {
					const int cand = (ui.targetBug + 1 + b) % ui.game.openBugs();
					if (!e.bugs[cand].fixed) { ui.targetBug = cand; ui.sure = false; break; }
				}
			}
			for (size_t i = 0; i < k.chars.size(); ++i) {
				const char c = static_cast<char>(::tolower(k.chars[i]));
				if (c >= '1' && c <= '0' + ui.game.openBugs()) {
					const int b = c - '1';
					if (!e.bugs[b].fixed && b != ui.targetBug) { ui.targetBug = b; ui.sure = false; }
				} else if (c == 'v' || c == 'g' || c == 's') {
					Action a; a.kind = ACT_COMMAND; a.bug = ui.targetBug;
					a.tool = (c == 'v') ? TOOL_VALGRIND : (c == 'g') ? TOOL_GDB : TOOL_STRACE;
					a.call = ui.calling() && ui.game.canCall(a.bug, a.tool);
					ui.doAction(a);
					return;
				} else if (c == 'd' && ui.hackTarget() >= 0) {
					Action a; a.kind = ACT_HACK; a.bug = ui.hackTarget();
					ui.doAction(a);
					return;
				} else if (c == 'c' && ui.game.canCall(ui.targetBug)) {
					ui.sure = !ui.sure;
					ui.skipReveal();
				} else if (c == '?') {
					ui.tips = !ui.tips;
					ui.skipReveal();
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
				if (c == 'r') { ui.runAgain(); return; }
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
	Faces       faces;
	std::string screenshot, script;
	size_t      scriptPos    = 0;
	int         frameLimit   = 0;
	int         frame        = 0;
	bool        scripted     = false;
	int         viewW = 0, viewH = 0;
	float       viewDpr      = 0.0f;
	Speaker     speaker;
	float       clock        = 0.0f;
	bool        report       = false;
	bool        quit         = false;
	bool        savedThisRun = false;
};

static AppRuntime *gApp = nullptr;

// What just happened, in sound: the key or the mouse button itself, and
// something heavier at the run's turning points.
static void press(AppRuntime &A, const Keys &k) {
	Ui &ui = A.ui;
	const Phase phase = ui.game.phase();
	const size_t said = ui.game.log().size();
	const uint32_t owned = ui.rec.gearOwned;
	handleInput(ui, k, A.quit);

	if (!k.clicked) A.speaker.hand(ui.set, k.enter || k.space || k.chars == " " ? BANK_WIDE : BANK_KEY);
	if (phase != PHASE_LOGIN && ui.rec.gearOwned != owned) A.speaker.ui(ui.set, BANK_PASS);
	if (ui.game.phase() != phase) {
		if (ui.game.phase() == PHASE_BLACKHOLE) A.speaker.ui(ui.set, BANK_DOOM);
		else if (phase == PHASE_ENCOUNTER)      A.speaker.ui(ui.set, BANK_PASS);
	} else if (phase == PHASE_ENCOUNTER) {
		for (size_t i = said; i < ui.game.log().size(); ++i)
			if (ui.game.log()[i].style == ST_ACCENT) { A.speaker.ui(ui.set, BANK_ERROR); return; }
	}
}

// What the page (and the browser tests) may know about the game.
static void publish(Ui &ui) {
	static const char *kPhase[] = {"login", "boot", "milestone", "select",
	                               "encounter", "upgrade", "summary", "blackhole"};
	platformPublish(kPhase[ui.game.phase()], ui.seed, ui.rec.runs, ui.game.day(),
	                ui.set.muted ? 0 : ui.set.uiVolume, ui.set.muted ? 0 : ui.set.typingVolume,
	                ui.game.boostToday() >= 0 ? toolCommand(ui.game.boostToday()) : "",
	                ui.targets, ui.grid.cols(), ui.grid.rows());
}

// JetBrains Mono is the reference face, but any monospace with box-drawing
// glyphs will do.  Tried in order so a local build works without setup.
static Font loadTerminalFont(int size, bool bold) {
	// ASCII plus the box-drawing and geometric shapes the UI is built from.
	std::vector<int> cps;
	for (int c = 32; c < 127; ++c) cps.push_back(c);
	cps.push_back(0x00B7);
	cps.push_back(0x2014);
	for (int c = 0x2190; c <= 0x2193; ++c) cps.push_back(c);
	for (int c = 0x2500; c <= 0x25CF; ++c) cps.push_back(c);
	const char *kPaths[] = {
#if defined(PLATFORM_WEB)
		bold ? "bold.ttf" : "font.ttf",
#endif
		bold ? "assets/JetBrainsMono-Bold.ttf" : "assets/JetBrainsMono-Medium.ttf",
		"/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
		"/usr/share/fonts/TTF/DejaVuSansMono.ttf",
		"/Library/Fonts/DejaVuSansMono.ttf",
		"/System/Library/Fonts/Menlo.ttc",
		"C:/Windows/Fonts/consola.ttf",
	};
	for (size_t i = 0; i < sizeof(kPaths) / sizeof(kPaths[0]); ++i) {
		Font f = LoadFontEx(kPaths[i], size, cps.data(), static_cast<int>(cps.size()));
		if (f.texture.id != 0) {
			SetTextureFilter(f.texture, TEXTURE_FILTER_BILINEAR);
			return f;
		}
	}
	return GetFontDefault();
}

static Faces loadFaces() {
	return Faces{ loadTerminalFont(FONTSIZE, false), loadTerminalFont(FONTSIZE, true),
	              loadTerminalFont(sizeOf(TEXT_SMALL), true), loadTerminalFont(sizeOf(TEXT_LARGE), false),
	              loadTerminalFont(sizeOf(TEXT_LARGE), true) };
}

static void unloadFaces(Faces &f) {
	for (Font *p : {&f.font, &f.bold, &f.small, &f.large, &f.largeBold}) UnloadFont(*p);
}

// Fits the grid to the room there is.  On a desk the glass is always 93 x 25
// and the page says how big it is; below 900px the phone layout is used.
static void fitScreen(AppRuntime &A) {
	int w, h;
	float dpr;
	if (!platformViewport(w, h, dpr)) return;
	if (w == A.viewW && h == A.viewH && dpr == A.viewDpr) return;
	A.viewW = w;
	A.viewH = h;
	A.viewDpr = dpr;

	int cols = w / 11, rows = h / 22;
	if (!platformDesktop()) {
		cols = std::max(31, std::min(cols, 59));
		rows = std::max(28, std::min(rows, 40));
	} else {
		cols = 93;
		rows = 25;
	}
	const float scale = std::min(1.0f, std::min(w / (cols * 11.0f), h / (rows * 22.0f)));
	int size;
	if (platformDesktop()) {
		// Fill the glass; it has room to spare at the sides, so round up there.
		CELLW = std::max(1, static_cast<int>(w * dpr / cols + 0.5f));
		CELLH = std::max(2, static_cast<int>(h * dpr / rows));
		size = std::max(1, std::min(static_cast<int>(CELLW * 2.2f), CELLH * 13 / 10));
	} else {
		CELLW = std::max(1, static_cast<int>(11 * scale * dpr));
		CELLH = std::max(2, static_cast<int>(22 * scale * dpr));
		size = std::max(1, static_cast<int>(24 * scale * dpr + 0.5f));
	}
	if (size != FONTSIZE) {
		unloadFaces(A.faces);
		FONTSIZE = size;
		A.faces = loadFaces();
	}
	A.ui.grid = CellGrid(cols, rows);
#if !defined(PLATFORM_WEB)
	if (!platformFull())
#endif
	SetWindowSize(cols * CELLW, rows * CELLH);
	platformCanvasSize(cols * CELLW / dpr, rows * CELLH / dpr);
}

static void frameStep() {
	AppRuntime &A = *gApp;
	Ui &ui = A.ui;

#if !defined(PLATFORM_WEB)
	if (IsKeyPressed(KEY_F11)) platformSetFull(!platformFull());
#endif
	fitScreen(A);
	const float dt = A.scripted ? (1.0f / 60.0f) : GetFrameTime();
	ui.blink_ = std::fmod(ui.blink_ + dt, 1.0f);
	A.clock += dt;
	// The boot screen prints nine lines a second; output types itself.
	const bool booting = ui.game.phase() == PHASE_BOOT && ui.bootTime_ < 1.0f;
	if (ui.game.phase() == PHASE_BOOT) ui.bootTime_ += dt;
	if (ui.advanceReveal(dt) > 0 || (booting && !ui.still())) A.speaker.type(ui.set, A.clock);
	if (ui.zoom_ > 0.0f) ui.zoom_ = std::max(0.0f, ui.zoom_ - dt * 4.5f);
	if (ui.shake_ > 0.0f) ui.shake_ = std::max(0.0f, ui.shake_ - dt * 26.0f);

#if !defined(PLATFORM_WEB)
	if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))  A.speaker.hand(ui.set, BANK_MOUSE);
	if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) A.speaker.hand(ui.set, BANK_MOUSE_UP);
#endif
	if (!A.scripted || (A.frame % 2 == 0)) {
		const std::vector<Keys> keys = gatherKeys(ui, A.script, A.scriptPos, A.scripted);
		for (size_t i = 0; i < keys.size(); ++i) press(A, keys[i]);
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
	const Vector2 at = gridOrigin(ui);
	blit(ui, A.faces, at.x + sx, at.y + sy);
	EndDrawing();

	A.frame++;
	if (A.frameLimit && A.frame >= A.frameLimit) {
		if (!A.screenshot.empty()) TakeScreenshot(A.screenshot.c_str());
		A.quit = true;
	}
}

int runApp(int argc, char **argv) {
	static AppRuntime app;
	gApp = &app;
	Ui &ui = app.ui;

	bool seedGiven = false, daily = false;
#if defined(CODAM_NEW_COMBAT)
	ui.cfg = newCombatConfig(); // the separate version: make web-new
#endif
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if      (a == "--seed"       && i + 1 < argc) { ui.seed = std::strtoull(argv[++i], nullptr, 10); seedGiven = true; }
		else if (a == "--user"       && i + 1 < argc) { ui.loginBuf = argv[++i];
		                                                ui.onPassword = true; }
		else if (a == "--screenshot" && i + 1 < argc) app.screenshot = argv[++i];
		else if (a == "--frames"     && i + 1 < argc) app.frameLimit = std::atoi(argv[++i]);
		else if (a == "--script"     && i + 1 < argc) { app.script = argv[++i];
		                                                app.scripted = true;
		                                                ui.scripted = true;
		                                                ui.forceStill = true; }
		else if (a == "--deadline"   && i + 1 < argc) ui.cfg.milestoneDeadline = ui.deadlineForced = std::atoi(argv[++i]);
		else if (a == "--daily")                      daily = true;
		else if (a == "--gear"       && i + 1 < argc) ui.gearForced = static_cast<int>(std::strtoul(argv[++i], nullptr, 0) & Loadout::ALL);
		else if (a == "--new-combat")                 ui.cfg = newCombatConfig();
		else if (a == "--reduced-motion")             ui.forceStill = true;
		else if (a == "--report")                     app.report = true;
	}

	// Every session gets its own boards; replays stay on the seed they were made for.
	if (!seedGiven && !ui.scripted) ui.seed = freshSeed();

	SetTraceLogLevel(LOG_ERROR);
#if !defined(PLATFORM_WEB)
	SetConfigFlags(FLAG_WINDOW_HIGHDPI);
#endif
	InitWindow(ui.grid.cols() * CELLW, ui.grid.rows() * CELLH, "codam :: milestone 1");
#if !defined(PLATFORM_WEB)
	// Not on the web: there it makes raylib sleep mid-frame, and presses that
	// arrive during the sleep are thrown away.  The browser paces the loop.
	SetTargetFPS(60);
#endif
	SetExitKey(0);
#if !defined(PLATFORM_WEB)
	if (!ui.scripted) platformSetFull(true); // a replay keeps its window
#endif

	app.faces = loadFaces();
	if (!ui.scripted) app.speaker.open();

	ui.set.load();
	if (daily) ui.set.daily = true;
	ui.takeRules();
	if (platformReducedMotion()) ui.forceStill = true;
	loadSave(ui.loginBuf.empty() ? "student" : ui.loginBuf, ui.rec, ui.saveGame());

#if defined(PLATFORM_WEB)
	emscripten_set_main_loop(frameStep, 0, 1);
#else
	while (!WindowShouldClose() && !app.quit) frameStep();

	unloadFaces(app.faces);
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
