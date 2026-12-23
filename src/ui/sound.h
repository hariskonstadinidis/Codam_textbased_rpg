#pragma once

// ============================================================================
//  Every sound is synthesised here at start-up: no audio files, no licences.
//  Natively raylib plays them; on the web the page does (see web/shell.html).
// ============================================================================

#include <cmath>
#include <cstdint>
#include <vector>

#if defined(PLATFORM_WEB)
#include <emscripten/emscripten.h>
#else
#include "raylib.h"
#endif

#include "settings.h"

namespace codam {

enum SoundId {
	SND_KEY = 0,       // SND_KEY .. SND_KEY + KEY_VARIANTS - 1
	SND_SPACE = 8, SND_ENTER, SND_OPEN, SND_PASS, SND_ERROR, SND_DOOM,
	SND_ROLL, // the trackball: a loop, played by the page while the mouse moves
	SND_UP,            // SND_UP .. SND_UP + UP_VARIANTS - 1, then the wide keys'
	SND_UP_WIDE = SND_UP + 4,
	SND_COUNT
};
static const int KEY_VARIANTS = 8, UP_VARIANTS = 4;
static const int SOUND_RATE = 22050;

struct Synth {
	uint32_t noise = 0x2545F491u;
	float rnd() { // -1..1, the same every start-up
		noise ^= noise << 13; noise ^= noise >> 17; noise ^= noise << 5;
		return static_cast<float>(noise & 0xFFFF) / 32767.5f - 1.0f;
	}

	// A mechanical switch.  Going down: the click of the leaf, then the cap
	// hitting the plate, which rings in a few short modes, and a trace of the
	// spring.  `size` is 1 for a letter and more for the wide keys, whose
	// stabiliser lands a moment after them.
	std::vector<float> down(float tone, float size) {
		std::vector<float> s(static_cast<size_t>((0.085f + 0.03f * size) * SOUND_RATE));
		const float hit = 0.007f + 0.001f * rnd(), second = hit + 0.011f;
		float last = 0.0f, low = 0.0f;
		const auto mode = [](float t, float hz, float decay) {
			return t < 0 ? 0.0f : std::sin(6.2831853f * hz * t) * std::exp(-t / decay);
		};
		const auto burst = [](float t, float decay) { return t < 0 ? 0.0f : std::exp(-t / decay); };
		for (size_t i = 0; i < s.size(); ++i) {
			const float t = static_cast<float>(i) / SOUND_RATE, n = rnd(), h = t - hit;
			const float high = n - last;
			last = n;
			low += 0.35f * (n - low);
			float v = high * burst(t, 0.0007f) * 0.30f + mode(t, 3100.0f * tone, 0.0018f) * 0.16f
			        + low * burst(h, 0.0030f) * 0.75f
			        + mode(h, 205.0f * tone / size, 0.016f * size) * 0.62f
			        + mode(h, 610.0f * tone / size, 0.0085f) * 0.30f
			        + mode(h, 1240.0f * tone, 0.0042f) * 0.20f
			        + mode(h, 2350.0f * tone, 0.022f) * 0.018f;
			if (size > 1.0f) v += low * burst(t - second, 0.0028f) * 0.38f +
			                      mode(t - second, 830.0f * tone, 0.006f) * 0.13f;
			s[i] = v * 0.62f * std::min(1.0f, (s.size() - i) / 200.0f);
		}
		return s;
	}

	// Coming back up: lighter, higher, and over sooner.
	std::vector<float> up(float tone, float size) {
		std::vector<float> s(static_cast<size_t>(0.045f * SOUND_RATE));
		float low = 0.0f;
		for (size_t i = 0; i < s.size(); ++i) {
			const float t = static_cast<float>(i) / SOUND_RATE;
			low += 0.55f * (rnd() - low);
			s[i] = (low * std::exp(-t / 0.0017f) * 0.55f +
			        std::sin(6.2831853f * 470.0f * tone / size * t) * std::exp(-t / 0.0075f) * 0.26f +
			        std::sin(6.2831853f * 1720.0f * tone * t) * std::exp(-t / 0.0035f) * 0.18f)
			       * 0.5f * std::min(1.0f, (s.size() - i) / 100.0f);
		}
		return s;
	}

	// Soft notes, one after another; `square` mixes in an old-terminal edge.
	std::vector<float> notes(const float *hz, int n, float each, float square) {
		std::vector<float> s;
		for (int k = 0; k < n; ++k)
			for (int i = 0; i < static_cast<int>(each * SOUND_RATE); ++i) {
				const float t = static_cast<float>(i) / SOUND_RATE;
				const float w = std::sin(6.2831853f * hz[k] * t);
				const float env = std::min(1.0f, t / 0.004f) * std::exp(-t / (each * 0.45f));
				s.push_back(((1.0f - square) * w + square * (w > 0 ? 0.6f : -0.6f)) * env * 0.35f);
			}
		return s;
	}

	std::vector<float> doom() {
		std::vector<float> s(static_cast<size_t>(1.4f * SOUND_RATE));
		float phase = 0.0f;
		for (size_t i = 0; i < s.size(); ++i) {
			const float t = static_cast<float>(i) / SOUND_RATE;
			phase += 6.2831853f * (180.0f * std::exp(-t / 0.7f) + 30.0f) / SOUND_RATE;
			s[i] = (std::sin(phase) * 0.6f + rnd() * 0.05f) * (1.0f - t / 1.4f) * 0.7f;
		}
		return s;
	}

	// A heavy ball turning on its bearings: a low rumble and small uneven ticks.
	// The end is blended into the start, so that it loops without a seam.
	std::vector<float> roll() {
		const int n = SOUND_RATE * 3 / 2, fade = SOUND_RATE / 10;
		std::vector<float> s(static_cast<size_t>(n + fade));
		float low = 0.0f, lower = 0.0f, tick = 0.0f, hz = 1500.0f, t = 0.0f;
		int next = 0;
		for (int i = 0; i < n + fade; ++i, t += 1.0f / SOUND_RATE) {
			low += 0.10f * (rnd() - low);
			lower += 0.10f * (low - lower);
			if (--next <= 0) {
				next = static_cast<int>(SOUND_RATE * (0.021f + 0.009f * rnd()));
				tick = 0.10f + 0.05f * rnd();
				hz = 1500.0f + 450.0f * rnd();
				t = 0.0f;
			}
			s[i] = lower * 1.9f + tick * std::sin(6.2831853f * hz * t) * std::exp(-t / 0.0016f);
		}
		for (int i = 0; i < fade; ++i) {
			const float k = static_cast<float>(i) / fade;
			s[i] = s[i] * k + s[n + i] * (1.0f - k);
		}
		s.resize(n);
		return s;
	}

	std::vector<float> make(int id) {
		static const float kOpen[] = {660.0f, 880.0f};
		static const float kPass[] = {523.0f, 659.0f, 784.0f, 1047.0f};
		static const float kErr[]  = {196.0f, 147.0f};
		if (id < SND_SPACE)
			return down(0.90f + 0.03f * ((id * 3) % 8), 1.0f);
		if (id == SND_SPACE) return down(0.88f, 1.55f);
		if (id == SND_ENTER) return down(1.0f, 1.3f);
		if (id == SND_UP_WIDE) return up(0.95f, 1.3f);
		if (id >= SND_UP)    return up(0.92f + 0.05f * (id - SND_UP), 1.0f);
		if (id == SND_OPEN)  return notes(kOpen, 2, 0.05f, 0.15f);
		if (id == SND_PASS)  return notes(kPass, 4, 0.11f, 0.10f);
		if (id == SND_ERROR) return notes(kErr, 2, 0.14f, 0.55f);
		if (id == SND_ROLL)  return roll();
		return doom();
	}
};

class Speaker {
public:
	void open() {
		Synth synth;
#if !defined(PLATFORM_WEB)
		InitAudioDevice();
		if (!IsAudioDeviceReady()) return;
#endif
		for (int id = 0; id < SND_COUNT; ++id) {
			std::vector<float> s = synth.make(id);
#if defined(PLATFORM_WEB)
			EM_ASM({ window.codamAudio.load($0, HEAPF32.slice($1 >> 2, ($1 >> 2) + $2), $3); },
			       id, s.data(), static_cast<int>(s.size()), SOUND_RATE);
#else
			Wave w = { static_cast<unsigned int>(s.size()), SOUND_RATE, 32, 1, s.data() };
			sounds_[id] = LoadSoundFromWave(w);
#endif
		}
#if defined(PLATFORM_WEB)
		EM_ASM({
			var a = window.codamAudio;
			a.rollId = $0; a.space = $1; a.enter = $2; a.up = $3; a.upWide = $4;
		}, SND_ROLL, SND_SPACE, SND_ENTER, SND_UP, SND_UP_WIDE);
#endif
		ready_ = true;
	}

	// Text typing itself: never the same sample twice running, at most ~14 a
	// second, and further away than the player's own keys.
	void type(const Settings &set, float now) {
		if (now - lastTyped_ < 0.072f) return;
		lastTyped_ = now;
		play(next(), set, set.typingVolume, 1.0f + synth_.rnd() * 0.05f, 0.5f);
	}
	// A key the player pressed.  The page sounds these itself, as they go down
	// and as they come up, for every key and without waiting for a frame.
	void key(const Settings &set, int id) {
#if !defined(PLATFORM_WEB)
		play(id == SND_KEY ? next() : id, set, set.typingVolume, 1.0f + synth_.rnd() * 0.03f);
#else
		(void)set; (void)id;
#endif
	}
	void ui(const Settings &set, int id)  { play(id, set, set.uiVolume, 1.0f); }

private:
	int next() {
		pick_ = (pick_ + 1 + static_cast<int>(synth_.rnd() * 3.0f + 3.0f)) % KEY_VARIANTS;
		return SND_KEY + pick_;
	}
	void play(int id, const Settings &set, int volume, float pitch, float level = 1.0f) {
		if (!ready_ || set.muted || volume <= 0) return;
		const float gain = level * volume / 4.0f;
#if defined(PLATFORM_WEB)
		EM_ASM({ window.codamAudio.play($0, $1, $2); }, id,
		       static_cast<double>(pitch), static_cast<double>(gain));
#else
		SetSoundPitch(sounds_[id], pitch);
		SetSoundVolume(sounds_[id], gain);
		PlaySound(sounds_[id]);
#endif
	}

	bool  ready_     = false;
	int   pick_      = 0;
	float lastTyped_ = -1.0f;
	Synth synth_;
#if !defined(PLATFORM_WEB)
	Sound sounds_[SND_COUNT] = {};
#endif
};

} // namespace codam
