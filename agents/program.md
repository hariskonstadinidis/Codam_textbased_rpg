# program.md: shared rules for every agent

Goal: a ready-to-deploy game. Phase 1 proves Milestone 1. No new milestones
until the M1 gate passes and the user says go.

## Rules
1. Read the code and look at the real thing before theorising.
2. Edit only the files your program file says you own. If you need a change
   elsewhere, put it in your final report.
3. One change per experiment. Write the prediction first, then measure.
4. Keep or revert on the measurement. Log both in `results.tsv`.
5. Every bug fix comes with a test that failed before it.
6. Never loosen a check, band or test to get a pass.
7. Fairness is the best trait: no dice rolls after the player commits.
8. Do not chase the 0% DECISION metric (TUNING.md, iterations 6-8).
9. Commit on your own branch, small commits. Never push.
10. Use at most one core for sim or builds (`--jobs 1`, no `-j`). Keep any
    single command under about a minute, or split it and run parts in parallel.

## Loop
predict -> change -> `./eval.sh fast` -> keep or revert -> log -> next.

## results.tsv
Tab separated: commit, agent, hypothesis, predicted, measured, kept (yes/no).

## Toolchain
Installed outside the repo in /goinfre/hkonstan/codam-toolchain:
raylib 5.5 (`raylib-native/src`, `raylib-web/src`) and emsdk 3.1.74
(`source emsdk/emsdk_env.sh`).

## M1 gate
| check | pass |
|---|---|
| fairness proof | perfect play clears every board x starting-skill setup (enumerated) |
| balance n=20000 | lay-expert 60-75, coder-expert 90-97, stubborn and one-note <=1, each tool >=20% |
| unseen seeds | same bands on a seed range never used for tuning |
| engine | unit tests + 100000 random-action runs under ASan/UBSan |
| browser | win and loss on 1366x768 and 390x844, keyboard, mouse, touch; no cropping, console errors or external requests |
| persistence | record survives reload; logins stay separate; fresh sessions differ |
| blind playtest | 5 fresh agents finish a run unaided and explain why they won or lost |
| stability | 3 rounds in a row all green with no new P0/P1 (give up and report after 8) |
