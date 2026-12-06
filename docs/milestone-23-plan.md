# Milestone 23 plan - SMS Power! v2.6.1 scripts in five more languages

**Tier A. Status: approved plan (2026-12-05), after its independent review;
implementation not started.**
Twenty-third milestone of the [roadmap](roadmap.md); builds on
[milestone 21](milestone-21-plan.md)'s importer, text bindings and progressive
dialogue, and on [milestone 20](milestone-20-plan.md)'s Enhanced interface.

## Goal and scope

A player who imports the official v2.6.1 source ZIP, by file or by the
launcher's download, can also play with six more of its scripts on either
playable cartridge:

| Choice | Upstream folder | Language screen | Options |
| --- | --- | --- | --- |
| French | `fr` | `SMS FRANCAIS` | `SMS FR` |
| French with added lore | `fr-extended` | `SMS FR. ETENDU` | `SMS FR EX` |
| Brazilian Portuguese | `pt-br` | `SMS PORTUGUES` | `SMS PT` |
| Spanish | `es` | `SMS ESPANOL` | `SMS ES` |
| Catalan | `ca` | `SMS CATALA` | `SMS CA` |
| German | `de` | `SMS DEUTSCH` | `SMS DE` |

Maintainer decisions of 2026-12-05: these six; v2.6.1 now, with v2.7 as a
later, separate update; Latin stays out (it needs ten more letters).

- The archive, its download address, the cartridge bindings, the caller
  returns, the progressive dialogue and the shared saves stay as milestone 21
  left them. All six scripts have the same 459 active records in the same
  order as the English ones, the same 43 menus and the same lists of 65
  items, 4 players and 75 enemies (read from the pinned archive, 2026-12-05).
- Text only. The patch's title screen, town signs, 8x8 fonts, name-entry
  layout and game changes are not used.
- Original mode, recordings and both cartridges' own languages do not change.
- **No third-party text in Git or in a release package.** The repository
  holds structure only: label names, tag names, table shapes and record
  numbers. Committed fixtures use text written for the test. Frames, sheets
  and logs made from the real ZIP go to `../m23-evidence/`, outside the
  repository. The implementation review reads the source diff for copied
  dialogue, because the package checks only look at file kinds.

## Key design decisions

1. **Importer.** Six members per script join the manifest (`script.yaml`,
   `menus.yaml`, `lists.asm`, `articles.asm`, `pronouns.asm`, `plurals.asm`),
   each pinned by size and SHA-256: 36 members and 555,324 bytes, inside the
   existing archive, member and total limits. The 1 MiB bound on parsed data
   becomes a bound per script. All eight scripts are validated before a pack
   is published. An unsupported archive is refused.
   - Each script supplies 459 active records and its own five Continue and
     delete prompts, which today are read from a language file only for `en`.
   - The reader drops an inline comment after a plain value and accepts a
     record that is only its terminator; the German script has one.
   - In dialogue `_` is a blank that does not break the line, as upstream
     defines it; French uses it before punctuation. Wrap hints keep
     upstream's two-digit form and are ignored.
   - Start-up prepares all installed scripts as today. If the Galaxy S24
     shows a noticeable cost, prepare only the selected one, and finish any
     preparation that can fail before saving a choice.
2. **Two packs, availability per script.** The new pack has its own file
   name and layout. The milestone 21 reader is kept: a verified new pack is
   preferred, otherwise a verified old pack serves the two English scripts.
   An import never deletes the old file. Start-up, the launcher and Options
   ask whether the requested script is available, not whether a pack exists.
3. **Grammar as data, one descriptor per language.** Upstream selects
   articles in assembly, which the importer cannot run. The program holds,
   per language, which script tag selects which article form, which list
   marker puts a noun in which class, the pronoun tags and the plural
   suffix. The words are read from the imported members.
   - Forms by classes: French 4 by 6, Portuguese 3 by 6, Spanish 3 by 5,
     Catalan 3 by 8, German 4 cases by 6.
   - Articles are stored reversed and are reversed by character, keeping
     spaces, elision and accents. A declared empty article is valid and is
     told apart from a missing declaration.
   - An article or case tag may precede a player name. French marks its
     four player names and German puts the genitive before them.
   - German names carry optional parts in five bracket kinds. Name windows
     print the `[]` parts. In dialogue, nominative prints `«»`; genitive
     `«»` and `{}`; dative `«»`, `()` and `‹›`; accusative `«»` and `()`;
     an insertion with no case in force prints none. Brackets are parsed
     before the letter check. The English compact and expanded names keep
     their own regression test.
   - The parser stays fail-closed: an unknown tag, marker, bracket, label
     or letter refuses the import with its reason.
4. **The ending sentences.** The cartridge prints each of four ending
   records through two calls, and the resolver cuts them by an English word
   count on the first page only. French extended continues one of them for
   sixteen pages. Each script gets a reviewed cut position per record. The
   first call receives the text before it; the second receives the rest of
   that page and every later page. The trader's refusal and the
   singular-or-plural message stay shared: the cartridge chooses between two
   records that already carry each language's wording.
5. **Seventeen letters join the proportional font** (maintainer approval,
   2026-12-05, mockup `../m23-plan/new-glyphs.png`):
   `è î ï ù û œ Œ ñ ¡ ¿ È Ò ò ß ä ö „`. They cover every visible character
   the six scripts use, and every one is used. Part A adds them to the
   letter check before its real-ZIP acceptance; part B draws them.
6. **Language choice.** `LanguagePreference` gains the six choices.
   `language.txt` writes version 3 only for them; releases that know
   versions 1 and 2 answer version 3 with the native language and a warning
   until the player saves again.
   - The Language screen becomes one scrolling list, seven rows visible,
     with the `MORE ABOVE` and `MORE BELOW` hints of the Controls screen
     (mockup A in `../m23-plan/language-screen.png`): thirteen rows with the
     new pack, seven with the old one, five with none.
   - In Options the values window of the Language row shows seven choices
     with the short labels above and follows the current choice (mockup P1
     in `../m23-plan/options-language.png`). Today's window would be 23
     tile rows high.
7. **One mapping from script to presentation.** Today the program treats
   every imported script as English, prepares "literal or not" pairs and
   turns the Brazilian status labels off whenever a script is active. A
   single table gives, for each choice: the script, the language of the
   text the Enhanced interface shows during play, and the language of the
   configuration screens and launcher. Start-up, the Options prepare, commit
   and close steps, rendering, touch labels and credits all use it.
8. **PSModern's own text** (maintainer decision, 2026-12-05).
   - The Portuguese script uses the existing Portuguese text everywhere.
   - For French, Spanish, Catalan and German the project translates what
     the Enhanced interface shows during play: the spell, item and command
     helps, the equipment and party prompts, and the short labels for
     status, level, currency, equipped items and spell cost. Abbreviations
     follow the terms each script's own menus use.
   - Options, Controls, Language, the automap, the launcher, touch labels
     and diagnostics stay English for those four.
   - No native speaker has reviewed these translations. Both READMEs say so
     and invite corrections.
9. **Credits.** The card after the SEGA ending and the launcher's
   translation information name each script's translators by their upstream
   roles. The launcher's block has room for six lines today, so its layout
   is part of the work.
10. **Design amendment.** [Design](design.md) section 2 records the font's
    new letters and section 5.5 names the eight scripts. Approving this
    plan approves those edits.

## Implementation parts

- **A - Importer and grammar, before any interface.** Manifest, both pack
  readers, reader fixes, descriptors, brackets, ending cuts, letter check.
- **B - Letters.** The seventeen glyphs.
- **C - Choice and host text.** The presentation mapping, preference and
  file version, both layouts, in-play text in four languages, credits.
- **D - Fit, documents and acceptance.** The fit sweep, which needs B and
  C; design, both READMEs and the player guide; package checks on Windows,
  macOS and Android.

One writer per checkout. B and C start once A fixes the parser's interface.

## Risks

- **Grammar errors nobody on the project can hear.** The maintainer reads
  Portuguese. The defence is the independent table below, not a reading of
  the program's own output.
- **German.** If part A cannot prove cases and brackets, stop and report;
  the maintainer may move German to a later milestone.
- **Text that does not fit.** If the sweep finds an overflow, bring the
  rendered frame to the maintainer instead of resizing a window silently.
- **Page counts differ by script.** French has 329 page breaks against 177
  in the edited English script. Press-count tests take their expected
  counts from each script.

## Verification and acceptance

- **Independent Tier A reviews:** this plan (done, 2026-12-05) and the
  implementation.
- **Grammar, independent of the code under test.** For every language a
  second agent transcribes the expected article for each form and class
  from the pinned members, and the German bracket cases, without seeing the
  descriptor. Tests give every cell its own made-up word and compare, using
  marked made-up nouns, all four players and the numbers 0, 1 and 2.
  Unused cells, such as Catalan's possessive row, are tested the same way.
- **Ending cuts.** For each script and record, both real caller operands
  are resolved, the boundary is compared with the reviewed position, and
  the two outputs must reproduce the record's text, page breaks and order
  exactly once, with the right ending on each call.
- **In CI, without ROM or ZIP:** the above on fixtures; each refusal;
  inline comments and the empty record; the non-breaking blank at a
  punctuation boundary; `language.txt` versions 1 to 3; both list layouts
  at their first, middle and last choices with Save and Cancel reachable.
- **Local, with the real ZIP and both ROMs:** eight scripts import with
  459 records and five prompts each; pack cases old only, new only, both,
  damaged new with valid old, and neither, each with its warning, effective
  languages and unchanged preference bytes; a switch between two
  non-English scripts and back to cartridge text; milestone 21's session
  tests for each script on US and BR, cutting at whole letters. The test
  program refuses an unknown script name, and a check proves that all eight
  variants were registered for both ROMs.
- **Fit sweep, after B and C:** composed rows at their real positions
  (spell with cost, shop name with price, status label with its largest
  value, prompt with member name), dialogue in the field and battle layouts
  with the continuation mark, the opening caption and both credit surfaces.
- **Suites:** the complete Windows suite with zero skips and, once at
  closure, the playthrough group. Hosted Windows and macOS CI.
- **Agent-rendered frames** of the opening, a shop, a battle and the
  status window in each script, kept in `../m23-evidence/`.
- **Maintainer play-test, one session, Windows and Galaxy S24**, for what
  the above cannot settle: updating an installation that has the English
  pack, by download and by file; both language lists by controller and by
  touch; the opening, a shop, a battle and a save in the Portuguese script;
  and a short look at one other script for the new letters on real screens.
