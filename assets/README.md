# assets

`JetBrainsMono-Medium.ttf` and `JetBrainsMono-Bold.ttf` are the text of the
terminal, cut down with fontTools to the characters the game draws: ASCII, `·`,
`—`, arrows and U+2500-25CF. Rules, meters, icons and headlines are drawn by the
game itself (`src/ui/app.cpp`, `src/ui/art.h`).

They are vendored so that `make web` can embed them and a fresh clone renders
correctly without installing anything; the native build falls back to common
system paths (see `loadTerminalFont` in `src/ui/app.cpp`).

Licence: SIL Open Font License 1.1, see `JetBrainsMono.LICENSE.txt`.

`machine.webp`, `machine-keys.webp` and `machine-keys.json` are the computer
around the screen, the same keyboard with its keys pressed, and where each key
is. Original art, modelled and rendered by `tools/machine.py`, with the surface
texture laid on by `tools/machine_finish.py`; to change them, edit those and run
`make machine` (the headers say what they need). Legends are
set in Inter (SIL Open Font License) or DejaVu Sans.

`sounds.wav` is every sound in the game: recordings by Josh Comeau of a
mechanical keyboard, a mouse, a knob, a lock and a switch, from his `button-sounds`
collection, cut and packed by `tools/sounds.py`. Licence: MIT, see
`sounds.LICENSE.txt`.
