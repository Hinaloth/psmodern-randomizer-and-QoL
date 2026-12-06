# Session handoff

Last updated: 2026-12-05

[PSModern 1.6.1](https://github.com/carbiecarbie/psmodern/releases/tag/v1.6.1)
is published, tagged at `1def906`. Its Windows x64 and universal macOS ZIPs
include `recomplauncher.json` for RecompLauncher Easy Setup; the game is the
same as in 1.6.0. The Android APK has versionCode 10601 and the previous
official certificate. The maintainer reported that the play-test of the exact
packages passed.

The strict complete suite passed 460/460 with zero skips on the release
commit. A background PowerShell ran it with UCRT64 on PATH,
PSMODERN_LOCKSTEP_STRICT=1 and 16 logical processors, and its completion
notification was awaited. The log is `build-rel/release-1.6.1-complete.log`.
The extracted Windows ZIP printed `PSModern 1.6.1` and opened the game both
with a cartridge path and with no arguments, with only System32 on PATH.
Both [CI jobs](https://github.com/carbiecarbie/psmodern/actions/runs/47591489077)
and the [macOS packaging run](https://github.com/carbiecarbie/psmodern/actions/runs/47591495394)
passed. All three assets downloaded from the release matched their local
SHA-256. Evidence is in `../release-1.6.1/`.

The published 1.6.1 Windows ZIP's `THIRD-PARTY.txt` mixes CRLF and LF line
endings, with unchanged text: under `.gitattributes`, `tools/package-release.ps1`
is checked out with LF, and its here-string kept the script's line endings.
The script now normalizes that notice to CRLF; a `-BuildDir` test package
produced a CRLF-only notice with the same text. The Android and macOS
notices are LF-only, as before.

RecompLauncher catalog approval is tracked separately; the README badge links
to the launcher home until the project has a catalog ID. The next milestone
awaits a maintainer decision.
