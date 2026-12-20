# Session handoff

Last updated: 2026-12-20

## Milestone 27 complete

The maintainer accepted [Radar](milestone-27-plan.md) after the Windows
play-test and authorized commit and push to main. Closing commit
**Close milestone 27 with the Radar automap and live dungeon panel** on top of `fc0927b`.
The Tier A plan and implementation reviews are complete. The corrected
map leaves unexplored edges open. The change affects only the drawing.

The Windows kit in ../m27-playtest/ matches build-rel/psmodern.exe
(SHA-256 32fd5714b027609470ed4da205e9ea1c9f26d2ce940690ed295d44ddf7371252).
The three first-slot saves match their exploration and time records.
Play-test feedback came through chat. Evidence is in ../m27-evidence/.
All 84 study views matched except for the approved removal of outlines.
The Android debug build passed for both ARM architectures. No physical
Android or macOS test was run. The private citation checker still flags
13 entries in three unchanged files.

## Verification on the same final build

The UCRT64 background PowerShell runners in ../m27-evidence/ were awaited
with Wait-Process. Both exit files and logs were checked. No skips or failures.

- edge-complete.ps1 ran
  `ctest --test-dir build-rel -LE '^playthrough$' -j 16 --output-on-failure --no-tests=error`.
  Exit 0, 485/485 passed in 252.25 s. See build-rel/m27-edge-complete.log
  and build-rel/m27-edge-complete.exit.
- closure.ps1 ran
  `ctest --test-dir build-rel -L '^playthrough$' -j 16 --output-on-failure --no-tests=error`.
  Exit 0, 378/378 passed in 213.15 s. See build-rel/playthrough.log
  and build-rel/m27-playthrough.exit.

The tested RelWithDebInfo build used -Wl,--strip-debug. The original empty
linker flag was restored. A new build may relink.

## Next

No new milestone or release is authorized. The latest published release
is 1.11.0. If a release is requested, include the format 8 downgrade
warning from [player controls](player-controls.md#saves). Side in any
retained profile row requires format 8. Versions through 1.11.0 reject it.
Issues #20 and #21 await feedback on 1.11.0. No work on Quick or palettes
is approved. No psmodern-re changes were needed.
