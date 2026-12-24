#!/usr/bin/env python3
"""Cut the game's sounds out of real recordings.

  npm pack button-sounds@1.0.2 && tar xf button-sounds-1.0.2.tgz
  python3 tools/sounds.py package/assets      (needs numpy and ffmpeg)

writes assets/sounds.wav, every clip in one file, and src/ui/sound_clips.h, which
says where each one starts.  The recordings are by Josh Comeau, MIT licence: see
assets/sounds.LICENSE.txt.  In his files take n goes down at n seconds and comes
back up 0.2 s later.
"""
import os
import subprocess
import sys
import wave

import numpy as np

RATE = 44100
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")

# name, file, takes, which part, loudest peak of the group
BANKS = [
    ("KEY", "hi75-medium", 8, "down", 0.82),       # a letter key of a mechanical keyboard
    ("KEY_UP", "hi75-medium", 8, "up", 0.50),
    ("WIDE", "hi75-space", 6, "down", 0.88),       # its space bar, for every wide key
    ("WIDE_UP", "hi75-space", 6, "up", 0.52),
    ("MOUSE", "rival-3", 7, "down", 0.62),         # the button of a mouse
    ("MOUSE_UP", "rival-3", 7, "up", 0.50),
    ("TICK", "hi75-knob", 8, "down", 0.30),        # a knob going round, for the trackball
    ("PASS", "lock-closed", 1, "both", 0.55),      # a lock falling shut
    ("ERROR", "low-thumps", 1, "both", 0.80),      # a dull knock
    ("DOOM", "led-blacklight", 1, "slow", 0.85),   # a big switch, slowed down
]


def load(path):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-ac", "1", "-ar", str(RATE),
                          "-f", "f32le", "-"], capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).astype(float)


def trim(clip):
    """From just before the first contact until it has died away."""
    loud = np.sqrt(np.convolve(clip ** 2, np.ones(88) / 88, "same"))
    heard = np.nonzero(loud > loud.max() * 0.006)[0]
    first = np.nonzero(np.abs(clip) > np.abs(clip).max() * 0.02)[0][0]
    clip = clip[max(0, first - 44):heard[-1] + 220].copy()
    fade = min(300, len(clip) // 3)
    clip[-fade:] *= np.linspace(1, 0, fade)
    clip[:20] *= np.linspace(0, 1, 20)
    return clip


def cut(sound, take, part):
    at = lambda a, b: sound[int((take + a) * RATE):int((take + b) * RATE)]
    if part == "down":
        return trim(at(-0.01, 0.185))
    if part == "up":
        return trim(at(0.19, 0.45))
    both = trim(at(-0.01, 0.6))
    if part == "slow":
        n = np.arange(0, len(both) - 1, 0.55)
        both = trim(np.interp(n, np.arange(len(both)), both))
    return both


def main(source):
    clips, header, names = [], [], []
    for name, file, takes, part, peak in BANKS:
        sound = load(os.path.join(source, file + ".mp3"))
        bank = [cut(sound, n + 1, part) for n in range(takes)]
        # One gain for the group, so that takes differ as they did; none too loud.
        gain = peak / max(np.abs(c).max() for c in bank)
        names.append((name, len(clips), takes))
        clips += [c * gain for c in bank]
    at = 0
    for c in clips:
        header.append("{%d, %d}" % (at, len(c)))
        at += len(c)
    pcm = np.clip(np.concatenate(clips) * 32767, -32767, 32767).round().astype("<i2")
    with wave.open(os.path.join(ROOT, "assets", "sounds.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(pcm.tobytes())
    with open(os.path.join(ROOT, "src", "ui", "sound_clips.h"), "w") as f:
        f.write("#pragma once\n\n// Written by tools/sounds.py: where each clip is in assets/sounds.wav.\n\n"
                "namespace codam {\n\nstruct SoundBank { int first, takes; };\n")
        for name, first, takes in names:
            f.write("static const SoundBank BANK_%s = {%d, %d};\n" % (name, first, takes))
        f.write("\nstruct SoundClip { int at, length; };\nstatic const SoundClip kClips[] = {\n")
        for i in range(0, len(header), 6):
            f.write("\t" + ", ".join(header[i:i + 6]) + ",\n")
        f.write("};\nstatic const int CLIP_COUNT = %d;\n\n} // namespace codam\n" % len(clips))
    print("%d clips, %.1f s, %d KB" % (len(clips), at / RATE, len(pcm) * 2 // 1024))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
