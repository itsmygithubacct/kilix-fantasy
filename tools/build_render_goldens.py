#!/usr/bin/env python3
"""Materialise the capture artifacts that content/render-goldens.json declares.

`kilix-fantasy --proving-slice-capture` writes raw PPMs plus an informational
candidates.json.  Contract section 19 asks each golden row for an exact 1x PNG,
an integer-scaled qualification PNG, and a palette/value report.  This tool
converts the captures the game just produced into exactly the files the ledger
names, and fails loudly when the ledger and the captures disagree.

It never writes a checksum, an approval state, a reviewer, or a date anywhere.
Contract section 7.4 forbids freezing a render golden before visual approval,
and content/rules.json presentation.evidence_policy asserts the same, so the
observed CRCs stay where the game left them: in the gitignored build tree.
"""

from __future__ import annotations

import argparse
import io
import json
from pathlib import Path
import sys
from typing import Any

from PIL import Image


# Harness variant name -> the ledger field that names its artifact.  "exact-1x"
# and "integer-4x" are the two mandatory captures of section 19; the rest are
# the "normal, grayscale, and relevant access variant" clause and are named
# through capture.variant_pngs.
NATIVE_VARIANT = "exact-1x"
SCALED_VARIANT = "integer-4x"
LEDGER_VARIANTS = {
    "grayscale": "grayscale",
    "high-contrast": "high-contrast",
    "large-text": "large-text",
    "reduced-flash": "reduced-flash",
}
# Captured, but not a section 19 access variant: it is the second half of the
# spec 10.5 reveal pair for G-V1-11.  The ledger records it in notes, not in
# the variants array, so it must not silently become an approval artifact.
PAIRED_VARIANTS = {"text-revealed"}


class GoldenBuildError(RuntimeError):
    """The captures on disk do not match the ledger that describes them."""


def require(condition: bool, message: str) -> None:
    if not condition:
        raise GoldenBuildError(message)


def load_json(path: Path) -> Any:
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except OSError as exc:
        raise GoldenBuildError(f"cannot read {path}: {exc}") from exc
    except json.JSONDecodeError as exc:
        raise GoldenBuildError(f"invalid JSON in {path}: {exc}") from exc


def read_ppm(path: Path) -> Image.Image:
    try:
        with Image.open(path) as image:
            return image.convert("RGB")
    except OSError as exc:
        raise GoldenBuildError(f"cannot read capture {path}: {exc}") from exc


def write_png(image: Image.Image, path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    buffer = io.BytesIO()
    image.save(buffer, format="PNG", compress_level=9, optimize=False)
    path.write_bytes(buffer.getvalue())


def luma(pixel: tuple[int, int, int]) -> int:
    """The same 54/183/19 weighting the C grayscale capture uses."""
    return (54 * pixel[0] + 183 * pixel[1] + 19 * pixel[2]) >> 8


def palette_report(
    identifier: str, scene: str, image: Image.Image, sources: dict[str, str]
) -> dict[str, Any]:
    """The section 19 palette/value report.

    Section 3.2 is explicit that a palette count under budget is not visual
    approval, so this report carries no verdict: it is a measurement a visual
    reviewer reads, and it says so.
    """
    pixels = image.width * image.height
    # Bound the counting table by the frame's possible number of colors.
    colors = image.getcolors(maxcolors=min(pixels, 1 << 24)) or []
    buckets = [0] * 8
    for count, pixel in colors:
        buckets[min(luma(pixel) // 32, 7)] += count
    return {
        "id": identifier,
        "scene": scene,
        "width": image.width,
        "height": image.height,
        "unique_colors": len(colors),
        "value_histogram_eighths": buckets,
        "value_coverage_eighths": [
            round(bucket / pixels, 5) for bucket in buckets
        ],
        "sources": sources,
        "approval_state": "candidate",
        "human_approved": False,
        "note": (
            "Measurement only. Spec 3.2: a palette count being under budget "
            "cannot mark a visual requirement complete. Asset authoring and "
            "approval states are recorded separately in the graphics manifest."
        ),
    }


def index_captures(manifest: Any) -> dict[str, dict[str, dict[str, Any]]]:
    require(isinstance(manifest, dict), "candidates manifest must be an object")
    captures = manifest.get("captures")
    require(isinstance(captures, list) and captures,
            "candidates manifest carries no captures")
    by_id: dict[str, dict[str, dict[str, Any]]] = {}
    for row in captures:
        require(isinstance(row, dict), "candidate capture must be an object")
        for key in ("id", "slug", "variant", "file"):
            require(isinstance(row.get(key), str) and row[key],
                    f"candidate capture is missing {key}")
        require(
            row.get("human_approved") is False
            and row.get("approval_state") == "candidate",
            f"candidate {row['id']} {row['variant']} is not a candidate",
        )
        variants = by_id.setdefault(row["id"], {})
        require(row["variant"] not in variants,
                f"candidate {row['id']} repeats variant {row['variant']}")
        variants[row["variant"]] = row
    return by_id


def build_row(
    entry: dict[str, Any],
    captured: dict[str, dict[str, Any]],
    source_dir: Path,
    root: Path,
) -> list[str]:
    identifier = entry["id"]
    scene = entry["scene"]
    capture = entry["capture"]
    written: list[str] = []
    sources: dict[str, str] = {}

    def emit(variant: str, declared: str) -> Image.Image:
        require(
            variant in captured,
            f"{identifier} declares {variant} but the harness captured "
            f"{sorted(captured)}",
        )
        image = read_ppm(source_dir / captured[variant]["file"])
        require(
            declared.endswith(".png"),
            f"{identifier} {variant} artifact must be a PNG",
        )
        require(
            declared.startswith(root.as_posix() + "/"),
            f"{identifier} {variant} artifact is not under {root.as_posix()}",
        )
        # The ledger path is already repo-relative; joining it onto root
        # again would bury the artifacts under a duplicated prefix.
        write_png(image, Path(declared))
        written.append(declared)
        sources[variant] = f"{source_dir.as_posix()}/{captured[variant]['file']}"
        return image

    native = emit(NATIVE_VARIANT, capture["native_png"])
    scaled = emit(SCALED_VARIANT, capture["scaled_png"])
    require(
        scaled.width == native.width * capture["scale"]
        and scaled.height == native.height * capture["scale"],
        f"{identifier} scaled capture is {scaled.width}x{scaled.height}, "
        f"not {capture['scale']}x of {native.width}x{native.height}",
    )

    declared_variants = list(entry["variants"])
    require(
        declared_variants and declared_variants[0] == "standard",
        f"{identifier} must declare standard first",
    )
    variant_pngs = capture["variant_pngs"]
    require(
        set(variant_pngs) == set(declared_variants[1:]),
        f"{identifier} variant_pngs {sorted(variant_pngs)} do not match "
        f"variants {sorted(declared_variants[1:])}",
    )
    for variant, declared in sorted(variant_pngs.items()):
        require(
            variant in LEDGER_VARIANTS,
            f"{identifier} declares unsupported variant {variant}",
        )
        emit(variant, declared)

    extra = set(captured) - {NATIVE_VARIANT, SCALED_VARIANT} \
        - set(declared_variants[1:]) - PAIRED_VARIANTS
    require(
        not extra,
        f"{identifier} captured {sorted(extra)} but the ledger does not "
        f"declare it; an undeclared capture must not become evidence",
    )
    for variant in sorted(PAIRED_VARIANTS & set(captured)):
        declared = f"{root.as_posix()}/{identifier}-{scene}-revealed.png"
        write_png(read_ppm(source_dir / captured[variant]["file"]),
                  Path(declared))
        written.append(declared)
        sources[variant] = \
            f"{source_dir.as_posix()}/{captured[variant]['file']}"

    report = Path(capture["palette_report"])
    report.parent.mkdir(parents=True, exist_ok=True)
    report.write_text(
        json.dumps(
            palette_report(identifier, scene, native, sources),
            indent=2,
            sort_keys=True,
        )
        + "\n",
        encoding="utf-8",
    )
    written.append(capture["palette_report"])
    return written


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("ledger", type=Path)
    parser.add_argument("captures", type=Path)
    parser.add_argument("--out", type=Path, default=Path("build/goldens/v1"))
    args = parser.parse_args()
    try:
        ledger = load_json(args.ledger)
        manifest = load_json(args.captures / "candidates.json")
        by_id = index_captures(manifest)
        goldens = ledger.get("goldens")
        require(isinstance(goldens, list) and goldens,
                "ledger carries no golden rows")
        require(
            set(by_id) == {entry["id"] for entry in goldens},
            f"captured scenes {sorted(by_id)} differ from ledger rows "
            f"{sorted(entry['id'] for entry in goldens)}",
        )
        total = 0
        for entry in goldens:
            require(
                entry.get("checksum") is None
                and entry.get("approval_state") != "approved",
                f"{entry.get('id')} is already frozen or approved; this tool "
                f"refuses to produce evidence for it",
            )
            require(
                entry["capture"]["native_png"].startswith(
                    args.out.as_posix() + "/"
                ),
                f"{entry['id']} capture root is not {args.out.as_posix()}",
            )
            total += len(
                build_row(entry, by_id[entry["id"]], args.captures, args.out)
            )
    except GoldenBuildError as exc:
        print(f"FAIL render-golden captures: {exc}", file=sys.stderr)
        return 1
    print(
        f"OK render-golden captures rows={len(goldens)} artifacts={total} "
        f"out={args.out.as_posix()} state=candidate (no checksum written)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
