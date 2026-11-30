# Session handoff

Last updated: 2026-11-29

The reference capture fix was pushed to `main` as `150ac50`. The
`psmodern-reference-stop` worktree is clean at that commit. Deferring the stop
through a real extra MesenCE start-frame event reproduced `held` being nil
with the old capture. The fixed capture stops accepting callbacks after
writing its completion marker. The independent Tier A review found no
blockers.

The background PowerShell run was awaited through exit 0. The forced
extra-frame test and `replay_tools` passed with the changed checkout.
New US `pause-walk` (1,807 frames) and BR `save-name` (2,664 frames)
manifests matched the existing references. The unchanged game build passed
the fast suite 204/204. Logs are under `../reference-stop-investigation/`.

GitHub [#9](https://github.com/carbiecarbie/psmodern/issues/9) was closed
as completed after the indicator fix shipped in 1.4.0.
[#1](https://github.com/carbiecarbie/psmodern/issues/1) was closed as not
planned for direct patched-ROM support. The issue reply explains how to
import both SMS Power! scripts in the 1.5.0 Enhanced interface.

[PR #12](https://github.com/carbiecarbie/psmodern/pull/12) was approved and
squash-merged as `b883e9a`. Both Package macOS runs passed on the official
repository, including the extracted app checks for arm64 and x86_64.
The downloaded ZIPs matched their checksum files and identify the right commits.

- [1.4.0 run](https://github.com/carbiecarbie/psmodern/actions/runs/46328071704),
  tag commit `c2b4b3c`, package in `../release-1.4.0/macos-workflow-46328071704/`.
- [1.5.0 run](https://github.com/carbiecarbie/psmodern/actions/runs/46328071630),
  tag commit `2aeab55`, package in `../release-1.5.0/macos-workflow-46328071630/`.

The merge closed [#11](https://github.com/carbiecarbie/psmodern/issues/11).
The universal macOS ZIP is now attached to the
[1.4.0 release](https://github.com/carbiecarbie/psmodern/releases/tag/v1.4.0).
The published download matched the SHA-256 in the release notes.
GitHub still identifies 1.5.0 as the latest release.
The main checkout is at `bd7f2ef` with local handoff edits and
`origin/main` is at `150ac50`.

The test-speed work on `main` met the maintainer's 8× criterion for both suites.

| UCRT64 build-rel, 16 slots | Original baseline | After 312dca4 | Previous round | Accepted elapsed | Speedup |
| --- | ---: | ---: | ---: | ---: | ---: |
| Complete | 1928.08 s | 393.60 s | 282.13 s | 230.25 s | 8.37× |
| Playthrough | 1963.92 s | 337.59 s | 267.76 s | 213.73 s | 9.19× |

The PowerShell runners were awaited through CTest exit 0. Both groups used
`PSMODERN_LOCKSTEP_STRICT=1` and `-j 16 --output-on-failure --no-tests=error`.
The complete suite (`-LE '^playthrough$'`) passed 459/459, and the accepted
playthrough (`-L playthrough`) passed 378/378, with zero skipped. Logs and
JUnit reports are under `build-rel/` with prefixes `perf3-probes-complete`
and `perf3-playthrough`. The final fast run passed 204/204 in 66.66 s.
Playthrough registration is OFF, with debug symbols and assertions enabled.

VDP updates now process partial scanlines up to the CPU transfer dot and keep
unchanged picture buffers. Differential tests compare single-cycle advancement,
including dot 341, the next line, sprite collisions and palette capture. The
oracle compares contiguous register blocks at each instruction boundary. The
VDP's IRQ hook handles deadline invalidation on control writes.

The maintainer closed playthrough at 213.73 s. A subsequent trial of an I/O
fast path and high ZEX scheduling priority took 263.55 / 216.11 s and was
withdrawn. Final normal-suite work uses moderate test priorities, formats probe
diagnostics on failure, and shares a configured immutable ROM in five exhaustive
test programs only after full byte equality. Probe resets still clear the opcode
cache and check live bytes. The accepted playthrough keeps its original loader
and reset path. Independent Tier A review is complete.

Initial sampling and isolated before/after results are in `perf3-profile.log`,
`perf3-before.log` and `perf3-targets.log`. The BR boss spent most sampled time
in the pinned OPLL clock. The sample-loop and profile-guided compiler trials
did not provide a material additional replay speedup. Ordinary linking and the
pinned FM implementation remain in use.

The remaining release 1.5.0 follow-up is to check the translation ZIP picker
and its upstream link on macOS.
