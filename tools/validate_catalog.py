#!/usr/bin/env python3
"""Validate this game's local kilix-content catalog fragment."""

from pathlib import Path
import sys

from kilix_content import Catalog


def main() -> int:
    if len(sys.argv) != 3:
        raise SystemExit("usage: validate_catalog.py CATALOG GAME_ID")
    catalog = Catalog.load(Path(sys.argv[1]))
    entry = catalog.require(sys.argv[2])
    if entry.kind != "game" or entry.binary != sys.argv[2]:
        raise SystemExit("catalog entry does not describe the game binary")
    if entry.launch_mode != "terminal" or "kitty-graphics" not in entry.capabilities:
        raise SystemExit("catalog entry is missing its terminal capabilities")
    print(f"PASS catalog id={entry.content_id} mode={entry.launch_mode}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
