# Milestone 24 plan - RPG-style Options and languages

**Status: completed and accepted, Tier B, 2026-12-08.** Implementation and
acceptance are recorded together by **Close milestone 24 with RPG-style
Options and setup**, based on `fb298c25be3d4a72f6d2f415ab45fdf01122259c`.

## Goal

Use the approved RPG Window concept for the application's options. Make the
meaning, availability and application of a setting clear at the point of use.

## Delivered

- Replace the flat list with Language and translations, Picture and sound,
  Gameplay, and Controls. Use stepped violet frames, a gold cursor, and the
  project's proportional bitmap font within the 256 by 192 host overlay.
- Group encounters, rewards, automap and game windows under Gameplay. Group
  widescreen, the CRT filter and sound under Picture and sound. Confirm the
  page to save its settings. Back discards the page draft and restores the
  category focus. Explain a locked game interface or unavailable FM in place.
- Share a language picker between the start screen and Options. Show cartridge
  and SMS Power! sources, full variant names, the text and host-screen
  languages, and the Enhanced interface requirement. Browsing does not write
  the preference. Confirm the draft explicitly. The start screen opens the
  existing download/import flow from the SMS Power! page.
- Apply the same frame, font and selection style to the launcher, first-run
  setup and SMS Power! installer. Setup lists the two playable cartridges
  and opens the system file picker. Cancelling returns to setup. Importing
  a playable ROM opens the launcher with focus on Play.
- Retain the settings file formats, save scopes, frame-driver application
  points, and remapping screen. On a multi-file save, preserve successfully
  written values and keep failed settings available for retry.

## Acceptance and validation

The maintainer accepted the Windows play-test in chat and requested the
first-run styling as the final change. The isolated play-test profile
contains a shared save and the installed SMS Power! pack. A separate clean
profile verified that the Windows file picker returns to setup on cancel,
remembers a valid Brazilian ROM and opens the Portuguese launcher with
focus on Play. English and Portuguese renders were inspected at the
256-by-192 base resolution.

The final build passed all 480 normal CTest checks and all 378 playthrough
checks across both cartridges, with no skips. The language and layout tests
cover both cartridge profiles, all eight scripts, limited or missing packs,
explicit confirmation, cancellation and write failures. The Android debug
APK was built for ARM64 and ARMv7. The final setup was exercised on Windows.
