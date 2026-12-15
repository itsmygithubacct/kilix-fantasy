#!/usr/bin/env python3
"""Require packaged clean-release verification to reject every policy class."""

from __future__ import annotations

from copy import copy
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from typing import Callable
import zipfile


Mutation = Callable[[dict[str, bytes]], None]
EPOCH = (1980, 1, 1, 0, 0, 0)


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def json_bytes(document: object) -> bytes:
    return (
        json.dumps(document, indent=2, sort_keys=True) + "\n"
    ).encode("utf-8")


def rebuild_integrity(files: dict[str, bytes]) -> None:
    original = json.loads(files["release-manifest.json"])
    files.pop("release-manifest.json")
    files.pop("SHA256SUMS")
    manifest = {
        "schema_version": original["schema_version"],
        "game": original["game"],
        "version": original["version"],
        "platform": original["platform"],
        "files": {
            name: digest(data)
            for name, data in sorted(files.items())
        },
    }
    files["release-manifest.json"] = json_bytes(manifest)
    files["SHA256SUMS"] = "".join(
        f"{digest(data)}  {name}\n"
        for name, data in sorted(files.items())
    ).encode("utf-8")


def write_mutation(
    source: Path,
    destination: Path,
    mutation: Mutation,
) -> None:
    with zipfile.ZipFile(source) as archive:
        files = {
            info.filename: archive.read(info.filename)
            for info in archive.infolist()
        }
        infos = {
            info.filename: copy(info)
            for info in archive.infolist()
        }
    mutation(files)
    rebuild_integrity(files)
    with zipfile.ZipFile(destination, "w") as archive:
        for name, data in sorted(files.items()):
            info = infos.get(name)
            if info is None:
                info = zipfile.ZipInfo(name, EPOCH)
                info.create_system = 3
                info.external_attr = 0o644 << 16
            info.compress_type = zipfile.ZIP_STORED
            archive.writestr(info, data)


def rejected(verifier: Path, archive: Path, expected: str) -> None:
    process = subprocess.run(
        [sys.executable, str(verifier), str(archive)],
        check=False,
        capture_output=True,
        text=True,
    )
    output = process.stdout + process.stderr
    if process.returncode == 0 or expected not in output:
        raise SystemExit(
            f"clean-release verifier accepted mutation or returned "
            f"the wrong error: {output}"
        )


def add_forbidden_extension(files: dict[str, bytes]) -> None:
    files["extras/opaque.rom"] = b"opaque"


def add_undeclared_media(files: dict[str, bytes]) -> None:
    files["extras/undeclared.png"] = b"not-declared"


def add_blocked_signature(files: dict[str, bytes]) -> None:
    policy = json.loads(files["content/release-clean.json"])
    files["extras/signature.txt"] = bytes.fromhex(
        policy["source"]["blocked_signatures"][0]["hex"]
    )


def add_private_path(files: dict[str, bytes]) -> None:
    policy = json.loads(files["content/release-clean.json"])
    root = policy["source"]["private_path_roots"][0]
    files["extras/notes.txt"] = (
        "input=/" + root + "/player/source\n"
    ).encode("utf-8")


def remove_license(files: dict[str, bytes]) -> None:
    policy = json.loads(files["content/release-clean.json"])
    files.pop(policy["package"]["license_mappings"][0]["package"])


def weaken_policy(files: dict[str, bytes]) -> None:
    policy = json.loads(files["content/release-clean.json"])
    policy["source"]["forbidden_extensions"].remove(".rom")
    files["content/release-clean.json"] = json_bytes(policy)


def change_runtime_text(files: dict[str, bytes]) -> None:
    path = "content/locales/en-US/game.json"
    locale = json.loads(files[path])
    key = next(iter(locale["strings"]))
    locale["strings"][key] = "Different text"
    files[path] = json_bytes(locale)


def invalidate_graphics_review(files: dict[str, bytes]) -> None:
    path = "assets/graphics/manifest.json"
    manifest = json.loads(files[path])
    entry = next(row for row in manifest["atlases"] if row["id"] == "vehicles")
    entry["approval"]["review"]["approved_sha256"] = "0" * 64
    files[path] = json_bytes(manifest)


def weaken_graphics_provenance(files: dict[str, bytes]) -> None:
    path = "assets/graphics/source-manifest.json"
    manifest = json.loads(files[path])
    manifest["provenance"]["original_project_material_only"] = False
    files[path] = json_bytes(manifest)


def weaken_audio_license(files: dict[str, bytes]) -> None:
    path = "assets/audio/source-provenance.json"
    provenance = json.loads(files[path])
    provenance["collections"][0]["license"] = "unknown"
    files[path] = json_bytes(provenance)


def expose_runtime_option(files: dict[str, bytes]) -> None:
    policy = json.loads(files["content/release-clean.json"])
    option = policy["package"]["forbidden_executable_options"][1]
    files["kilix-fantasy"] += b"\0" + option.encode("ascii") + b"\0"


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit("usage: test_release_clean_rejection.py ARCHIVE")
    source = Path(sys.argv[1])
    verifier = Path(__file__).with_name("verify_package.py")
    cases: list[tuple[str, Mutation, str]] = [
        ("locale", change_runtime_text, "en-US localization differs from source"),
        ("review", invalidate_graphics_review, "approval checksum is stale"),
        (
            "extension",
            add_forbidden_extension,
            "forbidden release extension",
        ),
        (
            "undeclared-media",
            add_undeclared_media,
            "package media set differs",
        ),
        (
            "signature",
            add_blocked_signature,
            "blocked binary signature",
        ),
        (
            "private-path",
            add_private_path,
            "private or source-only path leaked",
        ),
        (
            "license",
            remove_license,
            "package license inventory differs",
        ),
        (
            "policy",
            weaken_policy,
            "forbidden extensions differ",
        ),
        (
            "graphics-provenance",
            weaken_graphics_provenance,
            "graphics source provenance differs",
        ),
        (
            "audio-license",
            weaken_audio_license,
            "unapproved license",
        ),
        (
            "runtime-option",
            expose_runtime_option,
            "forbidden release option is present",
        ),
    ]
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        for identifier, mutation, expected in cases:
            archive = root / f"{identifier}.zip"
            write_mutation(source, archive, mutation)
            rejected(verifier, archive, expected)
            archive.unlink()
    print(
        "PASS release-clean rejection "
        f"cases={len(cases)} paths=4 provenance=2 licenses=1 runtime=1 "
        "policy=1 locale=1 review=1"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
