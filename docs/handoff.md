# Session handoff

Last updated: 2026-11-29

The maintainer tested and accepted the new translation installer on Windows.

**Download and install** fetches the official v2.6.1 source ZIP on request
and verifies both scripts with the existing importer. Manual import of the
EN and ES patch ZIPs now names the correct GitHub download. A Windows
launcher smoke test covered cancellation, retry, a live install, both patch
ZIPs, both message languages and preservation of the installed pack.

The UCRT64 PowerShell runner was awaited through exit 0. With strict
lockstep, fast passed 204/204 and the complete suite passed 459/459 with
zero skips (`ctest --test-dir build-rel -LE '^playthrough$' -j 16
--output-on-failure --no-tests=error`). Evidence is in
`build-rel/translation-complete.log`, `translation-complete.xml`,
`translation-fast.log` and `translation-launcher-smoke.log` in that build.
Android assembleDebug passed for both ARM ABIs. The macOS libcurl transport
downloaded and validated the real archive in a Windows harness.

Next: package and verify release 1.5.1 for Windows, Android and macOS.
