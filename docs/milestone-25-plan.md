# Milestone 25 plan - Original Japanese text on US Rev-A

**Status: completed and accepted, Tier B, 2026-12-08.** The implementation
and acceptance are recorded together in **Close milestone 25 with original
Japanese text**.

## Goal

Play PSModern's US Rev-A game with the original Japanese cartridge text.
The player supplies the US Rev-A and original Japanese dumps. The US
cartridge owns the simulation, timings, assets and save compatibility.
The Japanese cartridge supplies the game text and kana glyphs at run time
and remains the optional FM sound source. The US save-name editor keeps
its Latin keyboard and tile format.

## Delivered

- Use the existing Japanese ROM registration through **Add ROM**. Add a
  Japanese choice to the **Cartridge** page in the shared language picker
  and explain which dumps it needs. App menus and dialogs use English when
  the Japanese game text is active.
- Read the original Japanese dialogue, names and menu strings from the
  identified dump. Match US events to their Japanese equivalents, including
  numeric and name substitutions, opening and ending, and menu prompts.
  Decode the Japanese font from the player's cartridge for Enhanced.
  Authored Enhanced help and short labels have their own Japanese text.
- Apply the choice using the existing guarded language change path. Switch
  to US Rev-A first when the current cartridge is Brazilian and both
  images are registered. Use the distinct `ja` preference and keep existing
  preferences and save layouts compatible. A missing required dump falls
  back to the native game while preserving the saved preference.

## Acceptance and validation

The maintainer accepted the Windows play-test and waived the Android device
play-test for closure. The signed Android play-test package was verified for
ARM64 and ARMv7.

The final Windows production build passed all 485 normal checks after the
opening observer unit-test expectation was updated and the fast group was
rerun. The 378 playthrough checks passed across both cartridges. No local
checks were skipped. Japanese tests exercised the original data and font,
missing ROM fallback, opening, live switching from the Brazilian cartridge
and back, independent FM playback, and the ending from a recorded US
checkpoint. The fit sweep found no remaining Japanese layout issues.
