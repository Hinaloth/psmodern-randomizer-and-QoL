# Session handoff

Last updated: 2026-12-06

[PSModern 1.6.1](https://github.com/carbiecarbie/psmodern/releases/tag/v1.6.1)
is published, tagged at `1def906`. `main` holds the approved
[milestone 23 plan](milestone-23-plan.md) and none of its implementation.
RecompLauncher catalog approval is tracked separately.

## Milestone 23 is implemented and waits for the maintainer's play-test

The implementation is on the branch `milestone-23` (worktree `../m23-wt`,
with its own `build-rel`). The maintainer authorized, on 2026-12-06, a
commit there and a push of that branch only, so that hosted CI runs on
Windows and macOS; macOS is confirmed only there. `main` is not touched and
the merge waits for his acceptance. The main checkout stays as the release
1.6.1 baseline.

The work was orchestrated: Claude Opus and Sonnet agents wrote every part,
one writer at a time, and Codex `gpt-6.2-astra` (effort `high`, read-only,
on snapshot checkouts) reviewed it in three rounds. Every finding was
fixed. Evidence is outside the repository, in `../m23-evidence/`: briefs,
reports and notes of each part, the three review reports (`review/`), the
fit sweep's frames (`part-d/`), the final packages and their checks
(`part-d/package-final/`).

- **What exists.** Eight scripts import from the pinned ZIP into a new pack
  beside the old one; `language.txt` version 3; a scrolling Language list
  and a bounded Language window in Options; the project's own in-play text
  in six languages; credits per script; seventeen new font letters; a fit
  sweep as tests (`translation_fit_fixture` in CI, `translation_fit_US` and
  `translation_fit_BR` with the real files).
- **Tests.** On the final build the complete suite passed 480 of 480 with
  no skip (`build-rel/complete-suite.log`) and the playthrough group 378 of
  378 (`build-rel/playthrough.log`), run as one background command with a
  completion notice after a full rebuild. A first run had failed 36 automap
  and wide view tests because six test objects were stale: ninja's
  dependency log was damaged
  (`../m23-evidence/review/suite-regression-notes.md`); no source changed.
- **Rows that did not fit.** The sweep found composed battle rows too wide
  in some scripts. On 2026-12-06 the maintainer chose, from rendered
  sheets, the layout the code has and `docs/design.md` section 5.5
  describes. `literal` and the cartridge languages change in no steady
  frame; `en` changes in the Power Boost recipient heading; `en` and
  `literal` change in 38 page-turn redraw frames each, where release 1.6.1
  let a name stick out of the battle item list.
- **Seen in real frames and equal in release 1.6.1** (compared pixel by
  pixel in the English script, `package-final/item7-baseline/`): while the
  battle item list is open, the enemy name window is reduced to its top
  border, because the cartridge's own item window covers its rows. Not
  changed.

## The play-test kit

`../m23-playtest/`: `guia.md` (Portuguese, nine items, about 40 minutes on
Windows and 15 on the Galaxy S24), `anotacoes.md`, three launchers with
isolated profiles (two start with the release 1.6.1 English pack, one with
a saved script and no pack), `windows/psmodern.exe` equal to
`build-rel/psmodern.exe` (SHA-256 in `build.txt`), and
`android/PSModern-M23-S24.apk`, a separate package `org.psmodern.game.m23`
that `android/Preparar-S24.cmd` installs beside the released app. The
fixture save has a slot 4 on the Palma coast, made with the game's own save
menu, where the long-named enemy of the layout appears. The launchers were
opened once and the three profile states proven headless; the profiles are
in their seeded state. The phone was not touched.

## Next step

1. Read the hosted CI result of the `milestone-23` branch.
2. The maintainer's play-test with the kit; then read `anotacoes.md`, the
   profile files and logs before treating an item as done.
3. After his acceptance: the closure documents
   (`../m23-evidence/part-d/project-status-closure.patch` holds the status
   bullet), the plan's status line and the merge. A production change after
   the play-test needs a new complete suite run.
