# Session handoff

Last updated: 2026-12-07

[PSModern 1.7.0](https://github.com/carbiecarbie/psmodern/releases/tag/v1.7.0)
is published, tagged at `09bd44b`, with milestone 23's six more SMS Power!
scripts and the first-save window fix. Nothing is pending for it.
RecompLauncher catalog approval is tracked separately.

No milestone is chosen next; the maintainer starts each one explicitly.

## Issue 15: widescreen on 16:10 screens (accepted, not released)

Accepted by the maintainer on 2026-12-07 after a Windows play-test and
committed on `main` as `7413dcb`. With no new option, ON and FILL on Windows
and macOS show 320 to 344 columns, as many as fit at the largest whole-number
scale for 320; Android keeps 344. The complete suite passed 480/480 with no
skip on that code. His notes file was left empty and his saved options hold
ON only, so what he looked at is his word: he found the difference subtle on
his 16:9 monitor, ran the 1366x768 case and approved all three decisions.

- **No release is planned.** If one is made, run the real package scripts
  (`tools/package-release.ps1`, `tools/package-android-release.ps1`); the
  Android project compiled for both ABIs, but the release script's symbol
  check was not run on this change.
- **The reply on the issue is not posted.** A draft is in
  `../issue15-wide/issue-answer-draft.md`; posting needs the maintainer's word.
  The issue stays open: the filter and texture-pack suggestions are not done.
- **Candidates for later** (roadmap): the filter folded into the CRT TV row,
  the 16:10 fit on Android, Windows display scaling.

## Cleanup

Done on 2026-12-07 with the maintainer's word: the worktrees `../m23-wt`,
`../m23-fit`, `../m23-review-a`, `../m23-review-c` and `../m23-review-d` and
the branch `milestone-23`, local and on GitHub, are removed.

Left over: the worktree `../issue15-wt` (a copy of what is now committed)
and the scratch folders `../issue15-wide` and `../issue15-playtest` can be
removed with the maintainer's word. Also three empty folders, `../m23-review-a`, `../m23-review-c` and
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
