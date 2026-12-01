# Session handoff

Last updated: 2026-12-01

Milestone 22 is accepted on `main`. The playable implementation is
`a9fd7db`. The maintainer approved the motion preview and delegated the
final playable assessment. **Options → CRT TV** applies and saves the
single CRT effect immediately. The [milestone results](milestone-22-plan.md)
cover the Windows visual comparison, frame times and the Android touch test.

The strict Windows runs used UCRT64 on PATH, `PSMODERN_LOCKSTEP_STRICT=1`
and all 16 logical processors. PowerShell kept each CTest command alive,
redirected its output, and waited for its exit code. All exited 0.

| CTest selection in `build-rel` | Passed | Failed | Skipped | Log in `build-rel` |
| --- | ---: | ---: | ---: | --- |
| `-L fast` | 205 | 0 | 0 | `m22-fast-final.log` |
| `-LE '^playthrough$'` | 460 | 0 | 0 | `m22-complete.log` |
| `-L '^playthrough$'` | 378 | 0 | 0 | `playthrough.log` |

The playable Windows copy and guide are in `../m22-playtest/`, the approved
motion comparison is in `../m22-crt-preview/`, and the Android emulator
captures and test APK are in `../m22-device/`. The Android check used a
private package and both orientations. Physical-phone frame times are unmeasured.

The latest packaged release is [1.5.1](https://github.com/carbiecarbie/psmodern/releases/tag/v1.5.1).
The CRT is available from source. The next release and milestone await a
maintainer decision.
