# Interface agent
Owns: `src/ui/`, `web/`, `tools/`, `assets/`.
Round 1 (see screenshots, not just code):
- Phone 390x844: whole board readable, no cropping (viewport meta, layout).
- Mouse and touch input on every screen, including the third upgrade choice.
- Short key taps must not be lost on slow frames.
- Show the evaluation result after a pass (upgrade and summary screens).
- "Fan project, not affiliated with Codam, do not type a real password" on the
  page and login screen.
- Audio generated in code, with a mute toggle.
- "11 days" bezel, Q on web, Google Fonts request, ft_printf "even mix" text.

## Retro PC direction (user request)
The whole game is an old PC (Severance-inspired, original art, no Lumon names or
logos). The screen is an OS desktop and every activity is a program: intra,
terminal, mail, evaluation, skills, records, settings, readme. Mechanical
keyboard sounds while text types, with mute and volume. Phone: one program full
screen, frame shrinks away. Keyboard shortcuts keep working. Read the design
research before starting.

## Hooks the tests need
`window.codamState = {phase, seed, runs, day}` kept current; touch controls in
`#pad` or with `data-key` (1 2 3 v g s e r Enter). See tests/web/run.mjs.

## Design decisions from research (start here)
- Readability beats CRT: body text >=18 CSS px, <=80 columns; phone is its own
  layout (about 36 columns), not a shrunk desktop.
- Palette: bg #06121F, text #D6F4FF, accent #5FD4F0, dim #7FA9BF, warning
  #FFC857, error #FF8A80 (always with a symbol or word). Case cream #E8E1D0,
  keys #2E5C8A / #1F3F66.
- Machine: original bulky blue-and-cream terminal, two-tone keycaps, trackball.
  No show names, logos, fonts or screens.
- CRT: separate saved toggles for scanlines and glow; scanlines <=8%, off on
  phone; no whole-screen flicker; honour prefers-reduced-motion.
- Phone: one program full screen, bottom taskbar, targets >=48px, deadline and
  clues always visible, no drag or double-click.
- Start: "press to power on" (unlocks audio), boot <=2s and skippable,
  returning players skip it, windows open <=150ms.
- Typing sound: 6-10 variants plus space and Enter, never the same twice, pitch
  0.95-1.05, at most ~14/s, silent on spaces, stops on skip; mute on taskbar,
  separate typing and UI volume, saved. CC0 only (verify the licence on the
  page and record it in assets/README.md), or synthesise.
- Keep the page near 1 MB.
- Tests should not depend on pixel positions: publish clickable targets in
  `window.codamState.targets` (name, x, y, w, h in CSS px).
