# Session handoff

Last updated: 2026-12-01

[PSModern 1.6.0](https://github.com/carbiecarbie/psmodern/releases/tag/v1.6.0)
is published, tagged at `9814286`. CRT TV is available in Options in all
three public downloads. The maintainer reported that the play-test passed.
The Android APK has versionCode 10600 and the previous official certificate.

The release reused the strict complete suite (460/460) and milestone
playthroughs (378/378) on the same game code. The version build passed all
205 fast tests with zero skips. PowerShell waited for CTest to exit 0 with
UCRT64 on PATH, PSMODERN_LOCKSTEP_STRICT=1 and 16 logical processors.
The logs are `build-rel/m22-complete.log`, `build-rel/playthrough.log` and
`build-rel/release-1.6.0-fast.log`.

The extracted Windows ZIP launched with System32 alone on PATH. Both
[CI jobs](https://github.com/carbiecarbie/psmodern/actions/runs/46638492145)
passed. The [macOS packaging run](https://github.com/carbiecarbie/psmodern/actions/runs/46639041762)
tested the extracted universal app. All three assets downloaded from the
release matched their local SHA-256. Evidence is in `../release-1.6.0/`.
The next milestone awaits a maintainer decision.
