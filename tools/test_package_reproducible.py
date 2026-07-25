#!/usr/bin/env python3
"""Build the same release twice and require byte-identical archives."""

import argparse
from pathlib import Path
import subprocess
import sys
import tempfile


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--campaign", required=True, type=Path)
    parser.add_argument("--profiles", required=True, type=Path)
    parser.add_argument("--rules", required=True, type=Path)
    parser.add_argument("--scale", required=True, type=Path)
    parser.add_argument("--release-policy", required=True, type=Path)
    args = parser.parse_args()
    packager = Path(__file__).with_name("package_release.py")
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        outputs = [root / "first", root / "second"]
        for output in outputs:
            subprocess.run(
                [
                    sys.executable,
                    str(packager),
                    "--binary",
                    str(args.binary),
                    "--campaign",
                    str(args.campaign),
                    "--profiles",
                    str(args.profiles),
                    "--rules",
                    str(args.rules),
                    "--scale",
                    str(args.scale),
                    "--release-policy",
                    str(args.release_policy),
                    "--output",
                    str(output),
                ],
                check=True,
                stdout=subprocess.DEVNULL,
            )
        first = next(outputs[0].glob("*.zip")).read_bytes()
        second = next(outputs[1].glob("*.zip")).read_bytes()
        if first != second:
            raise SystemExit("release archives are not byte-reproducible")
    print(f"PASS package reproducibility bytes={len(first)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
