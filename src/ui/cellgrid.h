#pragma once

// ============================================================================
//  The one drawing primitive. (spec 9)
//
//  A grid of cells, each holding a glyph and a brightness.  Panels, buttons,
//  bars, the output console and the banners are all built out of this and
//  nothing else.  Get it right and the rest of the UI is free.
// ============================================================================

#include <string>
#include <vector>

#include "../core/types.h"

namespace codam {

enum CellStyle {
	CS_GHOST  = 0, // frames and struck-out things
	CS_DIM    = 1, // supporting detail
	CS_NORMAL = 2, // body text
	CS_BRIGHT = 3, // what the eye should land on first
	CS_ACCENT = 4, // warning: deadline, spreading bugs
	CS_INVERT = 5, // selected, drawn on a filled cell
	CS_ERROR  = 6, // -42, BLACKHOLED; always with a word
	CS_BAR    = 7, // title bars and taskbar, on a filled cell
	CS_COUNT
};

inline CellStyle styleOf(Style s) {
	switch (s) {
		case ST_DIM:    return CS_DIM;
		case ST_NORMAL: return CS_NORMAL;
		case ST_BRIGHT: return CS_BRIGHT;
		case ST_ACCENT: return CS_ACCENT;
	}
	return CS_NORMAL;
}

struct Cell {
	int     glyph = ' ';
	uint8_t style = CS_NORMAL;
};

// Box-drawing pieces, named so call sites stay readable.
enum {
	GL_H      = 0x2500, GL_V      = 0x2502,
	GL_TL     = 0x250C, GL_TR     = 0x2510,
	GL_BL     = 0x2514, GL_BR     = 0x2518,
	GL_TDOWN  = 0x252C, GL_TUP    = 0x2534,
	GL_TRIGHT = 0x251C, GL_TLEFT  = 0x2524,
	GL_CROSS  = 0x253C,
	GL_HH     = 0x2550, GL_VV     = 0x2551,
	GL_BLOCK  = 0x2588, GL_SHADE1 = 0x2591,
	GL_SHADE2 = 0x2592, GL_SHADE3 = 0x2593,
	GL_DOT    = 0x00B7
};

class CellGrid {
public:
	CellGrid(int cols, int rows);

	int cols() const { return cols_; }
	int rows() const { return rows_; }

	void clear();
	void put(int x, int y, int glyph, CellStyle s);
	// Returns the column just past the text.
	int  text(int x, int y, const std::string &utf8, CellStyle s);
	int  textClipped(int x, int y, int maxW, const std::string &utf8, CellStyle s);
	void fill(int x, int y, int w, int h, int glyph, CellStyle s);
	void hline(int x, int y, int w, int glyph, CellStyle s);
	void vline(int x, int y, int h, int glyph, CellStyle s);
	// A panel with an optional title in its top edge and an optional right tag.
	void box(int x, int y, int w, int h, CellStyle s,
	         const std::string &title = "", CellStyle titleStyle = CS_BRIGHT,
	         const std::string &rightTag = "", CellStyle tagStyle = CS_DIM);
	// A stepped bar: filled cells, then empty ones.  Never a smooth lerp --
	// the player has to be able to count it. (spec 9)
	void bar(int x, int y, int w, int filled, CellStyle on, CellStyle off);

	const Cell &at(int x, int y) const { return cells_[y * cols_ + x]; }
	bool inside(int x, int y) const {
		return x >= 0 && y >= 0 && x < cols_ && y < rows_;
	}

	// Word-wraps into `out`, never splitting a word that fits.
	static void wrap(const std::string &s, int width, std::vector<std::string> &out);
	static std::vector<int> decode(const std::string &utf8);
	static int  visualWidth(const std::string &utf8);

private:
	int cols_, rows_;
	std::vector<Cell> cells_;
};

} // namespace codam
