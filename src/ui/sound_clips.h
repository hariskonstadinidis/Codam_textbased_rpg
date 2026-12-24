#pragma once

// Written by tools/sounds.py: where each clip is in assets/sounds.wav.

namespace codam {

struct SoundBank { int first, takes; };
static const SoundBank BANK_KEY = {0, 8};
static const SoundBank BANK_KEY_UP = {8, 8};
static const SoundBank BANK_WIDE = {16, 6};
static const SoundBank BANK_WIDE_UP = {22, 6};
static const SoundBank BANK_MOUSE = {28, 7};
static const SoundBank BANK_MOUSE_UP = {35, 7};
static const SoundBank BANK_TICK = {42, 8};
static const SoundBank BANK_PASS = {50, 1};
static const SoundBank BANK_ERROR = {51, 1};
static const SoundBank BANK_DOOM = {52, 1};

struct SoundClip { int at, length; };
static const SoundClip kClips[] = {
	{0, 2139}, {2139, 2700}, {4839, 1813}, {6652, 2168}, {8820, 2178}, {10998, 1760},
	{12758, 1956}, {14714, 2206}, {16920, 2147}, {19067, 1710}, {20777, 2041}, {22818, 1811},
	{24629, 1847}, {26476, 2104}, {28580, 1902}, {30482, 2001}, {32483, 2125}, {34608, 2551},
	{37159, 3006}, {40165, 2820}, {42985, 1194}, {44179, 2841}, {47020, 1665}, {48685, 2727},
	{51412, 1395}, {52807, 2158}, {54965, 1431}, {56396, 2733}, {59129, 1585}, {60714, 1544},
	{62258, 1555}, {63813, 1135}, {64948, 1135}, {66083, 1294}, {67377, 857}, {68234, 1136},
	{69370, 1744}, {71114, 1334}, {72448, 1692}, {74140, 1453}, {75593, 1098}, {76691, 852},
	{77543, 1663}, {79206, 1665}, {80871, 1761}, {82632, 1980}, {84612, 2207}, {86819, 1874},
	{88693, 2405}, {91098, 1291}, {92389, 11503}, {103892, 10506}, {114398, 18873},
};
static const int CLIP_COUNT = 53;

} // namespace codam
