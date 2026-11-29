# Session handoff

Last updated: 2026-11-29

PSModern 1.5.0 is the latest public GitHub release. Tag `v1.5.0` points to
`2aeab554715a1dfde06a063c6b04fd2c3b70a7af`. It includes the experimental
Enhanced interface, import of both SMS Power! v2.6.1 scripts, and the first
universal macOS ZIP alongside Windows x64 and the signed Android APK.
[GitHub release](https://github.com/carbiecarbie/psmodern/releases/tag/v1.5.0)

The three packages and their published downloads match by SHA-256. Android
uses `versionCode 10500` and the 1.4.0 signing certificate. The macOS
packaging run checked the ad hoc signature and executed both architecture
slices. [macOS packaging run](https://github.com/carbiecarbie/psmodern/actions/runs/46290591708)

The strict UCRT64 regression run on the tagged build used
`ctest --test-dir build-rel -LE '^playthrough$' -j 16 --output-on-failure --no-tests=error`.
It finished with exit 8, 458 passed, one failed and zero skipped. The known
intermittent MesenCE Lua callback error stopped `reference_driver`. An
isolated run after Android packaging finished passed with exit 0.
Both runs were awaited to exit. Logs and JUnit reports are under
`build-rel/` with the `release-1.5.0-ctest` and
`release-1.5.0-reference` prefixes. Playthrough registration remains off.

Next on a Mac, open the installed app and manually check the translation ZIP
picker and its link to the upstream release.
