#!/usr/bin/env python3
"""Verify a Kilix Fantasy release archive and every embedded checksum."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import zipfile


SHA256 = re.compile(r"[0-9a-f]{64}")


def fail(message: str) -> "NoReturn":
    raise SystemExit(message)


def safe_archive_name(name: str) -> bool:
    path = PurePosixPath(name)
    return (
        bool(name)
        and not path.is_absolute()
        and path.as_posix() == name
        and name[-1] != "/"
        and "." not in path.parts
        and ".." not in path.parts
        and all(ord(character) >= 32 and ord(character) != 127 for character in name)
    )


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def verify(archive_path: Path) -> tuple[int, int]:
    try:
        package = zipfile.ZipFile(archive_path)
    except (OSError, zipfile.BadZipFile) as exc:
        fail(f"invalid package: {exc}")
    with package as archive:
        listed_names = archive.namelist()
        if len(listed_names) != len(set(listed_names)):
            fail("package contains duplicate archive entries")
        if any(not safe_archive_name(name) for name in listed_names):
            fail("package contains an unsafe archive path")
        names = set(listed_names)
        required = {
            "kilix-fantasy",
            "content/campaign.json",
            "assets/audio/core/fantasy/manifest.json",
            "assets/audio/source-provenance.json",
            "release-manifest.json",
            "SHA256SUMS",
        }
        missing = required - names
        if missing:
            fail(f"package missing: {sorted(missing)}")
        try:
            manifest = json.loads(archive.read("release-manifest.json"))
        except (KeyError, UnicodeDecodeError, json.JSONDecodeError) as exc:
            fail(f"invalid package manifest: {exc}")
        if not isinstance(manifest, dict) or manifest.get("schema_version") != 1:
            fail("package manifest schema mismatch")
        if manifest.get("game") != "kilix-fantasy" or manifest.get("version") != "0.3.0":
            fail("package manifest identity mismatch")
        manifest_files = manifest.get("files")
        expected_manifest_names = names - {"release-manifest.json", "SHA256SUMS"}
        if not isinstance(manifest_files, dict) or set(manifest_files) != expected_manifest_names:
            fail("package manifest file set mismatch")
        for name, expected in manifest_files.items():
            if not isinstance(expected, str) or SHA256.fullmatch(expected) is None:
                fail(f"package manifest checksum is invalid: {name}")
            actual = sha256(archive.read(name))
            if actual != expected:
                fail(f"package checksum mismatch: {name}")

        try:
            checksum_lines = archive.read("SHA256SUMS").decode("utf-8").splitlines()
        except (KeyError, UnicodeDecodeError) as exc:
            fail(f"invalid SHA256SUMS: {exc}")
        checksums: dict[str, str] = {}
        for line in checksum_lines:
            expected, separator, name = line.partition("  ")
            if (not separator or SHA256.fullmatch(expected) is None or
                    not safe_archive_name(name) or name in checksums):
                fail("invalid SHA256SUMS entry")
            checksums[name] = expected
        expected_checksum_names = names - {"SHA256SUMS"}
        if set(checksums) != expected_checksum_names:
            fail("SHA256SUMS file set mismatch")
        for name, expected in checksums.items():
            if sha256(archive.read(name)) != expected:
                fail(f"SHA256SUMS mismatch: {name}")

        try:
            audio_manifest = json.loads(
                archive.read("assets/audio/core/fantasy/manifest.json")
            )
        except (KeyError, UnicodeDecodeError, json.JSONDecodeError) as exc:
            fail(f"invalid audio manifest: {exc}")
        if not isinstance(audio_manifest, dict) or audio_manifest.get("schema_version") != 1:
            fail("audio manifest schema mismatch")
        artifacts = audio_manifest.get("artifacts", [])
        if not isinstance(artifacts, list):
            fail("audio artifact list is invalid")
        audio_paths: set[str] = set()
        for artifact in artifacts:
            if not isinstance(artifact, dict) or not isinstance(artifact.get("file"), str):
                fail("audio artifact entry is invalid")
            relative = artifact["file"]
            if not safe_archive_name(relative) or not relative.endswith(".wav"):
                fail(f"unsafe package audio path: {relative}")
            path = "assets/audio/core/fantasy/" + relative
            if path in audio_paths:
                fail(f"duplicate package audio entry: {path}")
            audio_paths.add(path)
            if path not in names:
                fail(f"package audio missing: {path}")
            expected = artifact.get("sha256")
            if not isinstance(expected, str) or SHA256.fullmatch(expected) is None:
                fail(f"package audio checksum is invalid: {path}")
            if sha256(archive.read(path)) != expected:
                fail(f"package audio checksum mismatch: {path}")
        packaged_audio = {
            name for name in names
            if name.startswith("assets/audio/core/fantasy/") and name.endswith(".wav")
        }
        if audio_paths != packaged_audio:
            fail("package audio file set mismatch")
        mode = archive.getinfo("kilix-fantasy").external_attr >> 16
        if mode & 0o111 == 0:
            fail("package binary is not executable")
    return len(names), len(artifacts)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("archive", type=Path)
    args = parser.parse_args()
    files, audio = verify(args.archive)
    print(f"PASS package {args.archive} files={files} audio={audio}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
