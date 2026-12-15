#!/usr/bin/env python3
"""Validate the first-party source and packaged release provenance boundary."""

from __future__ import annotations

import argparse
import configparser
from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import subprocess
import sys
from typing import Any, Callable, NoReturn
import zipfile
import zlib


GAME = "kilix-fantasy"
SHA256 = re.compile(r"[0-9a-f]{64}")
GIT_COMMIT = re.compile(r"[0-9a-f]{40}")
DATE = re.compile(r"20[0-9]{2}-[01][0-9]-[0-3][0-9]")
MEDIA_EXTENSIONS = [".png", ".ppm", ".wav"]
FORBIDDEN_EXTENSIONS = [
    ".3ds", ".bin", ".bps", ".chd", ".cia", ".dat", ".dmp", ".gb",
    ".gba", ".gbc", ".ips", ".iso", ".nds", ".nes", ".pak", ".rom",
    ".sav", ".sfc", ".smc", ".state", ".wad", ".xdelta",
]
FORBIDDEN_PATH_COMPONENTS = [
    "dump", "dumps", "extract", "extracted", "reference", "references",
    "research", "rom", "roms",
]
PRIVATE_PATH_ROOTS = ["home", "Users"]
BLOCKED_SIGNATURES = [
    {"id": "cartridge-container", "offset": 0, "hex": "4e45531a"},
    {"id": "disc-container", "offset": 32769, "hex": "4344303031"},
]
DECLARED_MEDIA = {
    "audio_manifest": "assets/audio/core/fantasy/manifest.json",
    "audio_provenance": "assets/audio/source-provenance.json",
    "graphics_manifest": "assets/graphics/manifest.json",
    "graphics_sources": "assets/graphics/source-manifest.json",
    "cinematic_derivatives":
        "assets/graphics/cinematics/derivatives.json",
}
EXPECTED_SUBMODULES = [
    {
        "path": "third_party/kilix-content",
        "url": "https://github.com/itsmygithubacct/kilix-content.git",
    },
    {
        "path": "third_party/kilix-game-sdk",
        "url": "https://github.com/itsmygithubacct/kilix-game-sdk.git",
    },
]
EXPECTED_SDK_LINKS = {
    "third_party/kilix-assets": "kilix-game-sdk/kilix-assets",
    "third_party/kilix-game-kit": "kilix-game-sdk/kilix-game-kit",
    "third_party/kilix-game-tools": "kilix-game-sdk/kilix-game-tools",
    "third_party/kilix-story": "kilix-game-sdk/kilix-story",
    "third_party/kilix-top-down-engine":
        "kilix-game-sdk/kilix-top-down-engine",
    "third_party/kilix-ui": "kilix-game-sdk/kilix-ui",
    "third_party/kilix-world": "kilix-game-sdk/kilix-world",
}
SOURCE_ONLY_LICENSES = [
    "third_party/kilix-content/LICENSE",
    "third_party/kilix-game-tools/LICENSE",
]
MEDIA_ROOTS = [
    "assets/audio/core/fantasy",
    "assets/graphics/atlases",
    "assets/graphics/bitmaps",
    "assets/graphics/cinematics/hd",
    "assets/graphics/cinematics/runtime",
]
FORBIDDEN_EXECUTABLE_OPTIONS = ["--cheat", "--debug", "--grant-all"]
# README screenshots: source-only documentation media rendered by
# `--title-capture` and the presentation captures; never packaged.
DOCUMENTATION_MEDIA_MANIFEST = "docs/screenshots/manifest.json"
DOCUMENTATION_MEDIA_ROOT = "docs/screenshots/"
GRAPHICS_ATLAS_COUNT = 12
# Retained masters, source sheets and historical derivatives under
# assets/graphics/source/. Every record must bind to its declared consumers.
GRAPHICS_SOURCE_COUNT = 569
GRAPHICS_CORE_BITMAPS = 4
GRAPHICS_REGION_BITMAPS = 32
GRAPHICS_BOSS_BITMAPS = 24
GRAPHICS_CINEMATIC_BITMAPS = 11
# PRESENTATION.md painted plates ("painted.<id>" records).
GRAPHICS_PAINTED_BITMAPS = 89
GRAPHICS_BITMAP_COUNT = (
    GRAPHICS_CORE_BITMAPS
    + GRAPHICS_REGION_BITMAPS
    + GRAPHICS_BOSS_BITMAPS
    + GRAPHICS_CINEMATIC_BITMAPS
    + GRAPHICS_PAINTED_BITMAPS
)
LICENSE_MAPPINGS = [
    {
        "source": "third_party/kilix-game-kit/LICENSE",
        "package": "licenses/kilix-game-kit.txt",
    },
    {
        "source": "third_party/kilix-top-down-engine/LICENSE",
        "package": "licenses/kilix-top-down-engine.txt",
    },
    {
        "source": "third_party/kilix-world/LICENSE",
        "package": "licenses/kilix-world.txt",
    },
    {
        "source": "third_party/kilix-assets/LICENSE",
        "package": "licenses/kilix-assets.txt",
    },
    {
        "source": "third_party/kilix-ui/LICENSE",
        "package": "licenses/kilix-ui.txt",
    },
    {
        "source": "third_party/kilix-story/LICENSE",
        "package": "licenses/kilix-story.txt",
    },
    {
        "source":
            "third_party/kilix-game-kit/third_party/kilix-state/LICENSE",
        "package": "licenses/kilix-state.txt",
    },
    {
        "source":
            "third_party/kilix-game-kit/third_party/pcm-mixer/LICENSE",
        "package": "licenses/pcm-mixer.txt",
    },
    {
        "source":
            "third_party/kilix-game-kit/third_party/soft-raster/LICENSE",
        "package": "licenses/soft-raster.txt",
    },
    {
        "source":
            "third_party/kilix-game-kit/third_party/"
            "kitty-terminal-session/LICENSE",
        "package": "licenses/kitty-terminal-session.txt",
    },
    {
        "source":
            "third_party/kilix-game-kit/third_party/"
            "kitty-terminal-session/third_party/kitty-framebuffer/LICENSE",
        "package": "licenses/kitty-framebuffer.txt",
    },
    {
        "source":
            "third_party/kilix-game-kit/third_party/"
            "kitty-terminal-session/third_party/kitty-input/LICENSE",
        "package": "licenses/kitty-input.txt",
    },
    {
        "source":
            "third_party/kilix-game-kit/third_party/"
            "kitty-terminal-session/third_party/kitty-input/third_party/"
            "kitty_keyboard/LICENSE",
        "package": "licenses/kitty-keyboard.txt",
    },
]
CONTENT_ORIGIN = {
    "campaign": "original-project-material-only",
    "code": "original-project-code-and-declared-open-source-dependencies",
    "graphics": "original-project-material-only",
    "audio": "original-procedural-and-cc0-only",
}


class ReleaseCleanError(ValueError):
    """Raised when source or package release policy is violated."""


@dataclass(frozen=True)
class MediaCatalog:
    source: dict[str, str]
    package: dict[str, str]
    audio: int
    graphics: int


@dataclass(frozen=True)
class SourceReport:
    files: int
    media: int
    submodules: int
    licenses: int
    crc32: int


@dataclass(frozen=True)
class PackageReport:
    files: int
    media: int
    licenses: int
    crc32: int


def fail(message: str) -> NoReturn:
    raise ReleaseCleanError(message)


def require(condition: bool, message: str) -> None:
    if not condition:
        fail(message)


def require_keys(value: Any, keys: set[str], label: str) -> dict[str, Any]:
    require(isinstance(value, dict), f"{label} must be an object")
    actual = set(value)
    require(actual == keys, f"{label} keys differ: {sorted(actual ^ keys)}")
    return value


def safe_path(value: Any) -> str:
    require(isinstance(value, str) and value, "release path must be a string")
    path = PurePosixPath(value)
    require(
        not path.is_absolute()
        and path.as_posix() == value
        and "\\" not in value
        and "." not in path.parts
        and ".." not in path.parts
        and all(ord(character) >= 32 and ord(character) != 127
                for character in value),
        f"unsafe release path: {value!r}",
    )
    return value


def require_sha256(value: Any, label: str) -> str:
    require(
        isinstance(value, str) and SHA256.fullmatch(value) is not None,
        f"{label} must be a lowercase SHA-256",
    )
    return value


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def load_json_bytes(data: bytes, label: str) -> dict[str, Any]:
    try:
        document = json.loads(data)
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        fail(f"invalid {label}: {exc}")
    require(isinstance(document, dict), f"{label} must be an object")
    return document


def load_policy(path: Path) -> dict[str, Any]:
    try:
        data = path.read_bytes()
    except OSError as exc:
        fail(f"cannot read release policy: {exc}")
    document = load_json_bytes(data, "release policy")
    validate_policy(document)
    return document


def validate_policy(document: Any) -> dict[str, Any]:
    policy = require_keys(
        document,
        {
            "schema_version", "game", "policy_version", "updated_at",
            "content_origin", "source", "package",
        },
        "release policy",
    )
    require(policy["schema_version"] == 1, "release policy schema must be 1")
    require(policy["game"] == GAME, "release policy game mismatch")
    require(policy["policy_version"] == 1, "release policy version must be 1")
    require(
        isinstance(policy["updated_at"], str)
        and DATE.fullmatch(policy["updated_at"]) is not None,
        "release policy date must be ISO formatted",
    )
    require(
        policy["content_origin"] == CONTENT_ORIGIN,
        "release content-origin policy differs",
    )
    source = require_keys(
        policy["source"],
        {
            "media_extensions", "forbidden_extensions",
            "forbidden_path_components", "private_path_roots",
            "blocked_signatures", "declared_media", "submodules",
            "source_only_licenses",
        },
        "release source policy",
    )
    require(
        source["media_extensions"] == MEDIA_EXTENSIONS,
        "release media extensions differ",
    )
    require(
        source["forbidden_extensions"] == FORBIDDEN_EXTENSIONS,
        "release forbidden extensions differ",
    )
    require(
        source["forbidden_path_components"] == FORBIDDEN_PATH_COMPONENTS,
        "release forbidden path components differ",
    )
    require(
        source["private_path_roots"] == PRIVATE_PATH_ROOTS,
        "release private-path roots differ",
    )
    require(
        source["blocked_signatures"] == BLOCKED_SIGNATURES,
        "release blocked signatures differ",
    )
    require(
        source["declared_media"] == DECLARED_MEDIA,
        "release declared-media paths differ",
    )
    require(
        source["submodules"] == EXPECTED_SUBMODULES,
        "release submodule inventory differs",
    )
    require(
        source["source_only_licenses"] == SOURCE_ONLY_LICENSES,
        "release source-only licenses differ",
    )
    package = require_keys(
        policy["package"],
        {
            "media_roots", "forbidden_executable_options",
            "license_mappings",
        },
        "release package policy",
    )
    require(
        package["media_roots"] == MEDIA_ROOTS,
        "release package media roots differ",
    )
    require(
        package["forbidden_executable_options"] ==
        FORBIDDEN_EXECUTABLE_OPTIONS,
        "release executable option policy differs",
    )
    require(
        package["license_mappings"] == LICENSE_MAPPINGS,
        "release license mappings differ",
    )
    return policy


def _read_json(
    reader: Callable[[str], bytes], path: str, label: str
) -> dict[str, Any]:
    try:
        data = reader(path)
    except (OSError, KeyError) as exc:
        fail(f"cannot read {label}: {path}: {exc}")
    return load_json_bytes(data, label)


def _add_media(
    catalog: dict[str, str], path: Any, digest: Any, label: str
) -> str:
    logical = safe_path(path)
    expected = require_sha256(digest, logical)
    require(
        PurePosixPath(logical).suffix.lower() in MEDIA_EXTENSIONS,
        f"{label} has an unsupported media extension: {logical}",
    )
    prior = catalog.get(logical)
    require(
        prior is None or prior == expected,
        f"conflicting declared media hash: {logical}",
    )
    catalog[logical] = expected
    return logical


def _verify_media(
    reader: Callable[[str], bytes], catalog: dict[str, str]
) -> None:
    for path, expected in catalog.items():
        try:
            actual = sha256(reader(path))
        except (OSError, KeyError) as exc:
            fail(f"declared media is absent: {path}: {exc}")
        require(actual == expected, f"declared media hash mismatch: {path}")


def _documentation_media(
    reader: Callable[[str], bytes],
) -> dict[str, str]:
    document = _read_json(
        reader, DOCUMENTATION_MEDIA_MANIFEST, "documentation media manifest"
    )
    records = document.get("screenshots") if isinstance(document, dict) \
        else None
    require(
        isinstance(records, list) and bool(records),
        "documentation media manifest must list screenshots",
    )
    media: dict[str, str] = {}
    for record in records:
        entry = require_keys(
            record, {"path", "sha256", "capture"}, "documentation screenshot"
        )
        path = _add_media(
            media, entry["path"], entry["sha256"], "documentation screenshot"
        )
        require(
            path.startswith(DOCUMENTATION_MEDIA_ROOT)
            and path.endswith(".png"),
            f"documentation screenshot is outside its root: {path}",
        )
    return media


def _validate_audio(
    manifest: dict[str, Any],
    provenance: dict[str, Any],
) -> dict[str, str]:
    require(manifest.get("schema_version") == 1, "audio schema must be 1")
    artifacts = manifest.get("artifacts")
    require(
        isinstance(artifacts, list) and len(artifacts) == 73,
        "audio artifact inventory must contain 73 records",
    )
    ledger = require_keys(
        provenance,
        {
            "collections", "conversion", "invalid", "inventory", "missing",
            "retrieved_utc", "schema_version", "selection_policy",
            "source_audio_policy", "storage_policy",
        },
        "audio provenance ledger",
    )
    require(ledger["schema_version"] == 1, "audio provenance schema must be 1")
    require(
        ledger["source_audio_policy"] ==
        "CC0 1.0 or public domain only",
        "audio source-license policy differs",
    )
    require(ledger["invalid"] == [], "audio provenance has invalid sources")
    require(ledger["missing"] == [], "audio provenance has missing sources")
    collections = ledger["collections"]
    inventory = ledger["inventory"]
    require(isinstance(collections, list), "audio collections must be a list")
    require(isinstance(inventory, list), "audio inventory must be a list")
    require(
        len(inventory) == len(set(inventory)),
        "audio provenance inventory contains duplicates",
    )
    declared_sources: set[str] = set()
    for position, value in enumerate(collections):
        require(
            isinstance(value, dict),
            f"audio collection {position} must be an object",
        )
        collection = value
        require(
            collection.get("license") == "CC0 1.0",
            "audio collection uses an unapproved license",
        )
        require(
            isinstance(collection.get("author"), str)
            and bool(collection["author"]),
            "audio collection author is absent",
        )
        source_page = collection.get("source_page")
        require(
            isinstance(source_page, str)
            and source_page.startswith("https://"),
            "audio collection source page must use HTTPS",
        )
        files = collection.get("files")
        logical_files = collection.get("logical_files")
        require(
            (isinstance(files, list)) !=
            (isinstance(logical_files, list)),
            "audio collection must declare one source-file form",
        )
        if isinstance(files, list):
            for record in files:
                require(
                    isinstance(record, dict)
                    and isinstance(record.get("file"), str),
                    "audio source file entry is invalid",
                )
                filename = record["file"]
                require(
                    PurePosixPath(filename).name == filename,
                    "audio source filename must be a basename",
                )
                require_sha256(
                    record.get("sha256"),
                    f"audio source {filename}",
                )
                declared_sources.add(
                    "rpg_sound_generator/sources/" + filename
                )
        else:
            require(
                isinstance(collection.get("owner_provenance"), str),
                "audio logical source has no owner ledger",
            )
            for logical in logical_files:
                declared_sources.add(safe_path(logical))
    require(
        set(inventory) == declared_sources,
        "audio source inventory differs from provenance collections",
    )

    manifest_provenance = manifest.get("provenance")
    require(
        isinstance(manifest_provenance, dict)
        and manifest_provenance.get("source_licensing") == "CC0 1.0",
        "audio runtime provenance license differs",
    )
    result: dict[str, str] = {}
    music = 0
    for position, artifact in enumerate(artifacts):
        require(
            isinstance(artifact, dict),
            f"audio artifact {position} must be an object",
        )
        relative = safe_path(artifact.get("file"))
        require(relative.endswith(".wav"), "audio artifact must be WAV")
        path = "assets/audio/core/fantasy/" + relative
        _add_media(result, path, artifact.get("sha256"), "audio artifact")
        sources = artifact.get("sources")
        require(
            isinstance(sources, list)
            and all(isinstance(item, str) for item in sources),
            f"audio artifact sources are invalid: {path}",
        )
        require(
            set(sources) <= declared_sources,
            f"audio artifact has undeclared sources: {path}",
        )
        if artifact.get("group") == "music":
            require(
                artifact.get("procedural_only") is True
                and sources == []
                and artifact.get("loop") is True,
                f"music provenance is incomplete: {path}",
            )
            music += 1
    require(music == 8, "audio music provenance must cover eight tracks")
    return result


SOURCE_LINEAGE_KEYS = {
    "origin_project",
    "origin_path",
    "origin_sha256",
    "relationship",
    "note",
}
SOURCE_LINEAGE_RELATIONSHIPS = {"byte-identical-import"}


def _validate_source_lineage(
    path: str, digest: str, lineage: Any
) -> None:
    """Check a cross-project origin recorded against a vendored source file.

    A graphics source may be imported from another project of the same owner
    (the Kilix Land cast sheets are).  Release packaging still resolves every
    shipped pixel through the in-tree copy, so the lineage is additional
    provenance rather than a second edge in the media graph: it names the
    origin project, the path inside that project, and the digest that must
    match the vendored bytes for a byte-identical import.
    """
    if isinstance(lineage, dict) and lineage.get("relationship") == "original-generated-master":
        entry = require_keys(lineage, {"relationship", "generator", "prompt", "prompt_sha256"},
                             f"generated graphics source lineage: {path}")
        require(entry["generator"] == "OpenAI image generation",
                f"generated graphics source has no declared generator: {path}")
        prompt = safe_path(entry["prompt"])
        require(prompt.startswith("assets/graphics/source/") and prompt.endswith(".txt"),
                f"generated graphics prompt is outside its source root: {path}")
        require_sha256(entry["prompt_sha256"], f"generated graphics prompt: {path}")
        return
    entry = require_keys(
        lineage, SOURCE_LINEAGE_KEYS, f"graphics source lineage: {path}"
    )
    require(
        isinstance(entry["origin_project"], str)
        and bool(entry["origin_project"])
        and "/" not in entry["origin_project"],
        f"graphics source lineage names no origin project: {path}",
    )
    safe_path(entry["origin_path"])
    require_sha256(
        entry["origin_sha256"], f"graphics source lineage: {path}"
    )
    require(
        entry["relationship"] in SOURCE_LINEAGE_RELATIONSHIPS,
        f"graphics source lineage relationship is unknown: {path}",
    )
    require(
        isinstance(entry["note"], str) and bool(entry["note"].strip()),
        f"graphics source lineage records no explanation: {path}",
    )
    if entry["relationship"] == "byte-identical-import":
        require(
            entry["origin_sha256"] == digest,
            f"graphics source lineage claims a byte-identical import but "
            f"the digests differ: {path}",
        )


def _validate_graphics(
    manifest: dict[str, Any],
    source_manifest: dict[str, Any],
    derivatives: dict[str, Any],
) -> tuple[dict[str, str], dict[str, str]]:
    require(
        manifest.get("schema_version") == 1
        and manifest.get("game") == GAME,
        "graphics manifest identity mismatch",
    )
    provenance = manifest.get("provenance")
    require(
        isinstance(provenance, dict)
        and provenance.get("clean_room") is True
        and provenance.get("copyrighted_game_assets_used_as_references")
        is False,
        "graphics provenance is incomplete",
    )
    source_document = require_keys(
        source_manifest,
        {"schema_version", "game", "provenance", "assets"},
        "graphics source manifest",
    )
    require(
        source_document["schema_version"] == 1
        and source_document["game"] == GAME,
        "graphics source manifest identity mismatch",
    )
    source_provenance = source_document["provenance"]
    require(
        source_provenance == {
            "original_project_material_only": True,
            "runtime_package_includes_sources": False,
        },
        "graphics source provenance differs",
    )
    source_records = source_document["assets"]
    require(
        isinstance(source_records, list)
        and len(source_records) == GRAPHICS_SOURCE_COUNT,
        f"graphics source inventory must contain "
        f"{GRAPHICS_SOURCE_COUNT} records",
    )
    source_media: dict[str, str] = {}
    source_edges: dict[str, list[str]] = {}
    for record in source_records:
        require(
            isinstance(record, dict), "graphics source asset must be an object"
        )
        lineage = record.get("lineage")
        entry = require_keys(
            {key: value for key, value in record.items() if key != "lineage"},
            {"path", "sha256", "used_by"},
            "graphics source asset",
        )
        path = _add_media(
            source_media, entry["path"], entry["sha256"],
            "graphics source asset",
        )
        require(
            path.startswith("assets/graphics/source/"),
            f"graphics source path is outside its root: {path}",
        )
        if lineage is not None:
            _validate_source_lineage(path, entry["sha256"], lineage)
        targets = entry["used_by"]
        require(
            isinstance(targets, list)
            and bool(targets)
            and len(targets) == len(set(targets)),
            f"graphics source lineage is invalid: {path}",
        )
        source_edges[path] = [safe_path(target) for target in targets]

    atlases = manifest.get("atlases")
    bitmaps = manifest.get("bitmaps")
    require(
        isinstance(atlases, list) and len(atlases) == GRAPHICS_ATLAS_COUNT,
        f"graphics atlas inventory must contain "
        f"{GRAPHICS_ATLAS_COUNT} records",
    )
    require(
        isinstance(bitmaps, list) and len(bitmaps) == GRAPHICS_BITMAP_COUNT,
        f"graphics bitmap inventory must contain "
        f"{GRAPHICS_BITMAP_COUNT} records",
    )
    packaged: dict[str, str] = {}
    atlas_outputs: set[str] = set()
    for atlas in atlases:
        require(isinstance(atlas, dict), "graphics atlas entry is invalid")
        output = _add_media(
            packaged, atlas.get("path"), atlas.get("sha256"),
            "graphics atlas",
        )
        source = safe_path(atlas.get("source"))
        require(
            source in source_edges and output in source_edges[source],
            f"graphics atlas source lineage differs: {output}",
        )
        atlas_outputs.add(output)

    # Enemy triplets can predate a repaint of their named battle sheet.
    # Only catalog historical sheets pinned by a recorded import. They
    # remain source media and must never be copied into the runtime ZIP.
    for atlas in atlases:
        if atlas.get("id") != "enemies-painted":
            continue
        derivation = atlas.get("derivation")
        require(isinstance(derivation, dict), "missing enemy atlas derivation")
        reports = derivation.get("authored_identities")
        require(isinstance(reports, list) and bool(reports), "missing enemy identities")
        for report in reports:
            require(isinstance(report, dict), "invalid enemy identity")
            if report.get("method") != "painted-cast-triplet":
                continue
            sheet = safe_path(report.get("via_atlas"))
            require(
                sheet == "assets/graphics/atlases/painted-battle.png"
                and sheet in atlas_outputs,
                "recurring enemy has an unknown battle sheet",
            )
            digest = require_sha256(report.get("via_atlas_sha256"), sheet)
            if digest != packaged[sheet]:
                _add_media(
                    source_media, f"tools/derivations/{digest}.png",
                    digest, "recurring enemy battle sheet",
                )
    for bitmap in bitmaps:
        require(isinstance(bitmap, dict), "graphics bitmap entry is invalid")
        _add_media(
            packaged, bitmap.get("png"), bitmap.get("sha256_png"),
            "graphics bitmap",
        )
        _add_media(
            packaged, bitmap.get("ppm"), bitmap.get("sha256_ppm"),
            "graphics bitmap",
        )

    def reaches_output(path: str, visiting: set[str]) -> bool:
        require(path not in visiting, "graphics source lineage contains a cycle")
        next_visiting = visiting | {path}
        targets = source_edges[path]
        for target in targets:
            if target in packaged:
                continue
            require(
                target in source_edges,
                f"graphics source lineage target is undeclared: {target}",
            )
            require(
                reaches_output(target, next_visiting),
                f"graphics source lineage is incomplete: {path}",
            )
        return True

    for source in source_edges:
        reaches_output(source, set())

    require(
        derivatives.get("schema_version") == 1
        and derivatives.get("game") == GAME,
        "cinematic derivative identity mismatch",
    )
    derivative_provenance = derivatives.get("provenance")
    require(
        derivative_provenance == {
            "original_project_material_only": True,
            "source_masters_packaged": False,
        },
        "cinematic derivative provenance differs",
    )
    scenes = derivatives.get("scenes")
    require(
        isinstance(scenes, list) and len(scenes) == 11,
        "cinematic derivative inventory must contain eleven scenes",
    )
    derivatives_media: dict[str, str] = {}
    for scene in scenes:
        require(isinstance(scene, dict), "cinematic derivative is invalid")
        source_filename = scene.get("source_filename")
        require(
            isinstance(source_filename, str)
            and PurePosixPath(source_filename).name == source_filename
            and source_filename.endswith(".png"),
            "cinematic source filename is invalid",
        )
        require_sha256(
            scene.get("source_sha256"),
            f"cinematic source {source_filename}",
        )
        for variant in ("hd", "runtime"):
            record = scene.get(variant)
            require(
                isinstance(record, dict),
                f"cinematic {variant} derivative is invalid",
            )
            _add_media(
                derivatives_media,
                record.get("png"),
                record.get("sha256_png"),
                "cinematic derivative",
            )
        runtime = scene["runtime"]
        _add_media(
            derivatives_media,
            runtime.get("ppm"),
            runtime.get("sha256_ppm"),
            "cinematic derivative",
        )
    for path, expected in derivatives_media.items():
        if "/runtime/" in path:
            require(
                packaged.get(path) == expected,
                f"cinematic runtime hash differs from graphics manifest: {path}",
            )
        prior = packaged.get(path)
        require(
            prior is None or prior == expected,
            f"cinematic derivative hash conflicts: {path}",
        )
        packaged[path] = expected
    source_media.update(packaged)
    return source_media, packaged


def collect_media_catalog(
    policy: dict[str, Any],
    reader: Callable[[str], bytes],
    *,
    verify_source_media: bool,
) -> MediaCatalog:
    validate_policy(policy)
    paths = policy["source"]["declared_media"]
    audio_manifest = _read_json(
        reader, paths["audio_manifest"], "audio manifest"
    )
    audio_provenance = _read_json(
        reader, paths["audio_provenance"], "audio provenance"
    )
    graphics_manifest = _read_json(
        reader, paths["graphics_manifest"], "graphics manifest"
    )
    graphics_sources = _read_json(
        reader, paths["graphics_sources"], "graphics source manifest"
    )
    derivatives = _read_json(
        reader, paths["cinematic_derivatives"],
        "cinematic derivatives",
    )
    audio = _validate_audio(audio_manifest, audio_provenance)
    source_graphics, package_graphics = _validate_graphics(
        graphics_manifest, graphics_sources, derivatives
    )
    source_media = dict(audio)
    source_media.update(source_graphics)
    if verify_source_media:
        source_media.update(_documentation_media(reader))
    package_media = dict(audio)
    package_media.update(package_graphics)
    if verify_source_media:
        _verify_media(reader, source_media)
        for record in graphics_sources["assets"]:
            lineage = record.get("lineage", {})
            if lineage.get("relationship") == "original-generated-master":
                require(sha256(reader(lineage["prompt"])) == lineage["prompt_sha256"],
                        f"generated graphics prompt checksum differs: {record['path']}")
    else:
        _verify_media(reader, package_media)
    return MediaCatalog(
        source=source_media,
        package=package_media,
        audio=len(audio),
        graphics=len(package_graphics),
    )


def _path_policy(path: str, policy: dict[str, Any]) -> None:
    safe_path(path)
    source = policy["source"]
    suffix = PurePosixPath(path).suffix.lower()
    require(
        suffix not in source["forbidden_extensions"],
        f"forbidden release extension: {path}",
    )
    forbidden = {
        component.casefold()
        for component in source["forbidden_path_components"]
    }
    require(
        not any(part.casefold() in forbidden
                for part in PurePosixPath(path).parts),
        f"forbidden release path component: {path}",
    )


def _blocked_signature(
    data: bytes, policy: dict[str, Any]
) -> str | None:
    for signature in policy["source"]["blocked_signatures"]:
        marker = bytes.fromhex(signature["hex"])
        offset = signature["offset"]
        if data[offset:offset + len(marker)] == marker:
            return signature["id"]
    return None


def _private_path_in_text(
    text: str, policy: dict[str, Any]
) -> bool:
    roots = "|".join(
        re.escape(value)
        for value in policy["source"]["private_path_roots"]
    )
    unix = re.compile(
        rf"(?i)(?:^|[^A-Za-z0-9])/(?:{roots})/"
        r"[A-Za-z0-9._-]+"
    )
    windows = re.compile(
        rf"(?i)(?:^|[^A-Za-z0-9])[A-Za-z]:[\\/](?:{roots})[\\/]"
        r"[A-Za-z0-9._-]+"
    )
    components = "|".join(
        re.escape(value)
        for value in policy["source"]["forbidden_path_components"]
    )
    relative = re.compile(
        rf"(?i)(?:~|\.\.?)[\\/]+"
        rf"(?:[^\\/\s\"']+[\\/]+)*(?:{components})(?:[\\/]|$)"
    )
    return bool(
        unix.search(text)
        or windows.search(text)
        or relative.search(text)
    )


def _candidate_files(root: Path) -> tuple[list[str], dict[str, tuple[str, str]]]:
    try:
        candidates = subprocess.run(
            [
                "git", "-C", str(root), "ls-files", "--cached", "--others",
                "--exclude-standard", "-z",
            ],
            check=True,
            capture_output=True,
        ).stdout
        staged = subprocess.run(
            ["git", "-C", str(root), "ls-files", "--stage", "-z"],
            check=True,
            capture_output=True,
        ).stdout
    except (OSError, subprocess.CalledProcessError) as exc:
        fail(f"cannot inspect source inventory: {exc}")
    paths = [
        os.fsdecode(value)
        for value in candidates.split(b"\0")
        if value
    ]
    modes: dict[str, tuple[str, str]] = {}
    for record in staged.split(b"\0"):
        if not record:
            continue
        metadata, separator, raw_path = record.partition(b"\t")
        require(bool(separator), "invalid Git index entry")
        fields = metadata.split()
        require(len(fields) == 3, "invalid Git index metadata")
        mode = fields[0].decode("ascii")
        digest = fields[1].decode("ascii")
        stage = fields[2].decode("ascii")
        require(stage == "0", "unmerged source index entry")
        modes[os.fsdecode(raw_path)] = (mode, digest)
    return paths, modes


def _source_reader(root: Path) -> Callable[[str], bytes]:
    resolved_root = root.resolve(strict=True)

    def read(path: str) -> bytes:
        logical = safe_path(path)
        candidate = resolved_root / logical
        try:
            require(
                not candidate.is_symlink() and candidate.is_file(),
                f"source file is absent or not regular: {logical}",
            )
            resolved = candidate.resolve(strict=True)
            resolved.relative_to(resolved_root)
            return resolved.read_bytes()
        except (OSError, ValueError) as exc:
            fail(f"cannot read source file {logical}: {exc}")

    return read


def _gitmodules(root: Path) -> dict[str, str]:
    parser = configparser.ConfigParser()
    try:
        with (root / ".gitmodules").open(
            "r", encoding="utf-8"
        ) as stream:
            parser.read_file(stream)
    except (OSError, configparser.Error) as exc:
        fail(f"cannot parse .gitmodules: {exc}")
    result: dict[str, str] = {}
    for section in parser.sections():
        require(
            section.startswith("submodule "),
            f"unexpected .gitmodules section: {section}",
        )
        path = safe_path(parser.get(section, "path"))
        url = parser.get(section, "url")
        require(path not in result, f"duplicate submodule path: {path}")
        result[path] = url
    return result


def _inventory_crc(
    policy: dict[str, Any],
    media: dict[str, str],
    identities: dict[str, str],
) -> int:
    report = bytearray(
        json.dumps(
            policy, sort_keys=True, separators=(",", ":")
        ).encode("utf-8")
    )
    report.extend(b"\0")
    for path, digest in sorted(media.items()):
        report.extend(path.encode("utf-8"))
        report.extend(b"\0")
        report.extend(digest.encode("ascii"))
        report.extend(b"\0")
    for path, digest in sorted(identities.items()):
        report.extend(path.encode("utf-8"))
        report.extend(b"\0")
        report.extend(digest.encode("ascii"))
        report.extend(b"\0")
    return zlib.crc32(report) & 0xFFFFFFFF


def validate_source(
    root: Path, policy: dict[str, Any]
) -> SourceReport:
    validate_policy(policy)
    try:
        resolved_root = root.resolve(strict=True)
    except OSError as exc:
        fail(f"cannot resolve source root: {exc}")
    reader = _source_reader(resolved_root)
    catalog = collect_media_catalog(
        policy, reader, verify_source_media=True
    )
    paths, modes = _candidate_files(resolved_root)
    require(
        len(paths) == len(set(paths)),
        "source inventory contains duplicate paths",
    )
    expected_submodules = {
        record["path"]: record["url"]
        for record in policy["source"]["submodules"]
    }
    require(
        _gitmodules(resolved_root) == expected_submodules,
        "source submodule URLs differ from release policy",
    )
    indexed_submodules = {
        path: digest
        for path, (mode, digest) in modes.items()
        if mode == "160000"
    }
    require(
        set(indexed_submodules) == set(expected_submodules),
        "source submodule index differs from release policy",
    )
    require(
        all(GIT_COMMIT.fullmatch(digest) is not None
            for digest in indexed_submodules.values()),
        "source submodule commit is invalid",
    )
    indexed_links = {
        path
        for path, (mode, _) in modes.items()
        if mode == "120000"
    }
    require(
        indexed_links == set(EXPECTED_SDK_LINKS),
        "source SDK links differ",
    )

    regular: list[str] = []
    actual_media: set[str] = set()
    for path in paths:
        _path_policy(path, policy)
        if path in expected_submodules:
            continue
        if path in EXPECTED_SDK_LINKS:
            candidate = resolved_root / path
            require(
                candidate.is_symlink()
                and os.readlink(candidate) == EXPECTED_SDK_LINKS[path],
                f"source SDK link target differs: {path}",
            )
            try:
                candidate.resolve(strict=True).relative_to(resolved_root)
            except (OSError, ValueError) as exc:
                fail(f"source SDK link escapes the source root: {path}: {exc}")
            continue
        mode = modes.get(path, ("100644", ""))[0]
        require(
            mode in {"100644", "100755"},
            f"source entry has a forbidden file mode: {path}",
        )
        candidate = resolved_root / path
        require(
            not candidate.is_symlink() and candidate.is_file(),
            f"source entry is absent or not regular: {path}",
        )
        regular.append(path)
        if PurePosixPath(path).suffix.lower() in MEDIA_EXTENSIONS:
            actual_media.add(path)
    require(
        actual_media == set(catalog.source),
        "source media set differs from declared media",
    )

    for path in regular:
        data = reader(path)
        signature = _blocked_signature(data, policy)
        require(
            signature is None,
            f"blocked binary signature {signature}: {path}",
        )
        if path in actual_media:
            continue
        try:
            text = data.decode("utf-8")
        except UnicodeDecodeError:
            fail(f"undeclared opaque source file: {path}")
        require(
            not _private_path_in_text(text, policy),
            f"private or source-only path leaked into public source: {path}",
        )

    main_source = reader("src/main.c")
    for option in policy["package"]["forbidden_executable_options"]:
        require(
            option.encode("ascii") not in main_source,
            f"forbidden release option is exposed by the runtime: {option}",
        )

    license_paths = {
        "LICENSE",
        *policy["source"]["source_only_licenses"],
        *(mapping["source"]
          for mapping in policy["package"]["license_mappings"]),
    }
    license_hashes: dict[str, str] = {}
    for path in license_paths:
        data = reader(path)
        require(bool(data.strip()), f"source license is empty: {path}")
        license_hashes[path] = sha256(data)
    identities = {
        **{f"submodule:{path}": digest
           for path, digest in indexed_submodules.items()},
        **{f"license:{path}": digest
           for path, digest in license_hashes.items()},
    }
    return SourceReport(
        files=len(paths),
        media=len(catalog.source),
        submodules=len(indexed_submodules),
        licenses=len(license_paths),
        crc32=_inventory_crc(policy, catalog.source, identities),
    )


def _archive_reader(
    archive: zipfile.ZipFile,
) -> Callable[[str], bytes]:
    def read(path: str) -> bytes:
        logical = safe_path(path)
        try:
            return archive.read(logical)
        except KeyError as exc:
            fail(f"package file is absent: {logical}: {exc}")

    return read


def validate_archive(
    archive: zipfile.ZipFile,
    *,
    expected_policy: dict[str, Any] | None = None,
    source_root: Path | None = None,
) -> PackageReport:
    listed = archive.namelist()
    require(
        len(listed) == len(set(listed)),
        "package contains duplicate paths",
    )
    reader = _archive_reader(archive)
    packaged_policy = _read_json(
        reader, "content/release-clean.json", "packaged release policy"
    )
    validate_policy(packaged_policy)
    if expected_policy is not None:
        validate_policy(expected_policy)
        require(
            packaged_policy == expected_policy,
            "packaged release policy differs from source",
        )
    for path in listed:
        _path_policy(path, packaged_policy)
    catalog = collect_media_catalog(
        packaged_policy, reader, verify_source_media=False
    )
    actual_media = {
        path for path in listed
        if PurePosixPath(path).suffix.lower() in MEDIA_EXTENSIONS
    }
    require(
        actual_media == set(catalog.package),
        "package media set differs from declared media",
    )
    for path in catalog.package:
        require(
            any(
                path == root or path.startswith(root + "/")
                for root in packaged_policy["package"]["media_roots"]
            ),
            f"package media lies outside an approved root: {path}",
        )

    for path in listed:
        data = reader(path)
        signature = _blocked_signature(data, packaged_policy)
        require(
            signature is None,
            f"blocked binary signature {signature}: {path}",
        )
        if path in actual_media or path == GAME:
            continue
        try:
            text = data.decode("utf-8")
        except UnicodeDecodeError:
            fail(f"undeclared opaque package file: {path}")
        require(
            not _private_path_in_text(text, packaged_policy),
            f"private or source-only path leaked into package: {path}",
        )
    executable = reader(GAME)
    for option in packaged_policy["package"]["forbidden_executable_options"]:
        require(
            option.encode("ascii") not in executable,
            f"forbidden release option is present in package: {option}",
        )

    mapping = packaged_policy["package"]["license_mappings"]
    expected_licenses = {
        item["package"] for item in mapping
    }
    actual_licenses = {
        path for path in listed if path.startswith("licenses/")
    }
    require(
        actual_licenses == expected_licenses,
        "package license inventory differs from release policy",
    )
    license_hashes: dict[str, str] = {}
    root_license = reader("LICENSE")
    require(bool(root_license.strip()), "package project license is empty")
    license_hashes["LICENSE"] = sha256(root_license)
    source_reader = _source_reader(source_root) if source_root else None
    if source_reader is not None:
        require(
            root_license == source_reader("LICENSE"),
            "package project license differs from source",
        )
    for item in mapping:
        data = reader(item["package"])
        require(
            bool(data.strip()),
            f"package license is empty: {item['package']}",
        )
        if source_reader is not None:
            require(
                data == source_reader(item["source"]),
                f"package license differs from source: {item['package']}",
            )
        license_hashes[item["package"]] = sha256(data)
    identities = {
        f"license:{path}": digest
        for path, digest in license_hashes.items()
    }
    return PackageReport(
        files=len(listed),
        media=len(catalog.package),
        licenses=len(expected_licenses) + 1,
        crc32=_inventory_crc(packaged_policy, catalog.package, identities),
    )


def validate_archive_path(
    archive_path: Path,
    *,
    expected_policy: dict[str, Any] | None = None,
    source_root: Path | None = None,
) -> PackageReport:
    try:
        archive = zipfile.ZipFile(archive_path)
    except (OSError, zipfile.BadZipFile) as exc:
        fail(f"cannot open release archive: {exc}")
    with archive:
        return validate_archive(
            archive,
            expected_policy=expected_policy,
            source_root=source_root,
        )


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("policy", type=Path)
    parser.add_argument("--source-root", required=True, type=Path)
    parser.add_argument("--archive", type=Path)
    args = parser.parse_args()
    try:
        policy = load_policy(args.policy)
        source = validate_source(args.source_root, policy)
        if args.archive is None:
            print(
                "PASS release-clean "
                f"source-files={source.files} source-media={source.media} "
                f"submodules={source.submodules} licenses={source.licenses} "
                f"hash={source.crc32:08x}"
            )
            return 0
        package = validate_archive_path(
            args.archive,
            expected_policy=policy,
            source_root=args.source_root,
        )
    except ReleaseCleanError as exc:
        print(f"release-clean validation failed: {exc}", file=sys.stderr)
        return 1
    print(
        "PASS release-clean "
        f"source-files={source.files} source-media={source.media} "
        f"package-files={package.files} package-media={package.media} "
        f"submodules={source.submodules} "
        f"licenses={source.licenses}/{package.licenses} "
        f"hash={source.crc32:08x}/{package.crc32:08x}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
