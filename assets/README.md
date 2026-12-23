# assets

`DejaVuSansMono.ttf` is the reference face for the terminal grid: it carries the
box-drawing and geometric glyphs (`─ │ ┌ █ ░ ◆ ▲ ●`) the whole UI is built from.

It is vendored so that `make web` can embed it into the WebAssembly build, and so
a fresh clone renders correctly without installing anything. The native build
prefers this copy and falls back to common system paths (see `loadTerminalFont`
in `src/ui/app.cpp`), so any monospace face with box-drawing glyphs will do.

Licence: DejaVu Fonts, a permissive Bitstream Vera derivative — see
`DejaVuSansMono.LICENSE.txt`.

`DejaVuSansMono-Bold.ttf` is the bold weight of the same family (same licence),
cut down with fontTools to the characters the game draws: ASCII, `·`, `—`, arrows
and U+2500-25CF.

`machine.webp`, `machine-keys.webp` and `machine-keys.json` are the computer
around the screen, the same keyboard with its keys pressed, and where each key
is. Original art, modelled and rendered by `tools/machine.py`, with the surface
texture laid on by `tools/machine_finish.py`; to change them, edit those and run
`make machine` (the headers say what they need). Legends are
set in Inter (SIL Open Font License) or DejaVu Sans.
