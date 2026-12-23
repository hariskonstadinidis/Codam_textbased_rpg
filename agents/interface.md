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
- Readability beats CRT: <=80 columns; phone text >=18 CSS px; phone is its own
  layout (about 36 columns), not a shrunk desktop.
- Screen palette (user decision, replaces the blue one): green phosphor. bg
  #050B06, text #9EF082, bright #BAFC9A, amber #FFBC0A for danger only (always
  with a symbol or word). Dim text must still reach 4.5:1. No blue on screen.
- Machine (second user reference, replaces the first): one moulded cream shell,
  teal funnel bezel, wide bulging glass, ribbed side knobs, button and LED on the
  right, full keyboard with legends and a black trackball, dark green room. It is
  a render from `tools/machine.py` with texture from `machine_finish.py`; phones get the same colours as a thin frame.
  No straight sides: shell, face and glass are bowed curves (`egg`), and the wide
  blend in `d_shell` is the neck. The glare is a list of separate room lights
  (`LAMPS`), not a haze. Knobs stand in front of the shell and show their backs.
- The mouse is part of the machine: an arrow drawn on the glass (`.ptr`), and the
  trackball (`.ball`, flecks over the render) turns with it and rumbles, louder
  the faster it goes (`SND_ROLL`, UI volume, mute). Off the glass the arrow waits
  at the edge and the system cursor shows. Mouse only, never touch.
- The drawn keyboard follows the player: held keys stay down, clicks tap a key.
  The drawn keys can be pressed with the mouse too. The page itself sounds every
  press and every release (`down` and `up` in `sound.h`), unthrottled, each key
  with its own pitch and place; the game only sounds text that types itself.
- Everything in the game is inside the glass: login, desktop, windows, taskbar.
- Desktop screen (fourth user reference, replaces the tabs and side panel): menu
  bar, two columns of icons, status line with level, XP and days left; a run
  opens on the bare desktop with one unread mail. One window at a time, to the
  right of the icons. Only icons the game needs: no Evaluate, because evaluating
  is a command in the terminal. Every menu works (Y, F, W; Help is H). Esc closes
  a window; on the bare desktop arrows and Enter open an icon and the game's own
  keys do nothing. Icons are pixel art in `src/ui/art.h`, drawn in whole pixels.
  Phones keep one program and a taskbar.
- On a desk the grid is always 93x25 and scales with the machine; lines never
  go below 14.6px, the front of the keyboard is cropped first.
- Draw it as original art. No show names, logos, fonts or screens; do not ship
  or trace the photo.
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
