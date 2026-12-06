# Session handoff

Last updated: 2026-12-06

[PSModern 1.6.1](https://github.com/carbiecarbie/psmodern/releases/tag/v1.6.1)
is published, tagged at `1def906`; `main` is at `e028634`. The release's
evidence is in `../release-1.6.1/`. RecompLauncher catalog approval is
tracked separately; the README badge links to the launcher home until the
project has a catalog ID.

## Milestone 23 has an approved plan

The maintainer chose the next milestone on 2026-12-05: the other languages of
the SMS Power! v2.6.1 retranslation. He approved
[milestone-23-plan.md](milestone-23-plan.md) (Tier A) the same day. The plan
and its [roadmap](roadmap.md) entry are in commit `7bc14bd` on `main`.
Nothing else in the repository changed.

Maintainer decisions of 2026-12-05, all recorded in the plan:

- Target v2.6.1 now. v2.7 is unreleased upstream and is a later update.
- Six scripts: French, French extended, Brazilian Portuguese, Spanish,
  Catalan and German. Latin stays out.
- Seventeen new letters for the proportional font (`new-glyphs.png`).
- The Language screen becomes one scrolling list (`language-screen.png`, A).
- In Options, the Language row's values window shows seven short labels and
  follows the current choice (`options-language.png`, P1).
- For French, Spanish, Catalan and German the project translates only the
  text the Enhanced interface shows during play.

The mandatory independent review of the plan is done: Codex `gpt-6.2-astra`,
effort `high`, read-only, verdict "approve with required changes". All ten
required changes are in the plan. The mockups, their sources, the review
brief and the report (`plan-review-astra.md`) are in `../m23-plan/`.

The plan has 200 lines, above the 100 to 150 editorial target for Tier A.

## Next step

Implementation needs the maintainer's explicit start. It begins with part A
(importer and grammar). Real-ZIP evidence goes to `../m23-evidence/`; the
pinned archive is `../m21-translation-study/psrp-v2.6.1.zip`.

## Milestone 24 on branch `randomizer`

Milestone 24 (optional item randomizer, Tier B) is on branch `randomizer`;
see [its plan](milestone-24-plan.md) and
[how it works](how-it-works/randomizer.md). It is off by default and changes
nothing when off: without a seed nothing is patched or hooked.

Done: the core in `src/rando/` (catalog read and checked from each cartridge,
computed dungeon logic plus the maintainer's logic sheet, assumed fill,
spoiler, data-only image patch), the session at the exploration wait (story
events, companions in order, notes naming event items and story gifts,
repeating hints), RANDOMIZER under PLAY on the start screen with the settings
(shuffled shops, money chests, Progressive companions, NPC checks, Cheap key
items, Empty chests, XP as Item), a save folder per seed keeping its placement, `--randomizer` on
`psmodern` and `psmodern_replay`, tests and the how-it-works chapter. A
separate commit fixes Enhanced keeping the slot window and the dialogue after
the save naming screen. Later commits add the Automap's REVEALED value, the
Door keys, Menu cursor and Hover button switches, notes that stay until
dismissed (or 30 seconds), Eppi's elder deciding his chest in a seed, and the
Options pages QUALITY OF LIFE and GRAPHICS
([player controls](player-controls.md#in-game-options)).

Checked on Linux with the US Rev-A and the Brazilian cartridges: the
randomizer tests (20,800 seeds per cartridge, both catalogs agreeing, the
session in Original and Enhanced) and seeded lockstep runs of each
`first-dungeon`. The other failures in that environment need Windows
`%APPDATA%`, the reference start images, or another SDL version, as before
the branch.

The maintainer played a seed to the ending and accepted each switch in play
(2026-12-06). One-time shop slots and kept declined chest items are deferred.
Parked: a generation setting to keep or remove the Baya Malay pit that makes
TRAP necessary, and a replacement for a duplicate Passport.
