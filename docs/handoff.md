# Session handoff

Last updated: 2026-12-06

[PSModern 1.6.1](https://github.com/carbiecarbie/psmodern/releases/tag/v1.6.1)
is the latest published release, tagged at `1def906`. RecompLauncher
catalog approval is tracked separately.

## Milestone 23 is closed and accepted

The maintainer accepted [milestone 23](milestone-23-plan.md) on 2026-12-06
after a reduced play-test on the Galaxy S24 with a test APK of the final
build: the Language list by touch, a language switch through Options, a
save into an unused slot and a battle, all fine. He waived the guide's
Windows items to publish the save window fix sooner; they rest on tests and
agent-rendered frames.

The branch `milestone-23` (worktree `../m23-wt`, with its own `build-rel`)
holds `f3933a5` (implementation), `8c72d50` (save window fix) and the
closure commit, and is about to be merged into `main` by fast-forward.

Evidence stays outside the repository: `../m23-evidence/` (briefs, reports,
the three review reports, fit sweep frames, final packages and the save
window diagnosis) and `../m23-playtest/` (the kit and `anotacoes.md`).

## Next step

Release 1.7.0, authorized by the maintainer on 2026-12-06 ("Pode fazer a
publicação"): the version commit, packages for Windows, Android and macOS,
the tag, the GitHub release, then a commit recording the release.

## Open points for later

- The roadmap candidates: a native-speaker review of the French, Spanish,
  Catalan and German in-play text, and the three Enhanced-interface
  oddities release 1.6.1 already had.
- `docs/design.md` goals still say "English and Portuguese to begin with",
  and the root `AGENTS.md` "No new art" line does not cite the letters
  approved on 2026-12-05. Both edits need the maintainer's approval.
