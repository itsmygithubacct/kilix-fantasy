#!/usr/bin/env python3
"""Assert that release verification rejects tampering and unsafe paths."""

from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile


def copy_archive(source: Path, destination: Path, *, tamper: bool, unsafe: bool) -> None:
    with zipfile.ZipFile(source) as original, zipfile.ZipFile(destination, "w") as result:
        for info in original.infolist():
            data = original.read(info.filename)
            if tamper and info.filename == "README.md":
                data += b"\ntampered\n"
            result.writestr(info, data)
        if unsafe:
            result.writestr("../escape", b"unsafe")


def rejected(verifier: Path, archive: Path, expected: str) -> None:
    process = subprocess.run(
        [sys.executable, str(verifier), str(archive)],
        check=False,
        capture_output=True,
        text=True,
    )
    output = process.stdout + process.stderr
    if process.returncode == 0 or expected not in output:
        raise SystemExit(f"verifier accepted invalid archive or wrong error: {output}")


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit("usage: test_package_rejection.py ARCHIVE")
    source = Path(sys.argv[1])
    verifier = Path(__file__).with_name("verify_package.py")
    with tempfile.TemporaryDirectory() as directory:
        temporary = Path(directory)
        tampered = temporary / "tampered.zip"
        unsafe = temporary / "unsafe.zip"
        copy_archive(source, tampered, tamper=True, unsafe=False)
        copy_archive(source, unsafe, tamper=False, unsafe=True)
        rejected(verifier, tampered, "package checksum mismatch: README.md")
        rejected(verifier, unsafe, "unsafe archive path")
    print("PASS package rejection tamper=1 traversal=1")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
