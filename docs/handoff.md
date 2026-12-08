# Session handoff

Last updated: 2026-12-08

## Issue 16 and Enhanced window-lifecycle fixes

Investigated and fixed GitHub Issue #16 (air-castle Serpent victory dialogue
blocking field menus, and chest spell + full-inventory drop menu overlap), the
maintainer's defeat -> title -> Continue report, and every other leaked Enhanced
window or dialogue found in a full ROM sweep, across US Rev-A and Brazilian
cartridges (Original mode is untouched).

What changed:
- Observed transitions and exits in `src/game/retro_events.h`,
  `src/game/battle_outcomes.cpp`, `src/game/scenes_interaction.cpp`,
  `src/game/scenes_script.cpp`, and `src/game/dungeon_objects.cpp`: added
  observation on `00:1601`, `00:1602`, `00:1656`, `00:3D36`, `00:3D47`,
  `00:3D4E`, `01:467F`, and `01:6939`.
- Non-destructive clearing in `src/app/retro_text.h/.cpp`,
  `src/app/retro_windows.h/.cpp`, and `src/app/frame_driver.h/.cpp`: clears
  abandoned Enhanced windows/dialogues across scene-load, title, and name-entry
  dispatches (`00:00AF`), picture/dungeon redraws (`00:3D36`/`00:3D47`/`00:3D4E`,
  `01:467F`, `01:6939`), field-menu command returns (`00:36EF`), battle
  restorations (`00:1601`, covering `CHAT`/`TELE`/`Sphere` escapes via `00:163E`),
  and enemy `31h` exits (`00:1602`/`00:1656`), while keeping `battle_ended_` so
  post-battle chests (`00:28DB`) and post-battle interaction dialogues (`4Ah`,
  `49h`) use field layout even when `$C29D` stays `FFh`. Preserves `credit_frames_`
  and `RetroTextSession` source/event counters.
- Layering and cursor focus in `src/app/retro_screen.cpp`: draws `Window::items`
  above `Window::magic`, suppresses the buried spell-caster picker and magic
  HP/MP/cursor overlays while `Window::items` is open (`TRAP`/`TELE` chests
  with full bags), and suppresses `Window::actions` cursor highlight while
  `Window::question` is active (`Sphere` chests).
- Regression coverage added in `tests/retro_text_tests.cpp`,
  `tests/retro_screen_tests.cpp`, and `tests/retro_gameplay_tests.cpp`; docs
  updated in `docs/how-it-works/menus.md` and `docs/original-quirks.md`.

Verification on final production build (`build-rel`, UCRT64):
- `ctest --test-dir build-rel -LE '^playthrough$' -j 16 --output-on-failure --no-tests=error`:
  exited `0`, `485/485` passed (`100%`), `0` failed, `0` skipped (`build-rel/ctest-full.log`).

Pending:
- The fix is shipped in [PSModern 1.10.1](https://github.com/carbiecarbie/psmodern/releases/tag/v1.10.1). Posting the reply and closing GitHub Issue #16 awaits maintainer confirmation.

## Milestone 25

[Milestone 25](milestone-25-plan.md) was accepted on 2026-12-08. The
maintainer completed the Windows play-test, waived the Android device
play-test, and authorized closing and publishing the milestone. The
maintainer chose US Rev-A as the playable base and
the player's Japanese dump as the source of the original text and glyphs.
Both dumps must be registered to choose Japanese. The same Japanese dump
also supplies FM if the player enables it independently.

The Japanese text reader, font, language picker, live switch and authored
Enhanced help are integrated. PSModern's settings use English and the
save-name editor uses the US Latin keyboard. The tested BR to Japanese to
Automatic round trip kept the save, automap and selected FM audio.

The first complete UCRT64 run (`ctest --test-dir build-rel -LE
'^playthrough$' -j 16 --output-on-failure --no-tests=error`) returned 8 with
484 passed, zero skips, and a stale `app_unit` watch-list assertion. Only the
test expectation changed. The rebuilt `app_unit` passed in the `-L '^fast$'`
rerun, which returned 0 with 208/208 passed and zero skips on the same
production build. Both exits were awaited. Logs: `build-rel/m25-complete.log`
and `build-rel/m25-fast-recheck.log`. The separate `-L '^playthrough$'` run
returned 0 with 378/378 passed and zero skips. Its exit was awaited, and
`build-rel/m25-playthrough.log` records the result.

The fit sweep found zero remaining Japanese pixel-level issues. The real
ending test resumes from the original US recording's pre-finale frame and
checks Japanese portrait dialogue, native credits and the return to the title.

The fixed test kit is in `../m25-playtest/`. The three Windows launchers and
the standalone MesenCE Japanese reference launcher were opened and checked.
The signed Android test APK passed package checks for ARM64 and ARMv7 with
the official signer. No Android device was connected. The kit's `build.txt`
records the artifact hashes and `Guia.md` describes the maintainer play-test.
The milestone closed in `d6d3631` and ships in PSModern 1.10.0.

## Milestone 24

The maintainer accepted the Windows play-test and requested matching setup
styling before closing [milestone 24](milestone-24-plan.md). The RPG-style
Options, shared language picker, setup, launcher and translation installer
were committed as `35642e6` and pushed to `main`. They ship in PSModern 1.9.0.

After the final Windows build, one durable UCRT64 host session ran
`ctest --test-dir build-rel -LE '^playthrough$' -j 16 --output-on-failure --no-tests=error`
and the same command with `-L` for the playthrough group. Both exits were
awaited and returned zero. The normal suite passed 480/480 and the
playthrough group passed 378/378, both with zero skips. Evidence:
`build-rel/m24-setup-build.log`, `build-rel/m24-setup-complete.log`, and
`build-rel/playthrough.log`. The Android debug APK built for both ARM ABIs
(`build-rel/m24-setup-android.log`). No Android device was connected for a
hands-on setup check.

The Windows play-test profile remains in `../m24-playtest/saves/`. To view
the final setup with a clean profile, use
`../m24-playtest/final/Abrir-configuracao.cmd`. Its version and SHA-256 are
in the adjacent `build.txt`. The native picker was tested with cancellation
and a successful Brazilian ROM import in a separate profile. Renders are in
`../m24-screens/`.

## Release baseline

[PSModern 1.10.1](https://github.com/carbiecarbie/psmodern/releases/tag/v1.10.1)
is published (2026-12-08). The tag points to
`137c68e75d8b2d7304630eb8cd3511f93ac3a682`. It ships Windows x64, Android
ARM64 and ARMv7 (`versionCode 11001`), and universal macOS. The fast suite
passed 208/208 locally (reusing the complete 485/485 run from `44ab800`),
and Windows and macOS CI passed on the tag commit. The exact Windows ZIP
passed a clean-profile smoke check from a path with accents with `PATH`
restricted to `System32` (no interactive maintainer play-test was held, as the
maintainer authorized publishing directly). The Android APK matches the official
1.10.0 signer (`30d98c6879947a5f9b45f80e892bea3c3eb56527ce85a1e715c588bdfd29edfe`)
with `versionCode 11001`, both ARM ABIs, and zero Z80/oracle symbols. The
universal macOS package passed its signature, architecture, and version
checks (second workflow dispatch after the first failed to acquire a runner).
All three public downloads matched their local SHA-256 values.

Packages and verification logs are in `../release-1.10.1/` and the notes
are in `../releases/release-notes-1.10.1.md`. RecompLauncher catalog approval
is tracked separately.

## Issue 15 (open)

The reply was posted on 2026-12-07. The issue stays open: the HD upscaling
filter and texture packs are not done. Candidates for later (roadmap): the
filter folded into the CRT TV row, the 16:10 fit on Android, Windows display
scaling (the program declares no DPI awareness; not measured).

For release 1.8.0, no play-test of the exact packages was held (the
maintainer approved a development build of the same code and authorized the
release). The macOS workflow needed three runs because the first two never
got a runner.

## Cleanup

Done on 2026-12-07 with the maintainer's word: the worktrees `../m23-wt`,
`../m23-fit`, `../m23-review-a`, `../m23-review-c` and `../m23-review-d` and
the branch `milestone-23`, local and on GitHub, are removed.

Also done on 2026-12-07, with his word: the worktree `../issue15-wt` and the
scratch folders `../issue15-wide`, `../issue15-playtest` and
`../release-1.8.0` are removed. The release notes are in
`../releases/release-notes-1.8.0.md`.

Left over: three empty folders, `../m23-review-a`, `../m23-review-c` and
`../m23-review-d`, are held open by an idle process and can be deleted once
it exits.

Kept outside the repository: evidence in `../m23-evidence/` (the suite and
build logs of the removed worktrees are in its `build-logs/`), the plan
review material in `../m23-plan/`, the play-test kit in `../m23-playtest/`,
the release packages and logs in `../release-1.7.0/`, the release notes in
`../releases/release-notes-1.7.0.md`.

## Lesson for the next milestone that adds source files

During the milestone's package check, run
`tools/package-android-release.ps1 -AllowDirty -UseWorkingTree`. The debug
build does not run the release script's symbol check, which refuses any
`z80_*` symbol in `libmain.so`; release 1.7.0 needed a rename for it.

## Open points for later

- The roadmap candidates: a native-speaker review of the French, Spanish,
  Catalan and German in-play text, and the three Enhanced-interface
  oddities release 1.6.1 already had.
- Need the maintainer's approval: the `docs/design.md` goals line
  ("English and Portuguese to begin with"); the root `AGENTS.md` "No new
  art" line, which does not cite the letters approved on 2026-12-05; its
  "Project language" paragraph, which describes only English and Portuguese
  player-facing screens.

## Milestone 26 on branch `randomizer`

Milestone 26 (optional item randomizer, Tier B) is on branch `randomizer`;
see [its plan](milestone-26-plan.md) and
[how it works](how-it-works/randomizer.md). It is off by default and changes
nothing when off: without a seed nothing is patched or hooked.

Done: the core in `src/rando/` (catalog read and checked from each cartridge,
computed dungeon logic plus the maintainer's logic sheet, assumed fill,
spoiler, data-only image patch), the session at the exploration wait (story
events, companions in order, notes naming event items and story gifts,
repeating hints), RANDOMIZER under PLAY on the start screen with the settings
(shuffled shops, money chests, Progressive companions, NPC checks, Cheap key
items, Empty chests, XP as Item), a save folder per seed keeping its placement, `--randomizer` on
`psmodern` and `psmodern_replay`, tests and the how-it-works chapter. The
branch's own fix for the slot window after the save naming screen gave way to
`main`'s (`8c72d50`) when `main` was merged after release 1.7.0. Later commits add the Automap's REVEALED value, the
Door keys, Menu cursor and Hover button switches, notes that stay until
dismissed (or 30 seconds), Eppi's elder deciding his chest in a seed, and the
Options pages QUALITY OF LIFE and GRAPHICS
([player controls](player-controls.md#in-game-options)).

Checked on Linux with the US Rev-A and the Brazilian cartridges: the
randomizer tests (20,800 seeds per cartridge, both catalogs agreeing, the
session in Original and Enhanced) and seeded lockstep runs of each
`first-dungeon`. The other failures in that environment need Windows
`%APPDATA%`, the reference start images, or another SDL version, as before
the branch.

The maintainer played a seed to the ending and accepted each switch in play
(2026-12-06). One-time shop slots and kept declined chest items are deferred.
Parked: a generation setting to keep or remove the Baya Malay pit that makes
TRAP necessary, and a replacement for a duplicate Passport.
