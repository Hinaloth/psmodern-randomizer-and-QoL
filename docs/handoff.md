# Session handoff

Last updated: 2026-12-20

## Release 1.12.0 prepared locally

The maintainer requested a new release including the recent map and battle
reward changes. Live GitHub verification confirmed 1.11.0 is the latest
published release; independent EXP/meseta rates and save timestamps are
already in it. The new feature since that tag is milestone 27's Radar map
and live dungeon panel, accepted in 5e0c91059b459b90a9bb1d4ee86e0d53b8e43c9c.
main, origin/main and the live remote matched that commit before preparation.

Local changes: CMakeLists.txt version 1.12.0, the matching version literals
in tests/launcher_tests.cpp and tests/version_process_tests.py, and this
handoff. No production behavior changed. Release notes are prepared outside
the repository in ../release-1.12.0/release-notes.md. They explain the Radar
controls, carried-forward 1.11.0 features and the options format 8 downgrade
warning. Side in any retained profile row requires format 8; versions through
1.11.0 load the game with default preferences and can replace those settings
on Apply. Cartridge saves, exploration and save timestamps are unchanged.

## Validation

The final version build passed. Fast tests passed 208/208 with zero skips,
exit 0, in 47.84 seconds, using UCRT64 and PSMODERN_LOCKSTEP_STRICT=1:
`ctest --test-dir build-rel -L fast -j 16 --output-on-failure --no-tests=error`.
Logs/exits: build-rel/release-1.12.0-build-final.{log,exit} and
build-rel/release-1.12.0-fast-final.{log,exit}. The exec command was awaited
through its session completion; all results were inspected.

The first build exhausted memory linking debug symbols at -j 16 and was
stopped. The retry passed with -j 2 and -Wl,--strip-debug, the same linker
option used at milestone 27 closure. The first fast run passed 206/208;
launcher_unit and version_process still expected 1.11.0. Only those version
literals were corrected before the passing final run. Failure logs remain
under build-rel/release-1.12.0-*. The original empty linker flag was restored
after validation; a later build may relink.

Per tools/AGENTS.md, this version-only release reuses the milestone 27
complete validation: 485/485 normal tests in 252.25 s and 378/378 playthrough
tests in 213.15 s, no skips, exit 0. Evidence: build-rel/m27-edge-complete.log,
build-rel/m27-edge-complete.exit, build-rel/playthrough.log and
build-rel/m27-playthrough.exit. No playthrough rerun is needed for release.

## Next

No release commit, push, tag, official packages or publication has been made
in this preparation session. Obtain explicit authorization for commit/push
and tag creation under AGENTS.md, then package Windows and signed Android
from the same clean commit, push the tag and run Package macOS. Existing
Android SDL2 and external credentials paths were checked for presence only.
Validate the extracted Windows package, inspect all platform assets and
record SHA-256 values before publication. The exact release package human
play-test remains pending; the milestone 27 Windows play-test was accepted,
but no physical Android or macOS play-test was performed.

Issues #20 and #21 await feedback on 1.11.0. No Quick or palette work is
approved. No psmodern-re changes were needed. The private citation checker
still has the previously recorded 13 entries in three unchanged files.
