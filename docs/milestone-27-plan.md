# Milestone 27 plan - Radar automap

**Status: completed and accepted, Tier A, 2026-12-20.** Implementation
and acceptance are recorded together in **Close milestone 27 with the Radar automap and live dungeon panel**.

## Scope and decisions

The maintainer chose Radar with ten colored symbols. Gameplay keeps
one Automap setting. Off remains the default. Button and Side both open
the full map through the existing Map action, with music playing while
the game waits. Side also follows the party without pausing during free
exploration. The 256x192 dungeon moves left and the map takes the
remaining 64 to 88 columns. Without room the button still works.

The full grid uses 8x8 icons. The panel uses 5x5 or 4x4 icons, a compass
and a short key that prioritizes stairs. During the Windows play-test
the maintainer found that unexplored edges looked like dead ends.
Only observed walls now close corridors, in all three sizes. The map
still uses the current floor and the existing discovery rules.

Tier A covers compatibility with saved profiles. Old On becomes Button.
Any committed, pending or backup row using Side requires options format 8.
Other settings keep their earliest compatible format. Cartridge saves,
exploration records and save times keep their existing formats.

## Verification and acceptance

- Independent reviews covered the plan and implementation. A replay
  confirmed the panel needed to disappear at the first drop of a fall.
  Regression tests also cover stairs, a fight, the field menu and exit.
- Both ROMs passed the corridor tests. Side and Off agreed on machine
  state, cycles, PSG samples and exploration in recorded play.
- All 84 comparison views matched the approved study except for the
  removed outlines. Display checks included CRT, both wide modes and
  intermediate widths. The Android debug build passed for both ARM
  architectures. No physical Android or macOS test was run for this change.
- The maintainer accepted the corrected map after the Windows play-test.
  The same build passed 485 normal and 378 playthrough tests without skips.
