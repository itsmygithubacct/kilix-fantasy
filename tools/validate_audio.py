#!/usr/bin/env python3
"""Validate generated WAV checksums and the bundled CC0 source ledger."""

from hashlib import sha256
import json
from pathlib import Path, PurePosixPath
import sys


def load(path: Path) -> dict:
    with path.open(encoding="utf-8") as stream:
        value = json.load(stream)
    if not isinstance(value, dict):
        raise SystemExit(f"{path}: expected a JSON object")
    return value


def digest(path: Path) -> str:
    result = sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            result.update(block)
    return result.hexdigest()


def main() -> int:
    if len(sys.argv) != 3:
        raise SystemExit("usage: validate_audio.py MANIFEST SOURCE_LEDGER")
    manifest_path = Path(sys.argv[1])
    ledger_path = Path(sys.argv[2])
    manifest = load(manifest_path)
    ledger = load(ledger_path)
    artifacts = manifest.get("artifacts")
    collections = ledger.get("collections")
    if manifest.get("schema_version") != 1 or not isinstance(artifacts, list):
        raise SystemExit("invalid generated-audio manifest")
    if manifest.get("source_licensing") != "CC0 1.0":
        raise SystemExit("generated-audio manifest is not CC0-only")
    if ledger.get("schema_version") != 1 or not isinstance(collections, list):
        raise SystemExit("invalid audio source ledger")
    if ledger.get("missing") or ledger.get("invalid"):
        raise SystemExit("audio source ledger reports unresolved inputs")
    for collection in collections:
        if collection.get("license") not in ("CC0", "CC0 1.0", "Public Domain"):
            raise SystemExit("audio source ledger contains a non-CC0 source")
        source_page = str(collection.get("source_page", ""))
        owner = PurePosixPath(str(collection.get("owner_provenance", "")))
        owner_is_safe = (
            str(owner) not in ("", ".")
            and not owner.is_absolute()
            and ".." not in owner.parts
            and owner.name == "provenance.json"
        )
        if not source_page.startswith("https://") and not owner_is_safe:
            raise SystemExit("audio source ledger has no URL or owning ledger")
    foley = 0
    for artifact in artifacts:
        relative = PurePosixPath(artifact.get("file", ""))
        if relative.is_absolute() or ".." in relative.parts or relative.suffix != ".wav":
            raise SystemExit(f"unsafe audio artifact path: {relative}")
        path = manifest_path.parent.joinpath(*relative.parts)
        if digest(path) != artifact.get("sha256"):
            raise SystemExit(f"audio checksum mismatch: {relative}")
        sources = artifact.get("sources")
        if not isinstance(sources, list) or any(not isinstance(item, str) for item in sources):
            raise SystemExit(f"invalid source list: {relative}")
        if sources:
            foley += 1
    print(
        f"PASS audio-manifest wavs={len(artifacts)} "
        f"foley={foley} collections={len(collections)}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
