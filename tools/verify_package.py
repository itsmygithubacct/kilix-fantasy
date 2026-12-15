#!/usr/bin/env python3
"""Verify a Kilix Fantasy release archive and every embedded checksum."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import zipfile

from compile_localization import validate_localization
from validate_native_graphics import (
    RETIRED_ATLASES, derive_visual_approval, validate_approval,
)
from validate_profiles import ContractError, validate_contracts
from validate_content_scale import ScaleError, validate_dashboard
from validate_release_clean import (
    ReleaseCleanError,
    validate_archive as validate_clean_archive,
)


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


def verify_graphics_reviews(manifest: dict) -> None:
    """Validate the reviews against the packaged registry and image hashes."""
    records = []
    for group in ("atlases", "bitmaps"):
        entries = manifest.get(group)
        if not isinstance(entries, list):
            fail(f"invalid graphics {group}")
        for row in entries:
            if not isinstance(row, dict) or not isinstance(row.get("id"), str):
                fail(f"invalid graphics entry in {group}")
            identifier = row["id"]
            resident = (identifier not in RETIRED_ATLASES if group == "atlases"
                        else identifier.startswith("painted."))
            try:
                validate_approval(identifier, row, resident)
            except (TypeError, ValueError) as exc:
                fail(f"invalid packaged graphics review: {exc}")
            if resident and (row["approval"]["profile"] != "default" or
                             row["approval"]["state"] != "approved"):
                fail(f"missing packaged graphics approval: {identifier}")
            records.append(row)
    approval = derive_visual_approval(records)
    if not approval["visually_approved"] or manifest.get("visual_approval") != approval:
        fail("packaged graphics review summary differs")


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
            "content/profiles.json",
            "content/rules.json",
            "content/scale.json",
            "content/release-clean.json",
            "controls.cfg",
            "assets/audio/core/fantasy/manifest.json",
            "assets/audio/source-provenance.json",
            "assets/graphics/README.md",
            "assets/graphics/manifest.json",
            "assets/graphics/source-manifest.json",
            "assets/graphics/cinematics/index.json",
            "assets/graphics/cinematics/derivatives.json",
            "content/locales/en-US/cinematics.json",
            "content/locales/en-US/game.json",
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
        if (
            manifest.get("game") != "kilix-fantasy"
            or manifest.get("version") != "0.9.0"
        ):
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
            profiles = json.loads(archive.read("content/profiles.json"))
            rules = json.loads(archive.read("content/rules.json"))
            campaign = json.loads(archive.read("content/campaign.json"))
            scale = json.loads(archive.read("content/scale.json"))
            profile_report = validate_contracts(
                profiles, rules, root=None, campaign=campaign
            )
            scale_report = validate_dashboard(scale, campaign, rules)
        except (
            KeyError,
            UnicodeDecodeError,
            json.JSONDecodeError,
            ContractError,
            ScaleError,
        ) as exc:
            fail(f"invalid packaged content contract: {exc}")
        if (
            profile_report["requirements"] != 158
            or tuple(
                profile_report["presentation"][key]
                for key in ("done", "partial", "missing")
            ) != (0, 45, 18)
            or profile_report["stable_ids"] != 1283
            or profile_report["save_version"] != 12
            or profile_report["save_bytes"] != 8192
        ):
            fail("packaged profile report mismatch")
        if (
            scale_report["met"] != 17
            or scale_report["total"] != 17
            or scale_report["subtargets_met"] != 3
            or scale_report["subtargets_total"] != 3
        ):
            fail("packaged scale report mismatch")

        try:
            audio_manifest = json.loads(
                archive.read("assets/audio/core/fantasy/manifest.json")
            )
        except (KeyError, UnicodeDecodeError, json.JSONDecodeError) as exc:
            fail(f"invalid audio manifest: {exc}")
        if not isinstance(audio_manifest, dict) or audio_manifest.get("schema_version") != 1:
            fail("audio manifest schema mismatch")
        artifacts = audio_manifest.get("artifacts", [])
        if not isinstance(artifacts, list) or len(artifacts) != 73:
            fail("audio artifact list is invalid")
        if audio_manifest.get("music_generation") != {
            "composition": "original-kilix-fantasy",
            "composition_version": 1,
            "generator": "tools/generate_music.py",
            "provider": "python_sound_generator._audio",
            "pure_synthesis": True,
            "source_recordings": [],
            "track_count": 8,
        }:
            fail("audio music-generation contract mismatch")
        audio_paths: set[str] = set()
        music_paths: set[str] = set()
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
            if artifact.get("group") == "music":
                if (
                    artifact.get("loop") is not True
                    or artifact.get("sources") != []
                    or artifact.get("procedural_only") is not True
                ):
                    fail(f"package music provenance mismatch: {path}")
                music_paths.add(path)
        packaged_audio = {
            name for name in names
            if name.startswith("assets/audio/core/fantasy/") and name.endswith(".wav")
        }
        if audio_paths != packaged_audio:
            fail("package audio file set mismatch")
        if len(music_paths) != 8:
            fail("package music scene count mismatch")

        try:
            graphics_manifest = json.loads(archive.read("assets/graphics/manifest.json"))
        except (KeyError, UnicodeDecodeError, json.JSONDecodeError) as exc:
            fail(f"invalid graphics manifest: {exc}")
        if (not isinstance(graphics_manifest, dict) or
                graphics_manifest.get("schema_version") != 1 or
                graphics_manifest.get("game") != "kilix-fantasy"):
            fail("graphics manifest identity mismatch")
        provenance = graphics_manifest.get("provenance", {})
        if (provenance.get("clean_room") is not True or
                provenance.get("copyrighted_game_assets_used_as_references") is not False):
            fail("graphics manifest provenance mismatch")
        verify_graphics_reviews(graphics_manifest)
        graphics_paths: dict[str, str] = {}
        cinematic_manifest_ids: set[str] = set()
        for atlas in graphics_manifest.get("atlases", []):
            path = atlas.get("path")
            expected = atlas.get("sha256")
            if (not isinstance(path, str) or not safe_archive_name(path) or
                    not isinstance(expected, str) or SHA256.fullmatch(expected) is None):
                fail("invalid graphics atlas entry")
            if path in graphics_paths:
                fail(f"duplicate graphics path: {path}")
            graphics_paths[path] = expected
        for bitmap in graphics_manifest.get("bitmaps", []):
            identifier = bitmap.get("id")
            if isinstance(identifier, str) and identifier.startswith("cin."):
                cinematic_manifest_ids.add(identifier)
            for path_key, hash_key in (("png", "sha256_png"), ("ppm", "sha256_ppm")):
                path = bitmap.get(path_key)
                expected = bitmap.get(hash_key)
                if (not isinstance(path, str) or not safe_archive_name(path) or
                        not isinstance(expected, str) or SHA256.fullmatch(expected) is None):
                    fail("invalid graphics bitmap entry")
                if path in graphics_paths:
                    fail(f"duplicate graphics path: {path}")
                graphics_paths[path] = expected
        for path, expected in graphics_paths.items():
            if path not in names:
                fail(f"package graphics missing: {path}")
            if sha256(archive.read(path)) != expected:
                fail(f"package graphics checksum mismatch: {path}")
        try:
            cinematic_index = json.loads(
                archive.read("assets/graphics/cinematics/index.json")
            )
            derivatives = json.loads(
                archive.read("assets/graphics/cinematics/derivatives.json")
            )
            cinematic_locale = json.loads(
                archive.read("content/locales/en-US/cinematics.json")
            )
            game_locale = json.loads(
                archive.read("content/locales/en-US/game.json")
            )
        except (KeyError, UnicodeDecodeError, json.JSONDecodeError) as exc:
            fail(f"invalid cinematic metadata: {exc}")
        if (
            not isinstance(cinematic_index, dict)
            or cinematic_index.get("schema_version") != 1
            or cinematic_index.get("game") != "kilix-fantasy"
            or cinematic_index.get("derivatives")
            != "assets/graphics/cinematics/derivatives.json"
            or cinematic_index.get("default_locale")
            != "content/locales/en-US/cinematics.json"
        ):
            fail("cinematic index identity mismatch")
        if (
            not isinstance(derivatives, dict)
            or derivatives.get("schema_version") != 1
            or derivatives.get("game") != "kilix-fantasy"
            or not isinstance(derivatives.get("provenance"), dict)
            or derivatives["provenance"].get("original_project_material_only")
            is not True
            or derivatives["provenance"].get("source_masters_packaged") is not False
        ):
            fail("cinematic derivative identity or provenance mismatch")
        if (
            not isinstance(cinematic_locale, dict)
            or cinematic_locale.get("schema_version") != 1
            or cinematic_locale.get("locale") != "en-US"
            or not isinstance(cinematic_locale.get("strings"), dict)
        ):
            fail("cinematic locale identity mismatch")
        # Compare exact IDs, text, templates and layout limits. A count alone
        # would both drift from the compiler and miss same-size substitutions.
        validate_localization(campaign, rules, game_locale)
        indexed_scenes = cinematic_index.get("scenes")
        derivative_scenes = derivatives.get("scenes")
        if (
            not isinstance(indexed_scenes, list)
            or not isinstance(derivative_scenes, list)
            or any(not isinstance(scene, dict) for scene in indexed_scenes)
            or any(not isinstance(scene, dict) for scene in derivative_scenes)
        ):
            fail("cinematic scene lists are invalid")
        indexed_values = [scene.get("id") for scene in indexed_scenes]
        derivative_values = [scene.get("id") for scene in derivative_scenes]
        if (
            any(not isinstance(identifier, str) for identifier in indexed_values)
            or any(
                not isinstance(identifier, str)
                for identifier in derivative_values
            )
        ):
            fail("cinematic scene IDs are invalid")
        indexed_ids = set(indexed_values)
        derivative_ids = set(derivative_values)
        if (
            len(indexed_ids) != len(indexed_scenes)
            or len(derivative_ids) != len(derivative_scenes)
            or indexed_ids != derivative_ids
            or indexed_ids != cinematic_manifest_ids
        ):
            fail("cinematic semantic IDs do not match packaged graphics")
        derivative_paths: dict[str, str] = {}
        for scene in derivative_scenes:
            identifier = scene["id"]
            for variant, expected_size in (
                ("hd", (640, 360)),
                ("runtime", (320, 180)),
            ):
                record = scene.get(variant)
                if (
                    not isinstance(record, dict)
                    or (record.get("width"), record.get("height")) != expected_size
                ):
                    fail(f"invalid cinematic derivative dimensions: {identifier}")
                png = record.get("png")
                expected = record.get("sha256_png")
                if (
                    not isinstance(png, str)
                    or not safe_archive_name(png)
                    or not isinstance(expected, str)
                    or SHA256.fullmatch(expected) is None
                    or png in derivative_paths
                ):
                    fail(f"invalid cinematic derivative entry: {identifier}")
                derivative_paths[png] = expected
            runtime = scene["runtime"]
            ppm = runtime.get("ppm")
            expected_ppm = runtime.get("sha256_ppm")
            if (
                not isinstance(ppm, str)
                or not safe_archive_name(ppm)
                or not isinstance(expected_ppm, str)
                or SHA256.fullmatch(expected_ppm) is None
                or ppm in derivative_paths
            ):
                fail(f"invalid cinematic PPM entry: {identifier}")
            derivative_paths[ppm] = expected_ppm
        for path, expected in derivative_paths.items():
            if path not in names or sha256(archive.read(path)) != expected:
                fail(f"package cinematic checksum mismatch: {path}")
            if "/runtime/" in path and graphics_paths.get(path) != expected:
                fail(f"cinematic runtime manifest mismatch: {path}")
        packaged_graphics = {
            name for name in names
            if name.startswith("assets/graphics/atlases/") or
            name.startswith("assets/graphics/bitmaps/") or
            name.startswith("assets/graphics/cinematics/hd/") or
            name.startswith("assets/graphics/cinematics/runtime/")
        }
        if (
            (set(graphics_paths) | set(derivative_paths))
            != packaged_graphics
        ):
            fail("package graphics file set mismatch")
        mode = archive.getinfo("kilix-fantasy").external_attr >> 16
        if mode & 0o111 == 0:
            fail("package binary is not executable")
        try:
            validate_clean_archive(archive)
        except ReleaseCleanError as exc:
            fail(f"package release-clean validation failed: {exc}")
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
