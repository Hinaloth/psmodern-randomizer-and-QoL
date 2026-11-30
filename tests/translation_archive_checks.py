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
        path = folder / "fixture.zip"
        with path.open("r+b") as f:
            f.seek(30)
            f.write(b"X")  # local filename no longer matches the central directory
        rejected(executable, path, "Inconsistent")
        with path.open("wb") as f:
            f.truncate(64 * 1024 * 1024 + 1)
        rejected(executable, path, "64 MiB")


if __name__ == "__main__":
    main(sys.argv[1])
