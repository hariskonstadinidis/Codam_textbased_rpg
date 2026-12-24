#include "combat.h"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace codam {

uint64_t DuelBoard::key() const {
	uint64_t k = 0;
	for (const Foe &f : foe) {
		if (f.work <= 0) { k = k << 14; continue; }
		k = k << 4 | static_cast<uint64_t>(f.work);
		k = k << 2 | static_cast<uint64_t>(f.shield);
		k = k << 2 | static_cast<uint64_t>(f.extra);
		k = k << 3 | static_cast<uint64_t>(f.mask);
		k = k << 3 | static_cast<uint64_t>(f.attack);
	}
	k = k << 1 | static_cast<uint64_t>(used);
	k = k << 2 | static_cast<uint64_t>(last + 1);
	k = k << 2 | static_cast<uint64_t>(free);
	return k << 2 | static_cast<uint64_t>(foe[0].pinned) << 1 | static_cast<uint64_t>(foe[1].pinned);
}

// Everything still standing and not held does what it said it would.
static void night(DuelBoard &b, const Config &cfg, Strike &out) {
	bool steal = false;
	out.night = true;
	for (int i = 0; i < 2; ++i) {
		Foe &me = b.foe[i], &other = b.foe[1 - i];
		if (me.work <= 0 || me.pinned) continue;
		bool did = false;
		switch (me.attack) {
			case ATTACK_GROW:
				if ((did = me.extra < cfg.growCap)) { ++me.extra; ++me.work; }
				break;
			case ATTACK_STEAL:
				did = steal = true;
				break;
			case ATTACK_SHIELD:
				if ((did = other.work > 0 && other.shield < cfg.shieldCap)) ++other.shield;
				break;
			case ATTACK_UNDO:
				if ((did = other.work > 0 && other.work < cfg.bugHealth + other.extra)) ++other.work;
				break;
			case ATTACK_NONE: break;
		}
		if (did) out.event[out.events++] = NightEvent{i, me.attack};
	}
	b.foe[0].pinned = b.foe[1].pinned = false;
	b.last = -1;
	b.used = 0;
	if (steal) { b.used = 1; out.stolen = 1; ++out.spent; }
}

static void pass(DuelBoard &b, const Config &cfg, Strike &out, bool work) {
	if (work && b.free > 0) --b.free;
	else            ++out.spent;
	if (++b.used >= cfg.commandsPerDay) night(b, cfg, out);
}

static void damage(Foe &f, int n, int &done, int &blocked) {
	blocked = std::min(n, f.shield);
	f.shield -= blocked;
	done = std::min(n - blocked, f.work);
	f.work -= done;
}

Strike strike(DuelBoard &b, int bug, int tool, const int type[2], const int level[CAT_COUNT], const Config &cfg) {
	Strike out;
	Foe &f = b.foe[bug], &other = b.foe[1 - bug];
	const bool skilled = level[tool] >= 2, sure = known(f.mask);
	out.match  = type[bug] == tool;
	out.effect = b.last != tool;
	if (out.match) f.mask = 1 << tool;
	else           f.mask &= ~(1 << tool);

	if (out.effect && tool == TOOL_VALGRIND) {
		for (int i = 0; i < (skilled ? 2 : 1); ++i) {
			Foe &g = i ? other : f;
			if (g.work <= 0) continue;
			if (g.shield)     { --g.shield; out.flush[i] = FLUSH_SHIELD; }
			else if (g.extra) { --g.extra; --g.work; out.flush[i] = FLUSH_GROWTH; }
		}
	}
	damage(f, out.match ? cfg.hitRight + (skilled ? cfg.skillHit : 0) : cfg.hitWrong, out.damage, out.blocked);
	if (out.effect && tool == TOOL_GDB) {
		if (f.work > 0) out.pin = f.pinned = true;
		if (skilled && other.work > 0) out.pinOther = other.pinned = true;
	}
	if (out.effect && tool == TOOL_STRACE) {
		if (sure) {
			int done = 0, blocked = 0;
			if (other.work > 0) { damage(other, skilled ? 2 : 1, done, blocked); out.splash = done; out.soaked = blocked; }
		} else {
			for (int i = 0; i < 2; ++i) if (b.foe[i].work > 0) b.foe[i].mask = 1 << type[i];
			out.named = true;
		}
	}
	b.last = tool;
	pass(b, cfg, out, true);
	return out;
}

Strike idle(DuelBoard &b, int commands, const Config &cfg) {
	Strike out;
	for (int i = 0; i < commands; ++i) pass(b, cfg, out, false);
	return out;
}

// Breadth first over the clock: every command takes time or a free one, so it
// ends.  Remembered, because the same boards come up again and again.
int fastest(const DuelBoard &start, const int type[2], const int level[CAT_COUNT], bool hack, const Config &cfg) {
	static thread_local std::unordered_map<uint64_t, int> memo;
	static thread_local Config of;
	if (of.bugHealth != cfg.bugHealth || of.hitRight != cfg.hitRight || of.hitWrong != cfg.hitWrong ||
	    of.skillHit != cfg.skillHit || of.growCap != cfg.growCap ||
	    of.shieldCap != cfg.shieldCap || of.hackReach != cfg.hackReach) { memo.clear(); of = cfg; }
	uint64_t id = start.key();
	for (int i = 0; i < 2; ++i) id = id << 2 | static_cast<uint64_t>(type[i]);
	for (int c = 0; c < CAT_COUNT; ++c) id = id << 2 | static_cast<uint64_t>(std::min(level[c], 2));
	id = id << 1 | (hack ? 1 : 0);
	const auto hit = memo.find(id);
	if (hit != memo.end()) return hit->second;

	int out = kNever;
	const int kLayers = 40;
	struct Node { DuelBoard b; bool hack; };
	std::vector<std::vector<Node> > at(kLayers + 4);
	std::unordered_set<uint64_t> seen;
	at[0].push_back(Node{start, hack});
	for (int t = 0; t < kLayers && out == kNever; ++t) {
		for (size_t k = 0; k < at[t].size() && out == kNever; ++k) { // grows while free moves are found
			const Node n = at[t][k];
			if (n.b.done()) { out = t; break; }
			if (!seen.insert(n.b.key() << 1 | (n.hack ? 1 : 0)).second) continue;
			for (int i = 0; i < 2; ++i) {
				if (n.b.foe[i].work <= 0) continue;
				if (n.hack && n.b.foe[i].work <= cfg.hackReach && !n.b.foe[i].shield) {
					Node h = n;
					h.hack = false;
					h.b.foe[i].work = 0;
					at[t].push_back(h);
				}
				for (int tool = 0; tool < TOOL_COUNT; ++tool) {
					Node m = n;
					const int spent = strike(m.b, i, tool, type, level, cfg).spent;
					at[t + spent].push_back(m);
				}
			}
		}
	}
	return memo[id] = out;
}

} // namespace codam
