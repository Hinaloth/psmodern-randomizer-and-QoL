# Session handoff

Last updated: 2026-12-05

[PSModern 1.6.1](https://github.com/carbiecarbie/psmodern/releases/tag/v1.6.1)
is published, tagged at `1def906`; `main` is at `e028634`. The release's
evidence is in `../release-1.6.1/`. RecompLauncher catalog approval is
tracked separately; the README badge links to the launcher home until the
project has a catalog ID.

## Milestone 23 has an approved plan

The maintainer chose the next milestone on 2026-12-05: the other languages of
the SMS Power! v2.6.1 retranslation. He approved
[milestone-23-plan.md](milestone-23-plan.md) (Tier A) the same day. The plan,
its [roadmap](roadmap.md) entry and this file are uncommitted in the working
tree. Nothing else in the repository changed.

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

## Next steps

1. Commit the three documents, with the maintainer's authorization.
2. Implementation needs the maintainer's explicit start. It begins with
   part A (importer and grammar). Real-ZIP evidence goes to
   `../m23-evidence/`; the pinned archive is
   `../m21-translation-study/psrp-v2.6.1.zip`.
