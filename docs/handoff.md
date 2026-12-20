# Session handoff

Last updated: 2026-12-20

## Milestone 26 complete

The maintainer accepted [milestone 26](milestone-26-plan.md) on 2026-12-20
after the Windows play-test and authorized commit and push to main. Closing
commit **Close milestone 26 with battle reward rates and save times** on top of `dbad627`.
Both independent Tier A reviews are complete, including the fix for retrying
a failed time write after the engine stops. The fixed Windows kit is in
`../m26-playtest/`. Its executable matched the tested build. Slot 1's saved
bytes matched the time record, the profile matched the save, and the options
backup matched the initially empty profile.

The UCRT64 background PowerShell runners in `../m26-evidence/` ran on the
same build. Both processes were awaited and their exit files checked.

- `ctest --test-dir build-rel -LE '^playthrough$' -j 16 --output-on-failure --no-tests=error`
  returned 0, 485/485 passed in 258.19 s, no failures or skips.
  Evidence: `build-rel/m26-complete.log` and `build-rel/m26-complete.exit`.
- `ctest --test-dir build-rel -L '^playthrough$' -j 16 --output-on-failure --no-tests=error`
  returned 0, 378/378 passed in 212.66 s, no failures or skips.
  Evidence: `build-rel/playthrough.log` and `build-rel/m26-playthrough.exit`.

The tested RelWithDebInfo executables were linked with `-Wl,--strip-debug`
to limit disk writes. The original empty linker flag was restored, so a new
build may relink. The private citation checker reported the same 13 existing
issues on unchanged files. No Android or macOS build this milestone.

The maintainer authorized the 1.11.0 release and two follow-ups to neohyuga.
Issues [#20](https://github.com/carbiecarbie/psmodern/issues/20#issuecomment-7880632064) and [#21](https://github.com/carbiecarbie/psmodern/issues/21#issuecomment-7880632188) remain open for feedback. Quick
and the color presets are outside this release. The US ending replay on the
fork showed six shortened dialogue waits with Quick. Next, compare a specific
battle or save example if the contributor provides one. No new work approved.

## Scope received on 2026-12-20

The maintainer chose two parts of neohyuga's proposals on 2026-12-20.
The starting point was main at `dbad627` with only this handoff edited.

- Issue #20, neohyuga/psmodern `319d8ae` relative to `d0db8af`. Allow
  independent battle EXP and meseta rates. Keep meseta tied to EXP by
  default. Older readers reject 150% and 300% EXP even in a legacy file.
- Issue #21, neohyuga/psmodern `83bd908`. Show the last save time per slot
  in Enhanced. Keep the cartridge save unchanged. The fork never stages
  the time in play. Test actual saves, identical slots, write retries
  and invalid dates.

Planning, implementation and save reviews covered only these two features.
The Linux port, Quick pauses, palettes and minimap stayed out of scope.

## Local build and archive state

The disk cleanup kept the configured build directories, test inputs, logs,
the main Windows executable and the milestone 23 to 25 play-test kits in
place. Before running CTest, rebuild the selected tree with
`cmake --build build-rel` or `cmake --build build-norom` from this repository.
The next Android build will regenerate native intermediates.

Some older play-test kits, probes and captures are archived locally. From
the parent directory, run `python _arquivo-local-2026-12-15/restore.py m20-playtest-final`
with the original folder or file name. Add `--list` to preview. This needs
Python 3.11 or later and zstd. It leaves existing files untouched. Keep the
archive directory together and private. Generated build outputs and Gradle
caches are excluded from restoration.

The agent instructions now allow selective delegation and specify the
checks for documentation-only changes. Tier A reviews and validation for
code changes still apply. The open decisions below remain with the maintainer.

## Enhanced window-lifecycle audit fixes

A read-only audit of the Enhanced interface's window lifecycle (2026-12-10)
confirmed four defects and one text defect on both cartridges. The maintainer
authorized the fixes, their commit and push to `main` (`c4d2f6f`) and a
release: they ship in PSModern 1.10.2 (see the project history).
Original mode is untouched.

What changed:
- `src/app/frame_driver.cpp`: a load dispatch at `00:00AF` that finds the
  encounter byte `$C29D` still set counts as a finished battle, so a message
  after leaving and re-entering a dungeon no longer uses the battle layout.
- `src/app/retro_windows.h/.cpp` and `src/app/retro_screen.cpp`: a yes/no
  question (`00:37A3`) records the row chosen in the window that asked it. The
  member picker (hospital, church) and the spell list (chest spell) keep that
  row marked while the question has the cursor.
- `src/app/retro_screen.cpp`: the money window opens to the left of a member
  picker that holds the top right corner, and the equipment sheet is drawn
  above the item list.
- `src/app/retro_text.cpp`: the dialogue gets a space where the native printer
  changes rows by itself after a full 18-letter row (US words were joined).
- Tests in `tests/retro_screen_tests.cpp`, `tests/retro_text_tests.cpp` and
  `tests/retro_gameplay_tests.cpp`; chapters `docs/how-it-works/menus.md` and
  `docs/how-it-works/text.md`; three entries in `docs/original-quirks.md`.
- Kept as deliberate exceptions (maintainer decision, 2026-12-10, recorded in
  the menus chapter): Enhanced removes the windows of enemy `31h` at its
  scripted exit, and shows the field menu alone after the declined item of
  scene `A2h`.

Verification on the final production build (`build-rel`, UCRT64):
- `ctest --test-dir build-rel -LE '^playthrough$' -j 16 --output-on-failure --no-tests=error`
  ran once in a background shell and its completion notification was awaited:
  exit `0`, `485/485` passed, `0` failed, `0` skipped
  (`build-rel/audit-fixes-complete.log`, exit code in
  `build-rel/audit-fixes-complete.exit`). Only documentation changed after it.
- Built against the code before the fix, the new tests fail on both ROMs.
- A replay of every recording with the fixed build (US 46 recordings, 830,481
  frames; BR 36 recordings, 755,884 frames) found no leaked window and no
  battle layout during free exploration.
- `git diff --check` is clean. The private citation checker reports 13
  failures, all on lines this change did not add: eleven Japanese-cartridge
  citations in `src/app/japanese_text.cpp` and `src/app/retro_font.cpp`, and
  one address cited twice in the dialogue-flag entry of
  `docs/original-quirks.md`.

Evidence outside the repository: `../audit-2026-12-10/` holds the before and
after sheets (`antes-depois-1.png`, `antes-depois-2.png`), the single pictures
and the logs.

Pending:
- The maintainer has the sheets. Two points of looks are open to his word:
  the money window's new place, and the item list's top edge still showing
  behind the equipment sheet.
- Suspected in the audit and not reproduced: the 24-item branch of `00:201C`,
  the church's second question, a world-map variant of the stale battle
  layout, the fade after the air-castle fight, and the lost fight with enemy
  `31h`.
- The stale battle layout is covered by a forced-path gameplay test and by a
  scratch replay of the deep-dungeon recording
  (`../audit-2026-12-10/logs/deep-dungeon-reentry.txt`). No CTest covers it
  with real play.
- Issue #16: the fix shipped in
  [PSModern 1.10.1](https://github.com/carbiecarbie/psmodern/releases/tag/v1.10.1).
  Posting the reply and closing the issue awaits maintainer confirmation.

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

[PSModern 1.11.0](https://github.com/carbiecarbie/psmodern/releases/tag/v1.11.0)
was published on 2026-12-20 from `c9934394a89b59d21e3c4cbffa4e41fd3a83ccc3`.
Only version references changed after milestone closure. The UCRT64 background
runner rebuilt build-rel and ran `ctest --test-dir build-rel -L '^fast$' -j 16 --output-on-failure --no-tests=error`.
Its process completed with exit 0, 208/208 passed, no failures or skips.
The previous 485/485 and 378/378 results apply. The linker flag used for the
local tests was restored. Windows and Android used clean exports of the tag
commit. [Windows and macOS CI](https://github.com/carbiecarbie/psmodern/actions/runs/50580508806)
and [Package macOS](https://github.com/carbiecarbie/psmodern/actions/runs/50581096920)
passed. Both workflow results were checked before publication.

The extracted Windows ZIP passed automated version, setup, US and BR
startup, save creation and normal exit checks with isolated profiles in
an accented path and PATH limited to System32. The signed Android APK
(`versionCode 11100`) passed both ARM checks and matches the 1.10.2
certificate. The extracted macOS app passed architecture, signature and
version checks. The maintainer played the milestone build on Windows.
The release packages had no separate human play-test. All three public
downloads matched local and GitHub SHA-256 digests.

Packages and logs are in `../release-1.11.0/` (fast.exit, ctest-fast.log,
exact-zip.log, package-android.log and published-verification.json).
Notes are in `../releases/release-notes-1.11.0.md`. RecompLauncher catalog
approval is tracked separately.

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
