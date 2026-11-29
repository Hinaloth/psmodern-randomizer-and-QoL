# Complete CTest suite protocol

Read this before running or delegating the complete suite or rerunning failures.
The root instructions apply. Run the complete suite on `build-rel` once per
milestone or maintenance task, after its final production build (maintainer
decision, 2026-11-15). During implementation use `ctest -L fast` plus the tests
of the part being changed; a milestone's parallel parts never run the complete
suite. Repeat it in the same milestone only when production code changes after
that run, for example a fix from a review or from the play-test. A release
reuses the last complete run that passed when, between its commit and the
release commit, only the version number, documentation or README images
changed; then run the build and `ctest -L fast`. Any other change needs a new
complete run (maintainer decision, 2026-11-21). A complete run needs both ROM paths
(`PSMODERN_ROM_US`, `PSMODERN_ROM_BR`) and `PSMODERN_REFERENCE_DIR`,
`PSMODERN_Z80_TEST_DIR`, `PSMODERN_VDP_TEST_DIR` and
`PSMODERN_REFERENCE_EXECUTABLE` configured (see `docs/development.md` and
`docs/dependencies.md`). On the maintainer's machine a complete run has no
skipped test: any skip makes the run incomplete. The Japanese FM tests also
require the complete sound-source image at `PSMODERN_ROM_JP`. CI without ROMs does not
replace it. Avoid redundant complete runs; a later production change requires a
new run.

Use a durable background command with completion notification or a lightweight
runner that stays alive through exit. Use another supported executor if it
preserves the environment, isolation and completion evidence. Hold the checkout
and build fixed during the run. If those conditions cannot be met, report
validation pending.

Run `ctest --test-dir build-rel -LE '^playthrough$' -j 16 --output-on-failure --no-tests=error`
with UCRT64 on PATH and redirect output to a file under `build-rel`. Set
`-j` to the machine's logical processor count (16 on the maintainer's machine).
The exact label filter selects the normal suite with playthrough registration
on or off. The fast test `playthrough_start_rules` stays in the normal suite.
CMake runs wall-clock tests alone (`RUN_SERIAL`) and counts each five-replay
`_options` test as five processors. Give new tests with those constraints the
corresponding properties. Report the command, exit code, passed/failed/skipped
counts, names of failures or skips, and evidence path. A delegated runner
leaves diagnosis, edits and reruns to the coordinator.

**The playthrough group** (milestone 19, label `playthrough`) is not part of the
complete suite. It runs once at milestone closure, on the final production
build, beside the complete run. It is not run before a release. Configure
`build-rel` with `-DPSMODERN_PLAYTHROUGH_TESTS=ON` and run `ctest --test-dir
build-rel -L '^playthrough$' -j 16 --output-on-failure --no-tests=error` in the
same way, with output redirected to `build-rel/playthrough.log`. It needs both
ROM paths and `PSMODERN_REFERENCE_DIR`. It holds the chain links and part 3's
recordings (`recordings/<us|br>/playthrough/extra/`, three tests each), the
routes, the two chain tests and `playthrough_inventory`, which fails when the
files found differ from `tests/playthrough_inventory.txt`. Its lockstep is
always per instruction, whatever `PSMODERN_LOCKSTEP_STRICT` says. It never
skips: a missing ROM, link, recording, reference manifest or start image fails
the run, and a skipped or missing test makes it incomplete. The runner reports it like the complete run. Its
censuses (`build-rel/playthrough-census/`, `build-rel/route-census/`) feed the
coverage census (`docs/development.md`, "Evidence categories").

Investigate failures before rerunning. A failure that only appears under `-j` is
a scheduling problem to fix in the test's properties, not to rerun away. For
test-only expectation fixes, rerun failed tests and `ctest -L fast`; production
fixes require the complete suite again. Every test that needs a ROM also carries
the label `rom`. Keep failure evidence under the build directory. In the handoff
state the runner or background command, result, output path and how completion
was awaited. Additional runs explicitly requested by the maintainer are
separate.
