#pragma once

#include <cstdint>

namespace codam {

// splitmix64.  Deterministic on every platform and compiler, which the
// standard library's distributions are not.  Randomness picks *which* bug you
// face and nothing after that. (spec 1)
struct Rng {
	uint64_t s = 0x9E3779B97F4A7C15ull;

	explicit Rng(uint64_t seed = 0) : s(seed + 0x9E3779B97F4A7C15ull) {}

	uint64_t next() {
		uint64_t z = (s += 0x9E3779B97F4A7C15ull);
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
		return z ^ (z >> 31);
	}

	int roll(int n) { return n <= 0 ? 0 : static_cast<int>(next() % static_cast<uint64_t>(n)); }
};

inline uint64_t mixSeed(uint64_t a, uint64_t b) {
	uint64_t z = a ^ (b * 0x9E3779B97F4A7C15ull);
	z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
	z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
	return z ^ (z >> 31);
}

} // namespace codam
