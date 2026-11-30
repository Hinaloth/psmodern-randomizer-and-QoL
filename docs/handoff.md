# Session handoff

Last updated: 2026-11-29

[PSModern 1.5.1](https://github.com/carbiecarbie/psmodern/releases/tag/v1.5.1)
is published. Tag `v1.5.1` points to `a4b952c`. The maintainer tested and
accepted the Windows launcher change in `508bb8d`. It downloads and verifies
the official SMS Power! v2.6.1 source archive and identifies the required ZIP
when the player selects a patch package.

The strict complete suite passed 459/459 on the accepted implementation.
After the version bump, the PowerShell runner was awaited through exit 0
for the strict fast suite (204/204, zero skips). Logs are
`build-rel/translation-complete.log` and `build-rel/release-1.5.1-fast.log`
in the `psmodern-reference-stop/psmodern` worktree.

The exact Windows release ZIP started with System32 alone on PATH in a
non-ASCII folder. Its launcher downloaded and installed both scripts in a
fresh profile, then diagnosed the real EN patch in the native file picker
and preserved the installed pack. The signed Android APK has the prior
release certificate and versionCode 10501. The
[macOS package workflow](https://github.com/carbiecarbie/psmodern/actions/runs/46334915537)
checked the extracted app on arm64 and x86_64. The three downloads matched
their local SHA-256 values. Packages and verification evidence are in
`../release-1.5.1/`. Interactive download checks on an Android device and a
Mac remain available as follow-ups. No next milestone has been selected.
