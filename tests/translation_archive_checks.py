# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the read-only importer with generated, non-game ZIP fixtures."""
import pathlib
import subprocess
import sys
import tempfile
import zipfile


def verify(executable, folder, entries, reason):
    archive = folder / "fixture.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as writer:
        for name, data in entries:
            writer.writestr(name, data)
    rejected(executable, archive, reason)


def rejected(executable, path, reason):
    result = subprocess.run([executable, str(path)], capture_output=True, text=True)
    if result.returncode != 1 or reason not in result.stderr:
        raise RuntimeError(f"Expected {reason!r}, got {result.returncode}: {result.stderr}")


def main(executable):
    with tempfile.TemporaryDirectory() as tmp:
        folder = pathlib.Path(tmp)
        verify(executable, folder, [("notes.txt", "test")], "members are missing")
        verify(executable, folder, [("Sample", ""), ("sample", "")], "Duplicate path")
        verify(executable, folder, [("a", ""), ("a/b", "")], "used as directory")
        verify(executable, folder, [("../notes", "")], "Ambiguous")
        verify(executable, folder, [(str(i), "") for i in range(2001)], "directory")
        verify(executable, folder, [("ps1jert.en.bps", "patch"), ("README.md", "test")], "Choose Source code (zip)")
        source = "psrp-2.6.1/psrp/script.yaml"
        verify(executable, folder, [(source, "example")], "member size")
        verify(executable, folder, [(source, "x" * 223555)], "differs from")
        added = "psrp-2.6.1/psrp/de/lists.asm"
        verify(executable, folder, [(added, "example")], "member size")
        verify(executable, folder, [(added, "x" * 5359)], "differs from")
        path = folder / "fixture.zip"
        # Absent local inputs skip (77); a present but corrupt ZIP still fails.
        missing = str(folder / "absent.zip")
        for arguments in ([missing], [missing, missing], [str(path), missing], [""]):
            code = subprocess.run([executable, *arguments], capture_output=True).returncode
            if code != 77:
                raise RuntimeError(f"Expected skip for {arguments}, got {code}")
        rejected(executable, path, "differs from")
        # translation_invalid_rom: a missing input skips; a corrupt archive
        # fails before any ROM check, so it can never pass as the expected
        # ROM refusal (only the real ZIP can, locally).
        for arguments in ([missing, str(path)], [str(path), missing], ["", ""]):
            code = subprocess.run([executable, "--invalid-rom", *arguments], capture_output=True).returncode
            if code != 77:
                raise RuntimeError(f"Expected skip for --invalid-rom {arguments}, got {code}")
        result = subprocess.run([executable, "--invalid-rom", str(path), str(path)], capture_output=True, text=True)
        if result.returncode != 1 or "differs from" not in result.stderr or "Refused as a ROM" in result.stdout:
            raise RuntimeError(f"A corrupt archive passed as an invalid ROM: {result.returncode}: {result.stderr}")
        with path.open("r+b") as f:
            f.seek(30)
            f.write(b"X")  # local filename no longer matches the central directory
        rejected(executable, path, "Inconsistent")
        with path.open("wb") as f:
            f.truncate(64 * 1024 * 1024 + 1)
        rejected(executable, path, "64 MiB")


if __name__ == "__main__":
    main(sys.argv[1])
