# Milestone 22 plan - Optional CRT display

**Tier B. Status: completed and accepted on 2026-12-01. Implementation commit
`a9fd7db`.** The maintainer approved the side-by-side motion preview and
delegated the final playable assessment and acceptance for this milestone.

## The player's choice

During exploration, **Options → CRT TV → On** switches the picture immediately.
The Portuguese label is **TV DE TUBO**. A new installation starts with it off.
The choice is saved in `crt.txt` for the launcher, both cartridges and every
save slot. A failed save restores the previous choice. Recording uses the
original picture.

One calibrated effect reconstructs the light from each scan line. Bright
parts of the beam are wider, a phosphor grille gives the screen its texture,
and a little light spreads across neighbouring pixels. At playing distance
these effects soften the steps in faces and foliage. They follow the existing
viewport, including the widescreen scenery. Android draws its touch buttons
afterwards. [Player guide](player-controls.md#crt-tv)

## Verification and acceptance

- The playable Windows renderer reproduced the source of all 804 frames in
  the approved comparison, from walking on Palma at 1x through the Brazilian
  Medusa battle with the Enhanced interface at 4x. At the preview's viewport
  size, the selected moving frames differed from the optical reference by
  at most three levels per colour channel out of 255.
- Original dialogue was checked in English and Portuguese. Checks covered
  windowed and fullscreen play, integer and fractional scaling, and switching
  the effect off to recover the previous picture pixel for pixel. On the test
  PC at 3840×2160, 95% of measured game-and-display frames took at most
  6.73 ms on Palma and 7.29 ms in the 4x battle, with VSync off.
- An Android 11 x86_64 emulator ran the APK in portrait and landscape. The
  touch controls stayed pixel-identical in both launcher comparisons. The
  in-game switch worked by touch, the party moved at 4x, and a cold launch
  reproduced the filtered launcher pixel for pixel. Phone performance was
  not measured.
- On Windows the strict complete suite passed 460/460 and the separate
  campaign group passed 378/378 with the US and Brazilian cartridges.
  Both commands exited successfully with zero skips.
