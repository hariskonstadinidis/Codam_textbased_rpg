#pragma once

// ============================================================================
//  Every sound is a recording of a real thing: a mechanical keyboard, a mouse
//  button, a lock, a switch.  They are cut and packed by tools/sounds.py into
//  assets/sounds.wav.  Natively raylib plays them; on the web the page does (see
//  web/shell.html), so that a key sounds without waiting for a frame.
// ============================================================================

#include <cstdint>

#include "raylib.h"
#if defined(PLATFORM_WEB)
#include <emscripten/emscripten.h>
#endif

#include "settings.h"
#include "sound_clips.h"

namespace codam {

class Speaker {
public:
	void open() {
#if defined(PLATFORM_WEB)
		Wave all = LoadWave("sounds.wav");
#else
		InitAudioDevice();
		if (!IsAudioDeviceReady()) return;
		Wave all = LoadWave("assets/sounds.wav");
#endif
		const SoundClip &last = kClips[CLIP_COUNT - 1];
		const bool whole = all.data && all.sampleSize == 16 && all.channels == 1 &&
		                   static_cast<int>(all.frameCount) >= last.at + last.length;
		for (int id = 0; whole && id < CLIP_COUNT; ++id) {
			short *from = static_cast<short *>(all.data) + kClips[id].at;
#if defined(PLATFORM_WEB)
			EM_ASM({ window.codamAudio.load($0, HEAP16.slice($1 >> 1, ($1 >> 1) + $2), $3); },
			       id, from, kClips[id].length, all.sampleRate);
#else
			Wave w = all;
			w.frameCount = static_cast<unsigned int>(kClips[id].length);
			w.data = from;
			sounds_[id] = LoadSoundFromWave(w);
#endif
		}
#if defined(PLATFORM_WEB)
		// In the order the page names them.
		const SoundBank banks[] = {BANK_KEY, BANK_KEY_UP, BANK_WIDE, BANK_WIDE_UP,
		                           BANK_MOUSE, BANK_MOUSE_UP, BANK_TICK};
		for (int i = 0; i < 7; ++i)
			EM_ASM({ window.codamAudio.bank($0, $1, $2); }, i, banks[i].first, banks[i].takes);
#endif
		if (all.data) UnloadWave(all);
		ready_ = whole;
	}

	// Text typing itself: at most ~14 keys a second, and further away than the
	// player's own keys.
	void type(const Settings &set, float now) {
		if (now - lastTyped_ < 0.072f) return;
		lastTyped_ = now;
		play(BANK_KEY, set, set.typingVolume, 0.35f);
	}
	// What the player presses.  The page sounds these itself, for every key and
	// both ways, so there is nothing to do on the web.
	void hand(const Settings &set, const SoundBank &bank) {
#if !defined(PLATFORM_WEB)
		const bool mouse = bank.first == BANK_MOUSE.first || bank.first == BANK_MOUSE_UP.first;
		play(bank, set, mouse ? set.uiVolume : set.typingVolume, 1.0f);
#else
		(void)set; (void)bank;
#endif
	}
	void ui(const Settings &set, const SoundBank &bank) { play(bank, set, set.uiVolume, 1.0f); }

private:
	uint32_t roll() { // for the ear only, so it stays out of the game's own Rng
		noise_ ^= noise_ << 13; noise_ ^= noise_ >> 17; noise_ ^= noise_ << 5;
		return noise_;
	}
	void play(const SoundBank &bank, const Settings &set, int volume, float level) {
		if (!ready_ || set.muted || volume <= 0) return;
		int id = bank.first + static_cast<int>(roll() % bank.takes);
		if (id == last_ && bank.takes > 1) id = bank.first + (id - bank.first + 1) % bank.takes;
		last_ = id;
		const float gain  = level * volume / 4.0f;
		const float pitch = bank.takes > 1 ? 0.98f + 0.04f * (roll() % 100) / 100.0f : 1.0f;
#if defined(PLATFORM_WEB)
		EM_ASM({ window.codamAudio.play($0, $1, $2); }, id,
		       static_cast<double>(pitch), static_cast<double>(gain));
#else
		SetSoundPitch(sounds_[id], pitch);
		SetSoundVolume(sounds_[id], gain);
		PlaySound(sounds_[id]);
#endif
	}

	bool     ready_     = false;
	int      last_      = -1;
	float    lastTyped_ = -1.0f;
	uint32_t noise_     = 0x2545F491u;
#if !defined(PLATFORM_WEB)
	Sound    sounds_[CLIP_COUNT] = {};
#endif
};

} // namespace codam
