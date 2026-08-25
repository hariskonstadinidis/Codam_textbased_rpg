# assets

`DejaVuSansMono.ttf` is the reference face for the terminal grid: it carries the
box-drawing and geometric glyphs (`─ │ ┌ █ ░ ◆ ▲ ●`) the whole UI is built from.

It is vendored so that `make web` can embed it into the WebAssembly build, and so
a fresh clone renders correctly without installing anything. The native build
prefers this copy and falls back to common system paths (see `loadTerminalFont`
in `src/ui/app.cpp`), so any monospace face with box-drawing glyphs will do.

Licence: DejaVu Fonts, a permissive Bitstream Vera derivative — see
`DejaVuSansMono.LICENSE.txt`.
