# PSModern - Project History

One short entry per completed milestone. Details are in each condensed plan
and in Git.

## Milestone 1 - Foundation (2026-11-04 to 2026-11-08)

Phantasy Star runs from the player's ROM on a virtual Master System, in
both versions, with picture, sound, controls and saves. Twelve recordings
match a patched MesenCE reference on every frame. An independent review
led to fixes and to six maintainer decisions. The maintainer accepted the
milestone after playing the US version.
[Plan](milestone-1-plan.md). Last implementation commit: `4585634`; closed
by `408077f`.

## Milestone 2 - Verification (2026-11-09)

Controller polling is the first C++ replacement, with the same controls and
timing as the original. Per-call and frame comparisons pass all twelve
checkpoints; all 93,555 observed calls run in C++. Speed meets the limit,
independent Tier A reviews passed, and the maintainer's US play-test passed.
The Brazilian recordings pass automatically. The maintainer accepted the
milestone after playing the US version.
[Plan](milestone-2-plan.md). Last implementation commit: `70c3454`; closed
by `f6d0fc7`.

## Milestone 3 - Study base (2026-11-09)

A private, data-free disassembly rebuilds the player's ROM exactly, with a
catalog of routines and RAM fields that every public citation is checked
against. The encounter checks, the experience award and the sound driver
are found and explained in three new chapters. The design was corrected
from the study and the roadmap written. The maintainer accepted the
milestone after reading the chapters and the roadmap.
[Plan](milestone-3-plan.md). Last implementation commit: `24410ee`; closed
by `1d4c6a1`.

## Milestone 4 - First win (2026-11-10 to 2026-11-11)

The random-number routine, the random-encounter checks and the experience
award now run in C++, checked call by call against the original, on all
twelve recordings and by state probes over every input. Two options, off by
default, set the encounter rate (0, 50, 100 or 200%) and the experience
gained (100, 200 or 400%); with them off the game is identical to the
original. Speed meets the limit and three independent reviews passed. The
maintainer accepted the milestone on 2026-11-11 after playing the US version
with the launchers and finding everything correct. He chose fixed values for
the options instead of ranges, with encounters 50 and experience 400 as the
Switch-like setting.
[Plan](milestone-4-plan.md). Last implementation commit: `3609f6b`; closed by
`4066cb2`.

## Milestone 5 - Options inside the game (2026-11-11)

Options now open over the current exploration scene with continuous music,
retain encounter and experience/meseta rates beside the unchanged save, and
scale battle meseta with experience. Battle setup and money addition run in
verified C++. Independent reviews and all 107 configured tests passed with
no skips. After approving the functional test and playing the revised native
interface, the maintainer accepted closure and authorized publication.
[Plan](milestone-5-plan.md). Implementation: `d9ae7d7`; closed by `8e010dd`; private study: `8db0a92`.

## Milestone 6 - Fast-forward (2026-11-11)

Tab or the right shoulder toggles whole-game 1x/2x/4x speed, with a small
indicator and unchanged emulated timing. The initial delivery muted music and
effects while accelerated, following maintainer feedback. Independent reviews and the final 109-test suite
passed without skips. The maintainer played the revised build, approved it,
and authorized closure and publication. [Plan](milestone-6-plan.md).
Implementation and closure: `106ea66`.

The normal-tempo audio follow-up was accepted later on 2026-11-11. A separate
execution of the ROM sound driver keeps music and effects at normal tempo
through acceleration and the return to 1x, without changing gameplay state.
Independent reviews and all 111 configured tests passed without skips; the
maintainer reported that the isolated play-test worked perfectly.

## Release 0.1.0 - Start screen and first public release (2026-11-11)

Double-clicking `psmodern.exe` now opens the Windows Open dialog once, then
a start screen in the original window style that remembers the US and
Brazilian ROMs, opens the saves folder and starts the game in the same
window. The program became a GUI-subsystem executable with UTF-8 command-line
paths, and `tools/package-release.ps1` builds the Windows zip from a clean
export of the commit. An independent review's fixes were applied, and all 116
configured tests passed without skips. The maintainer play-tested the release
zip, found everything correct and authorized publication as GitHub release
v0.1.0. [Plan](release-0.1.0-plan.md).

## Milestone 7 - Dungeons and the automap (2026-11-11 to 2026-11-12)

Dungeon walking runs in C++ (eleven routines in 53 pieces, three new exit
kinds), checked call by call on fifteen recordings, three of them new, and
by state probes. An optional automap, opened with M or controller X, shows
the explored part of the current floor and is kept with each saved game;
tracking changes nothing in the game. Independent reviews passed and all
155 tests passed without skips. The maintainer played the US build, found
everything right and accepted it on 2026-11-12, confirming the map's rules.
[Plan](milestone-7-plan.md). Plan: `39f14a3`; implementation: `674c4fa`;
closed by `391f1f1`.

## Release 0.2.0 - The automap released (2026-11-12)

The second public Windows release carries milestone 7: dungeon walking in
C++ and the optional automap, off by default. The release notes gained the
map's key and option. All 155 tests passed without skips, and the published
zip is the package the maintainer play-tested. Published as GitHub release
v0.2.0. Prepared by `222fa76`.

## Milestone 8 - Full controller support (2026-11-13)

Every key and controller button can be changed on an in-game Controls
screen, reached from the start screen and from a new CONTROLS row of the
Options window, and kept in `controls.txt`; the triggers can be set like
buttons, and with no file the game plays exactly as release 0.2.0. Encounters
gained a 25% choice, now recommended with experience 400, and the automap
names each floor. An independent review's fixes were applied and all 159
tests passed without skips. The maintainer played the US build, found
everything right and accepted it on 2026-11-13. [Plan](milestone-8-plan.md).
Implementation: `a645dcd`; closed by `0b34074`.

## Release 0.3.0 - Changeable controls released (2026-11-13)

The third public Windows release carries milestone 8: the Controls screen
and `controls.txt`, triggers and controller shortcuts, encounters at 25%
and the automap's floor label. The player's README and the start screen
picture follow. All 159 tests passed without skips. The maintainer asked
to publish without a release play-test, having played the milestone 8
build. Published as GitHub release v0.3.0. Prepared by `488a43f`.

## Milestone 9 - Text and language selection (2026-11-13)

Text runs in C++ with both cartridges' timing, and English/Portuguese can
change during exploration without restarting. Localized host screens use
one PLAY entry and shared saves, options and automap; one-time legacy import
preserves both originals. Independent Tier A reviews approved the work;
178 tests passed without skips, and the ROM-free CI configuration passed.
The maintainer completed the isolated play-test and reported everything
correct on 2026-11-13. [Plan](milestone-9-plan.md). Implementation and
acceptance: `778aebf`; private text annotations: `1b98bc5` in `psmodern-re`.

## Release 0.4.0 - Language selection and shared saves (2026-11-13)

The Windows release carries milestone 9 and saves Options automatically on
exit. All 178 tests passed without skips. At the maintainer's request the
exact release zip was published without a manual release play-test. Published
as GitHub release v0.4.0 from `98d6a8f`.

## Milestone 10 - Widescreen on the world map, in towns and in the spaceship flight (2026-11-14)

An Options row, off by default, shows the world map, the towns and the
spaceship flight at 344 x 192 (16:9): the original 256 pixels in the centre
and 44 more per side drawn from the map with the cartridge's own tiles. It is
a read-only presentation layer (`WideView`, `MapScreens`) beside the original
picture; the machine is equal with it on or off, and settings gained format 3.
Independent reviews of the plan, the implementation and the spaceship addition
approved the work, and the complete suite passed 206 of 206 with no skips. The
maintainer play-tested the world map, towns, transfers, fades, battles and the
window, then the flight, and accepted it on 2026-11-14; vehicles were not
play-tested because no save reaches one. [Plan](milestone-10-plan.md).
Implementation: `581b4f3`; closed by `6101dd9`.

## Release 0.5.0 - Widescreen (2026-11-14)

The Windows release carries milestone 10: the widescreen option for the world
map, towns and spaceship flight. All 206 tests passed without skips and CI was
green. At the maintainer's request the exact release zip was published without
a manual release play-test. Published as GitHub release v0.5.0 from `e45597a`.

## Milestone 11 - World map and towns in C++ (2026-11-15)

Walking on the world map and in towns runs in C++ in both versions: the
picture's update, steps and camera, sprites and objects, the ground (vehicles
and ice), entrances, transfers, map loading and the road, as 153 short pieces
checked against the original on every call. The mechanism was unchanged; the
stretches with interrupts off, the frame wait where Options opens, the long
block copies, the palette fades and the spaceship scene stay on the Z80. Three
new US recordings (road, vehicles, ice) match the reference emulator on every
frame and exposed a widescreen defect, a broken-ice trail lost at a screen
change, now fixed. An independent implementation review approved the work with
no required changes, and the complete suite passed 237 of 237 with no skips.
The maintainer play-tested it in one US session, on foot, in the Land Rover,
the hovercraft and the Ice Digger, on the road and in a cave, noticed
nothing different from the original and accepted it on 2026-11-15.
[Plan](milestone-11-plan.md).
Implementation: `78254af`; closed by `f5cc348`; private annotations: `dd72681` in `psmodern-re`.

## Release 0.6.0 - World map and towns (2026-11-15)

The Windows release carries milestone 11: the world map and towns on C++ code, with no change to how the game looks or plays, and the widescreen broken-ice fix. At the maintainer's request the complete suite was not rerun for the release (it had passed 237 of 237 at milestone 11, and 0.6.0 changes only the version text); the build was warning-free and the 123 fast tests passed. The exact zip was published without a manual release play-test. Published as GitHub release v0.6.0 from `2b6fef6`.

## Milestone 12 - Menus and windows, then the new interface (2026-11-15)

The game's menus and windows run in C++ in both versions: windows, the cursor
and every choice, the field menu with its commands and chests, the hospital,
the church, the shops and the palette fades, as 323 short pieces checked
against the original on every call. The mechanism was unchanged; the interrupt
switches, the save copy, the points the program watches, the dispatchers and
frame waits stay on the Z80, and what items and spells do, the battle commands,
name entry and the title menus wait for milestone 13. Two new US recordings
(field menu; hospital, church and shops) match the reference emulator on every
frame. The Options screen was redone as three windows in the game's own style,
with Language as a live row; Controls and the start screen follow. An
independent implementation review approved the work with required changes (the
field menu's code rewritten into one function per command, the documentation of
what stays native), all applied, and the complete suite passed 266 of
266 with no skips. The maintainer play-tested the kit build in one US
session, noticed nothing different from the original, accepted the milestone on
2026-11-15 and decided that the play-test need not be repeated after the
review's fixes. [Plan](milestone-12-plan.md).
Implementation: `eacc0d2`; closed by `467e589`; private annotations: `1c5579b` in `psmodern-re`.

## Milestone 13 - The remaining game routines (2026-11-16)

Battles, items, spells, dungeon graphics, sound, story scenes and saved-game
menus now run in C++ on both cartridges. All 222,246 frames across 27 recordings
matched the reference. The maintainer played the US dungeon and Pause, the
Brazilian saved-name flow, and the US final battle and credits, and accepted
the milestone on 2026-11-16. The [plan](milestone-13-plan.md) identifies the
accepted build and records the test results.
Implementation: `762a48d`; closed by `a278d54`; private annotations: `c93b373` in `psmodern-re`.

## Milestone 14 - Removing the Z80 (2026-11-16 to 2026-11-19)

The game runs on C++ alone: the program contains no Z80 interpreter, and the
Z80 stays only in the tests as the referee they compare against. Interrupts
are taken in C++ at the exact instruction, so timing and slowdowns are kept.
All 27 recordings match the reference and the original instruction by
instruction; the complete suite passed 389 tests in 23 minutes 36 seconds. The
program is about 15% slower per frame and its executable larger, a cost the
maintainer accepted. He played both cartridges and accepted the milestone on
2026-11-19. [Plan](milestone-14-plan.md).
Implementation: `4aeec95`; design and agent-instruction amendments in the
closing commit `2f9d4e5`.

## Release 1.0.0 - Complete C++ reimplementation (2026-11-19)

The Windows release brings milestones 12, 13 and 14 together: menus and windows
in C++ with the redesigned Options, Controls and start screens, all remaining
game routines (battles, items, spells, dungeon drawing, sound, story scenes,
saves and the ending), and the complete removal of the Z80 interpreter from
`psmodern.exe`. At the maintainer's request the complete suite was not rerun
for the release (it had passed 389 of 389 at milestone 14, and 1.0.0 changes
only the version strings, READMEs and start-screen picture); the build was
warning-free and all 181 fast tests passed. The exact zip was published without
a manual release play-test. Published as GitHub release v1.0.0 from `60d620d`.

## Milestone 15 - Original bug fixes and sound stalls (2026-11-19)

The Windows host preserves queued audio and resumes with game samples after an
underrun. A 30-minute WASAPI session recorded zero underruns and resets. A
prototype also fixed five cartridge defects and passed all 394 tests. After
playing it successfully, the maintainer chose to keep the original game rules
and six-row Options menu. The [plan](milestone-15-plan.md) records each fix,
its verification and the recovery patch. The audio-only revision passed
all 389 tests with zero skips.

## Milestone 16 - Android version (2026-11-21)

The [personal Android build](milestone-16-plan.md) brought the C++ game to ARM
phones with cartridge-style touch controls, system ROM import and saves that
travel between Android and Windows. The maintainer passed the Samsung play-test.
On the final `1.0.0-m16.4` APK, the S24 continued a Windows save with its
explored dungeon map, sustained 1x/2x/4x and resumed the same game from Home.
Independent Tier A reviews approved the port. The Windows suite passed all 390
tests with zero skips. Implementation: `20e317a`; the desktop fast-forward
test fix is `247e218`.

## Release 1.1.0 - Audio recovery and the Android source (2026-11-21)

The Windows release brings milestones 15 and 16 together: sound that recovers
from Windows audio stalls without added silence, and the safer cleanup of a
failed save import (`9736e2c`). The Android version is in the source; no APK
is published. Under the release rule recorded that day, the complete suite was
not rerun: it had passed 390 of 390 on `9736e2c`, and the release changed only
the version, documents and the start-screen picture. The build was
warning-free and all 182 fast tests passed. The exact zip was published
without a manual release play-test. Published as GitHub release v1.1.0 from
`5afed78`.

## Release 1.2.0 - Official Android APK and documentation refresh (2026-11-21)

The release publishes the first official signed Android APK
(`PSModern-1.2.0-android-arm.apk`, ARM64 and ARMv7, `versionCode 10200`)
alongside `PSModern-1.2.0-windows-x64.zip`, plus the rewritten READMEs and
documentation accuracy pass (`b3f59bc`). `android/build.gradle` now syncs
`versionName`/`versionCode` from `CMakeLists.txt`, configures release signing
from external credentials and bundles GPL-3.0, SDL2 and NDK LLVM
`libc++_shared` notices with commit metadata; `tools/package-android-release.ps1`
automates clean `git archive` packaging with `apksigner`, 16 KiB `zipalign`,
`aapt2` and per-ABI Build ID / zero-Z80/oracle verification. Under the release
rule, the complete Windows suite was reused from `9736e2c` (390/390); the
Windows 1.2.0 build was warning-free and all 182 fast tests passed. Both
packages were verified and published without a separate manual release
play-test. Published as GitHub release v1.2.0 from `c292948`.

## Milestone 17 - Japanese FM soundtrack (2026-11-22)

A player who also owns the Japanese cartridge can now hear the
[Japanese release's FM music and effects](milestone-17-plan.md) on Windows
and Android, chosen on a new SOUND row of Options (PSG by default). A private
engine runs the Japanese sound driver, rewritten as 191 C++ pieces checked
against the original on the Z80, and the vendored Nuked-OPLL chip; the game,
its timing and saves are unchanged. Independent reviews approved the plan,
the backend and the Options row. The maintainer passed the play-test on
Windows and the Galaxy S24. The Windows suite passed all 430 tests with zero
skips. Implementation and closure: `061ff49`.

## Release 1.3.0 - Japanese FM soundtrack (2026-11-22)

The release brings milestone 17 to players: with their own Japanese
cartridge added as a sound source, the SOUND row of Options switches between
PSG and the Japanese release's FM music and effects, on Windows and Android.
The READMEs, the release `README.txt` and both README pictures (the start
screen and the seven-row Options) were updated. Under the release rule the
complete suite was reused from milestone 17 (430/430 on the tree committed
as `061ff49`); the 1.3.0 build was warning-free and all 188 fast tests
passed. Both packages were verified (the zip ran with `PATH` limited to
System32 from a non-ASCII folder; the APK passed its signature, alignment,
notice and zero-Z80 checks, with the 1.2.0 signing key) and published
without a separate manual release play-test, the milestone play-test having
covered the same sources. Published as GitHub release v1.3.0 from `8158573`.

## Release 1.3.1 - Fix of the stop at the petrified companion (2026-11-23)

A player reported the game stopping at `01:5538`. Two one-instruction targets
of the interaction code table, `01:5535` and `01:5538`, had had no C++
version since milestone 14, so every release from 1.0.0 to 1.3.0 stopped at
the petrified companion of the first cave, a mandatory point of the story,
and at five other places where an item is used; saves were never affected.
The fix (`1840de2`) registers both and turns the static walk of the registry
into the test `rom_<version>_static_walk`, which fails with exactly those
table entries when the fix is removed; the joins tests also run the six
event routes against the original. The complete suite passed all 432 tests
with zero skips on the fix and was reused under the release rule; the 1.3.1
build was warning-free and all 190 fast tests passed. Both packages were
verified (the zip ran with `PATH` limited to System32 from a non-ASCII
folder; the APK passed its signature, alignment, notice and zero-Z80 checks,
with the 1.3.0 signing key) and matched their checksums after download.
Published without a manual release play-test, and without anyone playing
through the rescue: no recording reaches it yet. Published as GitHub release
v1.3.1 from `68d8a33`; the README start-screen picture was retaken with the
1.3.1 footer after the release.

## Milestone 19 - Playthrough to the ending (2026-11-25)

The tests now [play each cartridge](milestone-19-plan.md) from a new game to
the title after the credits, one route each: 25 US links (673,967 frames) and
27 Brazilian links (685,128 frames), continued from in-game saves with only
strength and money edited, through the rescue of the petrified companion and
both last bosses. 89 shorter recordings reach shops, healing places and rare
branches. No stop was found and no game code changed. Segments reached by no
recording fell from 1,200 to 362 and those reached by US recordings only from
587 to 64. A fourth MesenCE patch fixed a flag difference in the reference.
The independent review approved with eight required changes, all made. The
complete suite passed 438/438 with zero skips; the closure-only `playthrough`
group passed 378 of 378 with no skip in 2,409.73 s. Implementation:
`88aa2cc`; review changes: `d8cc530`; closure: `3b6e970`.

## Release 1.3.2 - Android bars, touch controls and even fast-forward (2026-11-26)

A player on a Retroid Pocket 5 reported three Android problems (issues 6, 7
and 8). The Android window is now fullscreen, so the status and navigation
bars are hidden while the cutout is still kept clear; the touch controls
start hidden with a controller connected, keep their state into the game and
wake only after the controller has been left alone for two seconds
(`0bae9a7`). At 2x and 4x the frame clock now keeps step with the screen
(`44c14e7`, maintainer decision of 2026-11-26): a deadline near the pass time
no longer changes the number of game frames in a picture, and the speed may
differ by up to 0.2%; 1x is unchanged. On a Galaxy S24 Ultra at 60 Hz the
uneven pictures fell from 43 to 51 of 601 to 2 to 5 at 2x and from 74 to 3
at 4x. The clock change had independent reviews of its plan and its
implementation, each approved with required changes, all made. The complete
suite passed 439 of 439 with zero skips on `44c14e7` and was reused under the
release rule; the 1.3.2 build was warning-free and all 193 fast tests passed.
Both packages were verified as for 1.3.1 and matched their checksums after
download. The maintainer played the Android changes on the S24 (the touch
rule with a virtual gamepad); nobody played 2x or 4x on Windows before the
release. Published as GitHub release v1.3.2 from `a090fa9`. Filling the
screen past the whole-step scale (issue 8's black bars) is decided as a third
Widescreen choice and not started.

## Release 1.4.0 - Widescreen FILL and a speed indicator that hides (2026-11-27)

The player who reported issues 6 to 8 asked for two more changes. The
WIDESCREEN row gains a third choice, FILL (TOTAL in Portuguese), which scales
the 344x192 picture by a fraction up to the edge of the screen with light
smoothing (1920x1080 shows 1920x1072 instead of ON's 1720x960); on Android it
uses the whole safe area while the touch controls are hidden, and a file that
holds FILL is settings format 5, which 1.3.2 refuses with default options.
The speed indicator now shows the new speed for two seconds after each press
and hides, so it no longer covers the enemy's HP (`71840d4`, issues 8 and 9).
The settings part had an independent review, approved with changes, all
made. The complete suite passed 439 of 439 with zero skips on `71840d4` and
was reused; the 1.4.0 build was warning-free and all 193 fast tests passed;
CI passed on Windows and macOS. The maintainer played both changes on a
Galaxy S24, where FILL measured 2580x1440 with the touch controls hidden, and
the indicator on Windows; on Windows FILL was checked by reading Direct3D's
picture back through a resize and a fullscreen toggle. Both packages were verified as for 1.3.2 and matched their
checksums after download. Published as GitHub release v1.4.0 from `c2b4b3c`.

## Milestone 20 - Optional retro interface (2026-11-28)

The Options menu gained an Enhanced interface with proportional lettering, cartridge-paced
windows and additional information for spells, shops, equipment and status.
The maintainer approved the play-test. The final Continue fix preserves the
two instruction rows and shows which save the cursor selects. The corrected
build passed 450 regression tests and 378 playthrough cases on Windows with
both cartridges, plus hosted Windows and macOS CI. Implementation commit
`151d7b8`. [Milestone 20 results](milestone-20-plan.md)

## Milestone 21 - SMS Power! v2.6.1 English retranslations (2026-11-28)

Players can import the upstream source ZIP and choose either English script
on a US or Brazilian cartridge. The Enhanced interface reveals translated
dialogue one letter at a time and credits the translators after the ending.
The maintainer approved the Windows and Galaxy S24 play-test, including the
Windows 4x retest. The final build passed 459 regression tests, 378 playthrough
cases and hosted Windows and macOS CI. Implementation commit `54b5e77`.
[Milestone 21 results](milestone-21-plan.md)

## Release 1.5.0 - Enhanced interface, English retranslations and macOS (2026-11-29)

The release packages the experimental Enhanced interface and both importable
SMS Power! v2.6.1 scripts. It ships Windows x64, a signed Android APK, and the
first universal macOS download. The strict regression run passed 458 of 459
tests with zero skips. The known intermittent MesenCE `reference_driver`
failure passed in isolation on the same build. All three download checksums
matched, and the macOS executable reported 1.5.0 on both architectures. The
release was built from `2aeab55`.
[GitHub release](https://github.com/carbiecarbie/psmodern/releases/tag/v1.5.0)

## Release 1.5.1 - SMS Power! installation from the launcher (2026-11-29)

The launcher can download and install the verified v2.6.1 source ZIP. When
a player selects a ROM patch package, the manual importer directs them to
**Source code (zip)**. The maintainer accepted the Windows installer.
The release ships Windows x64, a signed Android APK (ARM64 and ARMv7) and
a universal macOS ZIP. All three published downloads matched their SHA-256
checksums. [GitHub release](https://github.com/carbiecarbie/psmodern/releases/tag/v1.5.1)

## Milestone 22 - Optional CRT display (2026-12-01)

One switch gives the game and launcher the picture of a colour TV tube.
The maintainer approved the Palma and Medusa motion preview and delegated
the playable assessment. The Windows renderer matched the source frames from
both scenes. The Android emulator confirmed touch operation and persistence
after relaunch. The strict Windows suite passed 460/460 and the campaign
group passed 378/378 with zero skips. Implementation commit `a9fd7db`.
[Milestone 22 results](milestone-22-plan.md)

## Release 1.6.0 - CRT TV (2026-12-01)

The optional CRT display shipped on Windows x64, Android ARM64 and ARMv7,
and universal macOS. The release build passed 205 fast tests. The previous
complete run of 460 tests covers the same game code. Windows and macOS CI
passed, and all three downloaded packages matched their local SHA-256.
Release tag `v1.6.0` points to `9814286`.
[GitHub release](https://github.com/carbiecarbie/psmodern/releases/tag/v1.6.0)

## Release 1.6.1 - RecompLauncher setup (2026-12-05)

The Windows x64 and universal macOS ZIPs ship `recomplauncher.json`, which
lets RecompLauncher start PSModern with the player's US Rev-A or Brazilian
cartridge. No game code changed. The strict complete suite passed 460/460
with zero skips on the release commit. Windows and macOS CI passed, the
maintainer's play-test of the exact packages passed, and all three
downloaded packages matched their local SHA-256.
Release tag `v1.6.1` points to `1def906`.
[GitHub release](https://github.com/carbiecarbie/psmodern/releases/tag/v1.6.1)

## Milestone 23 - SMS Power! v2.6.1 scripts in five more languages (2026-12-05 to 2026-12-06)

The imported v2.6.1 ZIP now also gives French, French with added lore,
Brazilian Portuguese, Spanish, Catalan and German scripts on either
cartridge, in a second pack beside the English one, with seventeen new
letters, a scrolling Language list, the Enhanced interface's own text in
each language and credits per script. A save into an unused slot no longer
leaves the Enhanced windows on the screen, a defect release 1.6.1 has. Codex
`gpt-6.2-astra` reviewed the implementation in three rounds, all findings
fixed. The suite passed 480/480 and the playthrough group 378/378 with no
skip; Windows and macOS CI passed. The maintainer accepted it after a
reduced play-test on the Galaxy S24 and waived the Windows items.
Plan: `7bc14bd`; implementation: `f3933a5`; save fix: `8c72d50`; closed by
`4e941f8`. [Milestone 23 results](milestone-23-plan.md)

## Release 1.7.0 - SMS Power! scripts in five more languages (2026-12-06)

The release ships milestone 23: the French, French with added lore,
Brazilian Portuguese, Spanish, Catalan and German SMS Power! scripts, and
the fix for the Enhanced windows left on the screen after the first save
into an unused slot. It ships on Windows x64, Android ARM64 and ARMv7
(signed APK, `versionCode 10700`) and universal macOS. A credits constant
was renamed so that the Android package's symbol check passes; the complete
suite then passed 480/480 with no skip on the release commit. Windows and
macOS CI passed, and all three downloaded packages matched their local
SHA-256. No play-test of the exact packages was held: the maintainer's
reduced play-test used a test APK of the milestone build, and he authorized
publication on 2026-12-06. Release tag `v1.7.0` points to `09bd44b`.
[GitHub release](https://github.com/carbiecarbie/psmodern/releases/tag/v1.7.0)

## Issue 15 - Widescreen on 16:10 screens (2026-12-07)

A player asked for a 16:10 widescreen, an HD upscaling filter and texture
packs. The maintainer chose the first and postponed the rest, because the
Options page is already crowded. With no new option, ON and FILL on Windows
and macOS now show the middle 320 to 344 of the 344 columns, as many as fit
at the largest whole-number scale for 320: 1920x1200 shows 320 columns at 6x
(1920x1152) where it showed 1720x960, and 1080p, 1440p and 4K outputs are
unchanged pixel for pixel; 1366x768 now shows 340 columns at 4x. Android
keeps all 344. GPT-6.2 Sol (high) wrote it from a brief and the orchestrator
added the fix that returns a narrower wide window to OFF at the right scale.
The complete suite passed 480/480 with no skip on the final build, frames
rendered through the presentation code matched the old ones at 1080p and
1440p, and the Android project compiled for both ABIs. The maintainer
played it on Windows, found the difference subtle on his 16:9 monitor, ran
the 1366x768 case and approved all three decisions; his notes file was left
empty. Implementation: `7413dcb`; released as 1.8.0 (below).

## Release 1.8.0 - Widescreen on 16:10 screens (2026-12-07)

The release ships the issue 15 change on Windows x64, Android ARM64 and
ARMv7 (signed APK, `versionCode 10800`) and universal macOS; Android behaves
as in 1.7.0. The version commit `75d9b97` changed only the version and its
tests, so the complete suite of `7413dcb` (480/480, no skip) was reused and
the fast tests passed 208/208 on the release commit. Windows and macOS CI
passed on it, the Windows zip ran with `PATH` limited to System32, and all
three downloaded packages matched their local SHA-256. The macOS workflow
needed three runs: two were cancelled after 15 minutes without a runner,
the third succeeded. No play-test of the exact packages was held: the
maintainer played a development build of the same code, and he authorized
the release on 2026-12-07. Release tag `v1.8.0` points to `75d9b97`.
[GitHub release](https://github.com/carbiecarbie/psmodern/releases/tag/v1.8.0)

## Milestone 24 - RPG-style Options and setup (2026-12-08)

Options has four categories and a shared cartridge and SMS Power! language
picker. Setup, the launcher and the translation installer use the same
RPG-style windows. The maintainer accepted the Windows play-test and asked
for the first-run styling before closure. The final Windows build passed
480 normal tests and 378 playthrough checks. The Android debug APK built
for both ARM ABIs. Closing commit: **Close milestone 24 with RPG-style
Options and setup**. [Milestone 24 results](milestone-24-plan.md)

## Release 1.9.0 - RPG-style Options and setup (2026-12-08)

The release ships milestone 24 on Windows x64, Android ARM64 and ARMv7
(signed APK, `versionCode 10900`), and universal macOS. All 208 fast tests
passed at `249fbff`, and Windows and macOS CI passed. The Windows ZIP was
checked with an isolated profile and both cartridges. The APK uses the
official 1.8.0 signer. The Mac package passed signature, version, and
architecture checks. All three published files matched their local SHA-256.
[GitHub release](https://github.com/carbiecarbie/psmodern/releases/tag/v1.9.0)

## Milestone 25 - Original Japanese text on US Rev-A (2026-12-08)

Japanese is a cartridge-language choice on US Rev-A. PSModern reads its
game text and glyphs from the player's Japanese dump, enables Enhanced
windows and shares saves with the other languages. FM has its own setting.
The final build passed 485 normal checks and 378 playthrough checks. The
maintainer accepted the Windows play-test and waived Android device testing.
Closing commit: **Close milestone 25 with original Japanese text**.
[Milestone 25 results](milestone-25-plan.md)

## Release 1.10.0 - Original Japanese text on US Rev-A (2026-12-08)

Release tag `v1.10.0` points to `52895f3`. It ships Windows x64, Android
ARM64 and ARMv7 (signed APK, `versionCode 11000`), and universal macOS.
The 208 fast tests and Windows and macOS CI passed on the tag commit. The
exact Windows ZIP passed an isolated setup and launch check. The APK uses
the official 1.9.0 signer, and device testing was waived by the maintainer.
All three downloaded files matched their local SHA-256 values.
[GitHub release](https://github.com/carbiecarbie/psmodern/releases/tag/v1.10.0)

## Release 1.10.1 - Enhanced window-lifecycle and chest-menu fixes (2026-12-08)

Release tag `v1.10.1` points to `137c68e`. It is a bug-fix release for
[Issue #16](https://github.com/carbiecarbie/psmodern/issues/16) shipping
Windows x64, Android ARM64 and ARMv7 (signed APK, `versionCode 11001`), and
universal macOS. It fixes stuck Enhanced dialogue and menu boxes across scene
transitions, defeat/Continue, battle exits, and redraws, as well as
overlapping spell and item-drop menus on `TRAP`/`TELE` chests. The 208 fast
tests (reusing the 485/485 complete run on `44ab800`) and Windows and macOS
CI passed on the tag commit. The exact Windows ZIP passed `--version` and
isolated startup smoke checks from an accented path, the APK uses the official
signer, and the macOS package passed signature, architecture, and version
checks. All three downloaded files matched their local SHA-256 values.
[GitHub release](https://github.com/carbiecarbie/psmodern/releases/tag/v1.10.1)

## Release 1.10.2 - Enhanced window fixes from the lifecycle audit (2026-12-10)

Release tag `v1.10.2` points to `e372dda`. It is a bug-fix release for the
optional Enhanced interface shipping Windows x64, Android ARM64 and ARMv7
(signed APK, `versionCode 11002`), and universal macOS. It fixes the equipment
sheet hidden behind the item list, the cursor and the covered money window
under the hospital and church price question, the cursor under the chest-spell
question, the battle layout kept after leaving and re-entering a dungeon, and
joined words in US dialogue. The 208 fast tests (reusing the 485/485 complete
run on the code of `c4d2f6f`) and Windows and macOS CI passed on the tag
commit. The exact Windows ZIP passed `--version` and isolated startup smoke
checks from an accented path, the APK uses the official signer, and the macOS
package came from the Package macOS workflow, which tests the extracted
package. All three downloaded files matched their local SHA-256 values. No
maintainer play-test of the exact packages was held; the maintainer asked for
the release directly.
[GitHub release](https://github.com/carbiecarbie/psmodern/releases/tag/v1.10.2)

## Milestone 26 - Battle rewards and save times (2026-12-20)

Adapted two contributions from [neohyuga](https://github.com/neohyuga/psmodern).
Battle meseta can follow EXP or use its own rate. Enhanced displays each
slot's last save time without changing the cartridge save. The maintainer
accepted the Windows play-test. All 485 normal and 378 playthrough checks passed.
Closing commit: **Close milestone 26 with battle reward rates and save times**.
[Milestone 26 results](milestone-26-plan.md)

## Release 1.11.0 - Battle rewards and save times (2026-12-20)

Tag `v1.11.0` points to `c993439`. This release ships milestone 26 on
Windows x64, Android ARM64 and ARMv7 (signed APK, `versionCode 11100`)
and universal macOS. The 208 fast tests passed on the release commit.
The full 485 tests and 378 playthrough tests passed on the same game code
at milestone closure. Windows and macOS CI passed. Startup checks on the
extracted Windows ZIP covered setup and both cartridges. The Android signer
matched 1.10.2. Both macOS slices passed the extracted package checks.
All three public downloads matched the local SHA-256 hashes.
[GitHub release](https://github.com/carbiecarbie/psmodern/releases/tag/v1.11.0)

## Milestone 27 - Radar automap (2026-12-20)

Radar shows the explored floor on request or beside the dungeon in
widescreen. The Windows play-test led to a change in corridor outlines
so unexplored edges no longer look like dead ends. The maintainer accepted
the correction. All 485 normal and 378 playthrough tests passed.
Closing commit: **Close milestone 27 with the Radar automap and live dungeon panel**.
[Milestone 27 results](milestone-27-plan.md)
