#!/usr/bin/env python3
"""Print current inventories without importing validators or approving assets."""

from collections import Counter
import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def load(relative: str) -> dict:
    return json.loads((ROOT / relative).read_text(encoding="utf-8"))


def main() -> None:
    rules = load("content/rules.json")
    profiles = load("content/profiles.json")["requirements"]
    graphics = load("assets/graphics/manifest.json")
    records = graphics["atlases"] + graphics["bitmaps"]
    states = rules["presentation"]["asset_states"]
    counts = Counter(record["approval"]["state"] for record in records)
    runtime = [record for record in records if record["approval"]["runtime_loaded"]]
    required = [record for record in runtime if record["approval"]["profile"] == "default"]
    print("Graphics: " + str(len(records)) + " records; " + ", ".join(
        f"{counts[state]} {state}" for state in states
    ))
    print(f"Runtime graphics registry: {len(runtime)} records (not simultaneous residency)")
    approved_runtime = sum(record["approval"]["state"] == "approved" for record in required)
    print(f"Release graphics: {approved_runtime}/{len(required)} runtime default-profile records approved")
    for profile in ("primary", "secondary", "presentation"):
        requirements = [row for row in profiles if row["profile"] == profile]
        tally = Counter(row["status"] for row in requirements)
        print(f"Requirements, {profile}: " + ", ".join(
            f"{tally[state]} {state}" for state in ("done", "partial", "missing")
        ))
    for name in ("game", "cinematics"):
        locale = load(f"content/locales/en-US/{name}.json")
        print(f"Localization, {name}: {len(locale['strings'])} strings")
    goldens = load("content/render-goldens.json")["goldens"]
    approved = sum(row["approval_state"] == "approved" for row in goldens)
    print(f"Presentation goldens: {approved}/{len(goldens)} approved")
    print("Inventory only; run make test and the release checklist for validation.")


if __name__ == "__main__":
    main()
