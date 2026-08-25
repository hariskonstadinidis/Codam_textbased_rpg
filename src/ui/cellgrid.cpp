#include "cellgrid.h"

namespace codam {

CellGrid::CellGrid(int cols, int rows) : cols_(cols), rows_(rows) {
	cells_.resize(static_cast<size_t>(cols) * rows);
}

void CellGrid::clear() {
	for (size_t i = 0; i < cells_.size(); ++i) {
		cells_[i].glyph = ' ';
		cells_[i].style = CS_NORMAL;
	}
}

void CellGrid::put(int x, int y, int glyph, CellStyle s) {
	if (!inside(x, y)) return;
	Cell &c = cells_[static_cast<size_t>(y) * cols_ + x];
	c.glyph = glyph;
	c.style = static_cast<uint8_t>(s);
}

std::vector<int> CellGrid::decode(const std::string &utf8) {
	std::vector<int> out;
	size_t i = 0;
	while (i < utf8.size()) {
		const unsigned char c = static_cast<unsigned char>(utf8[i]);
		int cp = c, extra = 0;
		if      ((c & 0x80) == 0x00) { cp = c;        extra = 0; }
		else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
		else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
		else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
		else                         { ++i; continue; }
		if (i + extra >= utf8.size()) break;
		for (int k = 1; k <= extra; ++k)
			cp = (cp << 6) | (static_cast<unsigned char>(utf8[i + k]) & 0x3F);
		out.push_back(cp);
		i += extra + 1;
	}
	return out;
}

int CellGrid::visualWidth(const std::string &utf8) {
	return static_cast<int>(decode(utf8).size());
}

int CellGrid::text(int x, int y, const std::string &utf8, CellStyle s) {
	std::vector<int> cps = decode(utf8);
	for (size_t i = 0; i < cps.size(); ++i) put(x + static_cast<int>(i), y, cps[i], s);
	return x + static_cast<int>(cps.size());
}

int CellGrid::textClipped(int x, int y, int maxW, const std::string &utf8, CellStyle s) {
	std::vector<int> cps = decode(utf8);
	const int n = static_cast<int>(cps.size());
	if (n <= maxW) {
		for (int i = 0; i < n; ++i) put(x + i, y, cps[i], s);
		return x + n;
	}
	for (int i = 0; i < maxW - 1; ++i) put(x + i, y, cps[i], s);
	if (maxW >= 1) put(x + maxW - 1, y, GL_SHADE2, CS_DIM);
	return x + maxW;
}

void CellGrid::fill(int x, int y, int w, int h, int glyph, CellStyle s) {
	for (int j = 0; j < h; ++j)
		for (int i = 0; i < w; ++i) put(x + i, y + j, glyph, s);
}

void CellGrid::hline(int x, int y, int w, int glyph, CellStyle s) {
	for (int i = 0; i < w; ++i) put(x + i, y, glyph, s);
}

void CellGrid::vline(int x, int y, int h, int glyph, CellStyle s) {
	for (int j = 0; j < h; ++j) put(x, y + j, glyph, s);
}

void CellGrid::box(int x, int y, int w, int h, CellStyle s,
                   const std::string &title, CellStyle titleStyle,
                   const std::string &rightTag, CellStyle tagStyle) {
	if (w < 2 || h < 2) return;
	hline(x + 1, y,         w - 2, GL_H, s);
	hline(x + 1, y + h - 1, w - 2, GL_H, s);
	vline(x,         y + 1, h - 2, GL_V, s);
	vline(x + w - 1, y + 1, h - 2, GL_V, s);
	put(x,         y,         GL_TL, s);
	put(x + w - 1, y,         GL_TR, s);
	put(x,         y + h - 1, GL_BL, s);
	put(x + w - 1, y + h - 1, GL_BR, s);

	if (!title.empty()) {
		const int tw = visualWidth(title);
		if (tw + 4 <= w) {
			put(x + 1, y, ' ', s);
			text(x + 2, y, title, titleStyle);
			put(x + 2 + tw, y, ' ', s);
		}
	}
	if (!rightTag.empty()) {
		const int tw = visualWidth(rightTag);
		const int tx = x + w - 2 - tw;
		if (tx > x + 1) {
			put(tx - 1, y, ' ', s);
			text(tx, y, rightTag, tagStyle);
			put(tx + tw, y, ' ', s);
		}
	}
}

void CellGrid::bar(int x, int y, int w, int filled, CellStyle on, CellStyle off) {
	for (int i = 0; i < w; ++i)
		put(x + i, y, i < filled ? GL_BLOCK : GL_SHADE1, i < filled ? on : off);
}

void CellGrid::wrap(const std::string &s, int width, std::vector<std::string> &out) {
	if (width <= 0) { out.push_back(s); return; }
	std::string line, word;
	int lineW = 0, wordW = 0;
	auto flushWord = [&]() {
		if (word.empty()) return;
		if (lineW > 0 && lineW + 1 + wordW > width) {
			out.push_back(line);
			line.clear();
			lineW = 0;
		}
		if (lineW > 0) { line += ' '; lineW += 1; }
		line += word;
		lineW += wordW;
		word.clear();
		wordW = 0;
	};
	size_t i = 0;
	while (i < s.size()) {
		if (s[i] == ' ') { flushWord(); ++i; continue; }
		const unsigned char c = static_cast<unsigned char>(s[i]);
		int len = 1;
		if      ((c & 0xE0) == 0xC0) len = 2;
		else if ((c & 0xF0) == 0xE0) len = 3;
		else if ((c & 0xF8) == 0xF0) len = 4;
		if (i + len > s.size()) len = 1;
		word.append(s, i, len);
		wordW += 1;
		i += len;
		// A single word longer than the line has to break somewhere.
		if (wordW >= width) { flushWord(); }
	}
	flushWord();
	if (!line.empty() || out.empty()) out.push_back(line);
}

} // namespace codam
