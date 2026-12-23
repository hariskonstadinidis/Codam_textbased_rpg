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
