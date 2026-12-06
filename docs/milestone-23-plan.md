# Milestone 23 plan - SMS Power! v2.6.1 scripts in five more languages

**Tier A. Status: completed and accepted on 2026-12-06. Plan commit
`7bc14bd`; implementation commit `f3933a5`; save window fix `8c72d50`.**
The maintainer accepted the milestone after a reduced play-test on the
Galaxy S24 and waived the rest of the play-test guide (see Results).

## Scope

A player who imports the official v2.6.1 source ZIP, by file or by the
launcher's download, can play six more of its scripts on either playable
cartridge, besides the two English scripts of
[milestone 21](milestone-21-plan.md): French, French with added lore,
Brazilian Portuguese, Spanish, Catalan and German (maintainer decision,
2026-12-05). v2.7 is a later, separate update; Latin stays out (it needs
ten more letters). Only the patch's text is used. Original mode,
recordings and both cartridges' own languages do not change. No
third-party text is in Git or in a release package.

## Key decisions

- **Pinned archive, second pack.** Six members per script join the
  manifest, each pinned by size and SHA-256 (36 members, 555,324 bytes, in
  the same archive and download address). All eight scripts are validated
  before a pack is published. The new pack,
  `translations/sms-power-v2.6.1-scripts.pack`, sits beside milestone 21's
  `sms-power-v2.6.1.pack`, which is still read and never deleted, so an
  installation with only the old pack keeps the two English scripts.
  Start-up, the launcher and Options ask whether the requested script is
  available, not whether a pack exists.
- **Grammar as data.** Per language the program holds which tag selects
  which article form, which list marker gives a noun its class, the pronoun
  tags and the plural suffix; the words come from the imported members.
  German names carry optional parts in five bracket kinds, printed by case.
  An unknown tag, marker, bracket, label or letter refuses the import. Each
  script has a reviewed cut position for the four ending records the
  cartridge prints through two calls.
- **`language.txt` version 3** is written only for the six new choices,
  with the tokens `sms-fr`, `sms-fr-extended`, `sms-pt-br`, `sms-es`,
  `sms-ca` and `sms-de`; versions 1 and 2 are unchanged. Releases that know
  only versions 1 and 2 answer version 3 with the native language and a
  warning until the player saves again.
- **Eight scripts, eleven choices.** AUTO, ENGLISH, PORTUGUES and the eight
  scripts. The Language screen is one scrolling list with seven rows
  visible and `MORE ABOVE` and `MORE BELOW` hints; in Options the Language
  values window is bounded to seven choices with short labels and follows
  the current one. One table maps each choice to its script, the language
  of the in-play text and the language of the configuration screens.
- **Seventeen letters** join the proportional font: `è î ï ù û œ Œ ñ ¡ ¿ È
  Ò ò ß ä ö „` (maintainer approval, 2026-12-05). They cover every visible
  character the six scripts use.
- **PSModern's own text in six languages.** The Portuguese script uses the
  existing Portuguese text everywhere. For French, Spanish, Catalan and
  German the project translated what the Enhanced interface shows during
  play (helps, prompts and short labels); Options, Controls, Language, the
  automap, the launcher, touch labels and diagnostics stay English for those
  four (maintainer decision, 2026-12-05).
- **Credits per script** after the SEGA ending and on the launcher's
  translation screen, by the translators' upstream roles.
- **Fit sweep as tests.** Composed rows at their real positions, dialogue in
  the field and battle layouts, the opening caption and both credit
  surfaces: `translation_fit_fixture` in CI, `translation_fit_US` and
  `translation_fit_BR` with the real ZIP and ROMs.
- **Battle rows that did not fit** (maintainer decision, 2026-12-06, from
  rendered sheets; [design](design.md) section 5.5): a long enemy name goes
  in a name window at the right edge with the HP window below it; where a
  spell name and its cost do not fit on a row, the battle magic lists show
  names only and the cost goes on the help line; a recipient picker's cost
  takes a second heading line when it does not fit beside the spell name.
  The battle item list keeps the wider page's width until a page-turn redraw
  ends. Against 1.6.1, the shipped frames change only in the `en` Power
  Boost recipient heading and in 38 page-turn redraw frames each of `en` and
  `literal`, where 1.6.1 let a name stick out of the item list.

## Results

- Tests with the real ZIP and both ROMs import all eight scripts with 459
  records and five prompts each, cover every pack case (old only, new only,
  both, damaged new with valid old, neither), and run milestone 21's session
  tests for each script on US and BR. Grammar tests compare every article
  cell and German bracket case with a table transcribed independently from
  the pinned members.
- On the final build the complete suite passed 480 of 480 with no skip and
  the playthrough group 378 of 378. Hosted CI passed on Windows and macOS
  for `f3933a5`. Codex `gpt-6.2-astra` reviewed the implementation
  independently in three rounds; every finding was fixed.
- **Save window fix.** In the play-test, after the first save into an unused
  slot the Enhanced interface kept the slot window and the save dialogue
  drawn over everything. The cartridge leaves that path for the name editor
  (mode 16, `00:1D41`-`00:1D4C`) without closing either window (ROM run),
  and Enhanced cleared them only on those closes; release 1.6.1 has the same
  defect. `8c72d50` resets the Enhanced window state when mode 16 is
  dispatched; the `first_save` scenario of `rom_us_retro_gameplay` and
  `rom_br_retro_gameplay`, at 1x and 4x, fails without it. The fix came
  after the last review round and was checked by the orchestrator, not by
  an independent review.
- **Play-test.** On the Galaxy S24, with a test APK of the final build, the
  maintainer used the Language list by touch (scrolled to the end, saved a
  choice), switched language through Options, saved into an unused slot
  and fought a battle, and reported all of it fine. He waived the rest of
  the nine-item guide to publish the save fix sooner: updating by download
  and by ZIP file on Windows, keyboard and controller on the Language list,
  the opening and shops in Portuguese, the battle layouts from the prepared
  save and the missing-pack warning. Those items are covered by tests and by
  frames the agents rendered and inspected, not by a play-test.
- **Not proven.** The motion of the status, equipment, shop and save
  windows and of the Options and Language screens is not in the fit sweep.
  No native speaker has reviewed the project's own in-play text in French,
  Spanish, Catalan and German. The live download was exercised only in the
  maintainer's phone session, and the system ZIP file dialog on Windows not
  at all.
