#!/usr/bin/env python3
"""Build the same release twice and require byte-identical archives."""

import argparse
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile
import zipfile


def package(
    packager: Path,
    binary: Path,
    output: Path,
    args: argparse.Namespace,
) -> Path:
    subprocess.run(
        [
            sys.executable,
            str(packager),
            "--binary",
            str(binary),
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
    return next(output.glob("*.zip"))


def build_path_probe(directory: Path) -> Path:
    directory.mkdir()
    source = directory / "probe.c"
    binary = directory / "probe"
    source.write_text("int main(void) { return 0; }\n", encoding="utf-8")
    compiler = shlex.split(os.environ.get("CC", "cc"))
    if not compiler:
        raise SystemExit("CC must not be empty")
    subprocess.run(
        [*compiler, "-O0", "-g", str(source), "-o", str(binary)],
        check=True,
        stdout=subprocess.DEVNULL,
    )
    return binary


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
            package(packager, args.binary, output, args)
        first_archive = next(outputs[0].glob("*.zip"))
        first = first_archive.read_bytes()
        second = next(outputs[1].glob("*.zip")).read_bytes()
        if first != second:
            raise SystemExit("release archives are not byte-reproducible")
        with zipfile.ZipFile(first_archive) as archive:
            packaged_binary = archive.read("kilix-fantasy")
        source_root = str(Path.cwd().resolve()).encode()
        if source_root in packaged_binary:
            raise SystemExit("release binary retains its build root")

        probes = [
            build_path_probe(root / "a"),
            build_path_probe(root / "a-significantly-longer-build-root"),
        ]
        if probes[0].read_bytes() == probes[1].read_bytes():
            raise SystemExit("path-reproducibility probe is not discriminating")
        probe_archives = [
            package(packager, probe, root / f"probe-{index}", args)
            for index, probe in enumerate(probes)
        ]
        if probe_archives[0].read_bytes() != probe_archives[1].read_bytes():
            raise SystemExit(
                "release archives retain build-path-dependent metadata"
            )
    print(f"PASS package reproducibility bytes={len(first)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
