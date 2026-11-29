# Session handoff

Last updated: 2026-11-29

## Current state

`README.md` and `README.pt-BR.md` were revised to document the optional Enhanced
interface (`NOVA` in Portuguese) as experimental and untested, remove the
`(development build)` notice on the SMS Power! scripts, deduplicate platform
and install sections, group save locations with save format notes, and move
SMS Power! team credits to the credits/license section. The prior agent-doc
adjustments were committed and pushed to `origin/main` as `bd6ec2d`.

Earlier on 2026-11-29, the maintainer approved the test-suite optimizations and
Tier A follow-up fixes for `main` after independent review.

Strict lockstep rejects a rendered step that crosses an unreported native
instruction boundary. Regression tests also cover live CPU and chip references,
ROM storage replacement, cross-mapping opcode fetches, cache retries, and
runtime changes to registered routines. The fast-forward test exercises the
running SDL frontend at all three speeds and verifies audio delivery after a
device reopen. The FM test checks both the four-frame deferred-work limit and
the exact samples when playback resumes.

## Verification

The UCRT64 RelWithDebInfo build retains debug information and assertions.
The CTest runner used `ctest --test-dir build-rel -j 16 --output-on-failure
--no-tests=error` with `PSMODERN_LOCKSTEP_STRICT=1`. Each run was awaited to
completion. Logs are under `build-rel/`.

- Complete suite: 457 of 459 passed in 393.60 s. Both tempo-audio tests
  exposed a fixture that declared an instruction while performing a host
  redirect. Only the fixture changed afterward. The real entry now redirects
  through its hook, and both regional tests passed in 3.32 s
  (`tier-a-final-complete.log`, `tier-a-tempo-tests.log`).
- After that correction, all 204 fast tests passed in 56.79 s
  (`tier-a-final-fast.log`). Every test in the complete suite has passed
  against the final production code. No tests were skipped.
- With playthrough registration enabled, all 378 playthrough tests passed in
  337.59 s, with no skips (`tier-a-final-playthrough.log`).
  `PSMODERN_PLAYTHROUGH_TESTS` was restored to `OFF` (459 registered tests).
- Independent checks passed on 20 regression cases, five Z80 refresh-register
  trap cases, 1,200 video observations and 5,000 audio intervals against `0ca4cf3`.
  The standalone registry-header client compiles under GCC and Clang on Windows.

The current protocol in `tools/AGENTS.md` selects the normal suite with
`-LE '^playthrough$'` and the closure group with `-L '^playthrough$'`.
Future runs may use an equivalent executor that preserves the validated
environment and evidence. CTest inventory checks found the same 459 normal
tests with registration on and off, plus 378 disjoint closure tests when on.
The maintainer's build remains configured with registration off. The test
executions above predate this documentation change.

For resumption, use this handoff and the current Git state. The external
working log provides coordination history. When bringing changes between
worktrees, select only task-owned changes and preserve existing staging.

## Pending

The remaining platform check is to validate the build on macOS and exercise
the interactive ZIP picker and release link on a Mac.
