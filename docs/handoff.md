# Session handoff

Last updated: 2026-11-28

[Milestone 21](milestone-21-plan.md) was accepted after the Windows 4x
retest. Implementation commit `54b5e77` passed hosted Windows and macOS CI.
The dedicated local runner reported 459/459 regression tests and 378/378
closure playthrough cases, zero skips. Both runs used UCRT64 and
`ctest -j 16 --output-on-failure --no-tests=error`; the playthrough run added
`-L playthrough`. Completion notifications and the logs in
`build-rel/m21-reveal-complete.log` and `build-rel/m21-close-playthrough.log`
confirmed the results. Playthrough registration is back to OFF.

The interactive macOS ZIP picker and release link still need a manual check
on a Mac. The latest published release is 1.4.0. The next milestone awaits
the maintainer's decision.
