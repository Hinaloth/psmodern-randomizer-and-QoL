# PSModern - Agent Instructions

PSModern is an open-source, faithful reimplementation of **Phantasy Star**
for the Sega Master System, in C++, running from the player's own ROM.

**The goal is a faithful reimplementation reached by gradual replacement**:
the original ROM ran on a virtual Z80 from the first milestone, and its
routines were rewritten in C++ one at a time, each verified against the
original, until no Z80 code was left (milestone 14). The Z80 survives only in
the tests, as the referee. Original mode must behave, look, sound
and feel like the Master System cartridge - rules, formulas, random draws,
timing, input, interface and text - in both the US Rev-A and the Brazilian
(Tec Toy) versions. The approved design is [docs/design.md](docs/design.md).

The second goal is **understanding**: at the end, the maintainer must know
how the game works inside. A rewritten routine is not finished until its
workings are explained in plain words (see Documentation).

Optional features (adjustable experience and encounters, automap, widescreen
on the world map and in towns, a new interface, language selection,
controller remapping) are opt-in and off by default. They never change
original mode. Any other deviation from the original needs the maintainer's
explicit approval and is documented where it lives.

## Specialized instruction files

This file holds the rules for every task. Not every agent loads the files
below automatically, so read each one whose trigger applies before acting.

| File | Read it before |
| --- | --- |
| `docs/AGENTS.md` | Creating or editing `README.md`, any `AGENTS.md` or anything under `docs/`: design, milestone plans, milestone closure, project status, how-it-works chapters |
| `tools/AGENTS.md` | Running or delegating the complete CTest suite, or rerunning failures |
| `docs/playtests.md` | Preparing a maintainer play-test |

## Source of truth

- Repository: https://github.com/carbiecarbie/psmodern
- Actual Git state, the working tree and current code/tests establish
  implemented behavior. Inspect them before changing interfaces or relying on
  prose.
- `docs/design.md` sets direction; `docs/roadmap.md` orders the milestones;
  the active milestone plan sets scope. Older plans are background, not
  current authority.
- Agents without local access must use a verified commit SHA as their
  baseline and report when it cannot be retrieved; do not invent local state.

## Project memory

- **State:** `docs/project-status.md` (what runs now, architecture, known gaps).
- **Decisions and history:** `docs/design.md`, `docs/roadmap.md`,
  `docs/milestone-N-plan.md`, `docs/original-quirks.md` and
  `docs/project-history.md`.
- **Session handoff:** `docs/handoff.md` (maintainer decision, 2026-11-19).
  Read it before starting and rewrite it before ending a session that changes
  files or takes decisions; keep it short and about the current moment only.
- `CLAUDE.md` is a one-line pointer (`@AGENTS.md`).

## Development principles

- **The original program is the authority.** Unlike most reimplementations,
  PSModern always has the exact original program at hand: the identified ROM
  running on the validated Z80 in the test-side oracle. When a plan, prompt or code is unclear
  about a behavior, run the original and observe it instead of guessing. Ask
  the maintainer only when observation cannot settle a question, or when
  reproducing the behavior would leave the milestone scope. Never invent
  behavior the original does not have.
- **A divergence means the rewrite is wrong.** When the lockstep run shows a
  rewritten routine differing from the original on the oracle, fix the rewrite. The only
  exception is a defect in the virtual hardware itself, and that must be
  shown against an established reference emulator first.
- **Timing is behavior.** Every rewritten routine accounts for the cycles the
  original would have spent, and the lockstep comparison checks them. A
  routine that matches the state but not the cycles is not done.
- **US first, Brazilian checked.** Develop, record and play-test with the US
  ROM. The two ROMs share their code (design 5.5), so a rewritten routine
  serves both and must also pass the Brazilian recordings. Never assume the
  US text: the Brazilian text has its own control codes and timing.
- **Rewrite whole routines.** Replace a routine at its entry point with the
  same inputs, outputs, side effects and cycle cost. Every instruction is
  rendered in C++; cartridge code with no C++ version stops the game, and
  there is no fallback to the Z80. Early rewrites may keep
  the original RAM layout and look "Z80-shaped"; cleaning them up is later,
  separately verified work.
- **Features are layered, never mixed in.** A new feature reads or adjusts
  the behavior of a rewritten routine only when its option is on. With every
  option off, a run must stay identical to the original, and a test proves
  it.
- **No new art.** The [design](docs/design.md#non-goals) authorizes the
  automap's 8x8 icons (2026-11-11) and the optional enhanced interface's
  proportional bitmap font (2026-11-28).
- **No ROM data or original code in this repository.** Never commit a ROM,
  raw data banks, text, graphics, maps or music extracted from one, or any
  disassembly, assembly listing or decompiler output. ROM data is read from
  the player's ROM at run time. C++ is written from understanding, not pasted
  from a listing.
- **The disassembly is private.** The annotated disassembly lives in the
  separate private repository `psmodern-re`
  (`D:\Projetos\Phantasy Star\psmodern-re`; design, section 6). Its names,
  comments and assembly stay there; this repository and its docs cite
  original code only as `bank:address` and describe what it does.
- **Analysis stays outside.** Emulator traces, RAM dumps, REA/Ghidra
  projects and other working material stay outside both repositories, under
  `D:\Projetos\Phantasy Star\`.

## Milestone workflow

Each milestone is classified in its plan as Tier A or Tier B. Acceptance for
both is tests plus a maintainer play-test or, for a milestone that changes
nothing playable, the maintainer reading its deliverables, as its plan
states. Plan formats are in `docs/AGENTS.md`.
- **Tier A - core** (virtual hardware, the segment mechanism and the
  test-side oracle, the verification harness, cycle accounting
  and timing, saves, the random number generator, architecture): an independent review of the plan and of the implementation is
  mandatory. These scheduled reviews are part of the workflow and need no
  separate authorization.
- **Tier B - routines and features** (rewriting game routines verified by
  the lockstep run, how-it-works chapters, optional features, interface,
  controller): no mandatory independent review. If a significant risk
  appears, ask the maintainer to authorize one.
- Any other, unplanned mid-task review needs the maintainer's authorization.

Steps:

1. Read `docs/project-status.md`, `docs/roadmap.md` and the milestone plan;
   inspect relevant code and tests.
2. Implement within the milestone scope. Planning and implementation may be
   one task for Tier B. If the scope proves wrong, stop and say so instead of
   silently widening or narrowing it.
3. Add or update tests for changed behavior: unit tests for the virtual
   hardware and pure logic, and lockstep runs on input recordings for
   rewritten routines.
4. Build and run the complete test suite. Do not declare completion with
   failing tests.
5. The maintainer plays the result (or reads the deliverables, as above) and
   accepts it. Only after that acceptance, record it in the plan's status
   line (see `docs/AGENTS.md`).

The design's order of stages and the roadmap do not authorize
implementation; the maintainer starts each milestone explicitly.

**Play-tests.** Maintainer play-time is the scarcest resource. Settle every
change first with lockstep runs, reference emulator comparisons, and frames
or audio the agent renders and inspects itself. Play-test only what those
cannot settle (input feel, how a feature plays, real devices), saying why for
each item. Hold at most one session per milestone, after its last part.

**Maintenance tasks.** Small fixes (a defect, a flaky test, a doc correction)
may be done without a milestone plan: a scoped prompt, tests for a code or
test fix, the complete suite if production code changes, and the mandatory
independent review when the fix touches Tier A areas. If a fix turns out to
be larger or recurring, stop and propose a milestone instead.

## Building and testing

- **Completion requirement.** A production-code change is never complete
  without a passing complete test suite.
- Tests that need a ROM must skip cleanly without one, so that CI (which has
  no ROM) runs everything else. The ROM-dependent tests run on the
  maintainer's machine; a green CI run never replaces them.
- **Documentation-only changes** (no production code or tests changed): check
  the diff and links and run `git diff --check`; do not build or run tests.
- The toolchain and build directories are documented in
  `docs/dependencies.md` and `docs/development.md`; the complete-suite
  protocol is in `tools/AGENTS.md`.

## Documentation

Do not create additional workflow or work-in-progress documents (progress
reports, temporary notes, redundant plans or duplicated instructions) beyond
the files listed in `docs/AGENTS.md`.

**How it works.** Rewriting a routine updates, in the same task, the matching
chapter in `docs/how-it-works/` here, written so a reader who does not
program can follow it, and its names and comments in the annotated
disassembly in `psmodern-re`. Each repository gets its own commit, each with
the maintainer's authorization.

**Original quirks.** When a task deliberately keeps an oddity of the original
(a bug kept on purpose, a difference between the US and Brazilian versions),
record it with evidence and location in `docs/original-quirks.md` in the same
change, even outside milestone scope.

## Git

- `main` is the stable branch. Prefer focused commits with clear messages.
- Never force-push or rewrite history. Do not commit build directories, ROMs,
  ROM data or disassembly.
- Do not commit, push or tag without the maintainer's explicit authorization.
- When two agents work at the same time, give each its own `git worktree` and
  build directory; at most one agent writes to a given checkout.
- After an authorized push, report branch, `git rev-parse HEAD`,
  `git rev-parse origin/main` and `git status --short`. If the tree is dirty
  or diverged before new work, stop and report it; do not repair it silently.

## Efficiency

Prioritize correctness, then credit use, then speed.
- Batch related reads. Prefer completion notifications for long commands. When
  notifications are unavailable, space status checks according to the expected
  runtime. Complete-suite execution follows `tools/AGENTS.md`.
- Inspect large outputs selectively. Retain required evidence in the project's
  designated locations and report the result with enough detail to verify it.
- Compact or hand off at a meaningful scope boundary when context pressure
  warrants it. Carry forward the plan, evidence and open work so the task
  continues to completion.

- Delegate mechanical, read-heavy work (disassembly sweeps, trace
  comparisons, inventories) to one lightweight subagent without conversation
  context that returns a short summary. The complete suite follows the executor and evidence
  requirements in `tools/AGENTS.md`. The main agent keeps design decisions and code edits.
- Do not re-derive what the docs already settle; reference the plan instead
  of restating it; report the decisions, evidence and open questions relevant to the maintainer.

## Project language

English is canonical for identifiers, comments, diagnostics, command-line
output, tests, documentation and commit messages (maintainer decision,
2026-11-04). So are working notes and reports kept outside the repository,
unless the maintainer asks for Portuguese (maintainer decision, 2026-11-08).
Chat with the maintainer and play-test guides for the maintainer are in
Portuguese. Original game text stays ROM-driven. Player-facing screens and
dialog summaries follow the selected English/Portuguese language (maintainer
decision, 2026-11-13, milestone 9); logs and command-line diagnostics stay
English. Cartridge-font Portuguese UI uses uppercase without accents.
