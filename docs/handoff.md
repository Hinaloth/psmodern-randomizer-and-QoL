# Session handoff

Last updated: 2026-12-20

## Release 1.12.0 packaged for review, not published

The maintainer authorized commit, push, tag and Windows/Android/macOS
packaging, explicitly reserving publication until review. Release commit
97d5e4566ae3b035e6a35c0e9437f76505480e35 (Prepare release 1.12.0) and
annotated tag v1.12.0 were pushed. All three packages cite that commit.
The latest published release is still 1.11.0; no 1.12.0 release was created.

New since 1.11.0: milestone 27's Radar automap and live dungeon panel,
accepted in 5e0c910. Independent EXP/meseta rates and save timestamps
already shipped in 1.11.0 and remain included. Release-only edits changed
the CMake version and matching literals in two tests; no gameplay changed.

## Review files

All files are outside the repository in ../release-1.12.0/:

- PSModern-1.12.0-windows-x64.zip (5,867,253 bytes), SHA-256
  c04dabe01eda8b717d7543290df73719caa359b0e42d27af86028dc01957db47.
- PSModern-1.12.0-android-arm.apk (22,503,386 bytes), SHA-256
  a000b69cdaa9e9eefc142276c13fe81fbb6d798c69c37246c635c7a60bc38bdf.
- PSModern-1.12.0-macos-universal.zip (5,601,975 bytes), SHA-256
  b5b20d7d56b987574f35b72e9414d17da89f958928a6b8f4d792ba33fe50c70a.
- release-notes.md, SHA256SUMS.txt, LEIA-ME-REVISAO.md and validation logs.

The notes include the format 8 downgrade warning: Side in any retained
profile row requires format 8. Versions through 1.11.0 load the game with
default preferences and can replace those settings on Apply. Back up the
entire shared save folder before downgrading. Cartridge saves, exploration
records and save timestamps keep their formats.

## Verification

- Local final version build passed; strict fast suite passed 208/208,
  zero skips, exit 0, 47.84 s. Evidence: build-rel/release-1.12.0-build-final
  and release-1.12.0-fast-final .log/.exit files. The initial build
  exhausted memory at -j 16; retry used -j 2 and -Wl,--strip-debug, as at
  milestone 27 closure. Initial fast failures were the two old version
  literals; the passing run followed their correction. Original empty
  linker flag restored after testing; a later build may relink.
- Per tools/AGENTS.md, reused milestone 27's 485/485 normal tests (252.25 s)
  and 378/378 playthrough tests (213.15 s), no skips, exit 0. Evidence:
  build-rel/m27-edge-complete.log/.exit and playthrough.log,
  m27-playthrough.exit. No production behavior changed after those runs.
- Windows official clean-export packaging passed. The extracted ZIP in
  verificação-windows reported PSModern 1.12.0 with only System32 on PATH.
  See windows-package.log/.exit and windows-extracted-check.txt.
- Android official signed packaging passed signature, manifest/version,
  16 KiB alignment, licenses, forbidden-file and both ABI Build ID/symbol
  checks. versionCode 11200; same certificate as the local official 1.11.0
  APK. See android-package.log/.exit and android-update-check.txt.
- Package macOS run 50619343718 passed, including extracted app checks,
  arm64/x86_64 version execution, signature and dependencies. Downloaded
  ZIP hash matches the workflow checksum; embedded source commit checked.
  See macos-workflow.log and the ZIP's .sha256 companion.
- CI run 50619342331 on the release commit passed on Windows and macOS.
  See ../release-1.12.0/release-ci.log. CI without ROMs supplements, rather
  than replaces, the local ROM-dependent validation above.

Local packaging commands were awaited through exec session completion,
and exit files, outputs and package hashes were checked. The macOS workflow
was awaited with gh run watch --exit-status and downloaded with gh run download.

## Next

Have the maintainer review the packages and notes. Publication requires
a new authorization. The handoff-only follow-up does not change the packages.
The exact release-package human play-test remains pending. Milestone 27's
Windows play-test was accepted; no physical Android/macOS test or device
update was performed in this preparation. Do not move the release tag for
documentation-only updates.

Issues #20 and #21 await feedback on 1.11.0. No Quick or palette work is
approved. No psmodern-re changes were needed. The private citation checker
still has the previously recorded 13 entries in three unchanged files.
