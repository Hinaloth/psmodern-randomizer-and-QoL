# Milestone 21 plan - SMS Power! v2.6.1 English retranslations

**Tier A. Status: completed and accepted on 2026-11-28. Implementation commit
`54b5e77`.** The maintainer approved the Windows and Galaxy S24 play-test
after confirming smooth 4x play on Windows.

## Scope and decisions

A player with either supported cartridge can import the official v2.6.1 source
ZIP from the launcher and choose English (SMS Power!) or English (SMS Literal).
The former uses the localized script edited by Frank Cifaldi. The latter uses
the literal script in the shared upstream files. The launcher links to the
[upstream release](https://github.com/maxim-zhao/psrp/releases/tag/v2.6.1).

- The importer reads selected members using the vendored miniz reader. It
  bounds archive size, expansion and parsed records, checks the required
  member hashes and validates both variants before publishing one local pack.
  Players supply the ZIP. The distribution includes the miniz license.
- Each of the 459 active upstream records has a documented binding or reason
  it is unreachable. Both cartridges still use five Continue and delete
  prompts that upstream retired. The maintainer approved using the five
  corresponding translations from the ZIP as separate exceptions.
- Translated dialogue reveals one glyph per emulated frame, including complete
  UTF-8 characters. The page layout stays fixed as the letters appear. A page
  requiring confirmation accepts a fresh press after the last letter has
  reached the screen. The cartridge caller resumes at its original return.
- An SMS choice activates the Enhanced interface and English labels on the
  current cartridge. The saved interface preference and the shared cartridge
  save remain compatible across all languages. If the pack is missing or
  corrupt, the game explains the fallback and remembers the SMS preference.
  Recordings use cartridge text. The translator credits follow the SEGA ending.

## Verification and acceptance

Independent Tier A reviews covered the import limits, text bindings,
persistence, caller returns, packaging and progressive dialogue. Tests with
the real ZIP checked the first glyph, a partial line and the completed line
in both the opening and NPC dialogue for both translations on US and BR.
The original Continue and delete conversations were observed on both ROMs.

The final Windows build passed 459/459 regression tests and 378/378 closure
playthrough cases with zero skips. Hosted Windows and macOS CI passed on the
[implementation commit](https://github.com/carbiecarbie/psmodern/actions/runs/46192773217).
The local no-ROM audit verified 325 required skips. The interactive macOS
file picker and release link still need a manual check on a Mac.

The Galaxy S24 ran the isolated test APK with the imported translation and
three-slot save. On Windows, the play-test launchers now write diagnostics
to a file and exit after starting the game. In Parolit, a 30-second run at
4x recorded four emulated frames per displayed picture and zero audio
underruns. The maintainer confirmed the result in a separate play-test.
