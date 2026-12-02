# Session handoff

Last updated: 2026-12-02

[PSModern 1.6.0](https://github.com/carbiecarbie/psmodern/releases/tag/v1.6.0)
is the published version for Windows, macOS and Android. Its desktop ZIPs
predate RecompLauncher Easy Setup.

[PR 13](https://github.com/carbiecarbie/psmodern/pull/13) adds a launcher
manifest to future Windows x64 and universal macOS ZIPs. It starts the
existing program with one positional cartridge path. The US Rev-A and
Brazilian checks match the sizes and CRC32s in [the design](design.md).
No game code or save format changed. The manifest passed the official schema.
Both [native package checks](https://github.com/carbiecarbie/psmodern/actions/runs/46893531293)
passed on the extracted ZIPs: unmodified startup opened the file picker, and
a zero-byte test file in a path with spaces and accents reached the size check.
The Windows check ran with only System32 on PATH. The macOS check verified
both CPU slices, the app signature and the package file inventory.

Before tagging another release, run the private complete suite, sign the
Android build, and play-test the exact release packages as described in
[release packaging](development.md#release-packaging). The published 1.6.0
play-test and suite remain evidence for that release. Catalog approval is
tracked separately from releasing the game.
