# Session handoff

Last updated: 2026-12-08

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

[PSModern 1.9.0](https://github.com/carbiecarbie/psmodern/releases/tag/v1.9.0)
is published (2026-12-08). The tag points to
`249fbff56255a39c3eac6368824c79f458e8183f`. It ships Windows x64, Android
ARM64 and ARMv7, and universal macOS. The fast suite passed 208/208 on the
tagged code. Logs, packages, and upload verification are in
`../release-1.9.0/`. Published hashes are also in
`../releases/release-notes-1.9.0.md`.

The exact Windows ZIP was exercised from a path with accents and a clean
profile. The Android APK matches the official 1.8.0 signer. No Android
device was connected. Windows and macOS CI passed on the tag commit.
RecompLauncher catalog approval is tracked separately.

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
