#!/usr/bin/env python3
"""Run and checkpoint Kilix Fantasy's wall-clock soak qualification."""

from __future__ import annotations

import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import resource
import subprocess
import tempfile
import time


EXPECTED = {
    "smoke": {
        "argument": "--soak-test",
        "hours": 1,
        "hash": "f1ddf7f5",
    },
    "qualification": {
        "argument": "--soak-qualification-test",
        "hours": 24,
        "hash": "aae6635d",
    },
}
PASS_LINE = re.compile(
    r"^PASS soak game=kilix-fantasy kind=(smoke|qualification) "
    r"logical-hours=([0-9]+) ticks=([0-9]+) encounters=([0-9]+) "
    r"victories=([0-9]+) defeats=([0-9]+) commands=([0-9]+) "
    r"campaigns=([0-9]+) battle-ticks=([0-9]+) checkpoints=([0-9]+) "
    r"hash=([0-9a-f]{8})$"
)
QUALIFICATION_SECONDS = 12 * 60 * 60


def qualifies(
    mode: str, requested_seconds: int | None, elapsed: float, cycles: int
) -> bool:
    """Check one run at a successful cycle boundary using wall-clock seconds."""
    return (
        mode == "qualification"
        and requested_seconds is not None
        and requested_seconds >= QUALIFICATION_SECONDS
        and elapsed >= QUALIFICATION_SECONDS
        and cycles > 0
    )


def utc_now() -> str:
    return datetime.now(timezone.utc).isoformat(timespec="seconds")


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def write_report(path: Path, report: dict[str, object]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary_path: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(
            mode="w",
            encoding="utf-8",
            dir=path.parent,
            prefix=f".{path.name}.",
            suffix=".tmp",
            delete=False,
        ) as temporary:
            temporary_path = Path(temporary.name)
            json.dump(report, temporary, indent=2, sort_keys=True)
            temporary.write("\n")
            temporary.flush()
            os.fsync(temporary.fileno())
        os.replace(temporary_path, path)
        temporary_path = None
        directory = os.open(
            path.parent, os.O_RDONLY | getattr(os, "O_DIRECTORY", 0)
        )
        try:
            os.fsync(directory)
        finally:
            os.close(directory)
    finally:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)


def validate_cycle(output: str, mode: str) -> dict[str, int | str]:
    match = PASS_LINE.fullmatch(output.strip())
    if match is None or match.group(1) != mode:
        raise RuntimeError("soak worker returned an invalid result")
    expected = EXPECTED[mode]
    logical_hours = int(match.group(2))
    result_hash = match.group(11)
    if logical_hours != expected["hours"] or result_hash != expected["hash"]:
        raise RuntimeError("soak worker contract diverged")
    fields = (
        "logical_hours",
        "ticks",
        "encounters",
        "victories",
        "defeats",
        "commands",
        "campaigns",
        "battle_ticks",
        "checkpoints",
    )
    values = [int(match.group(index)) for index in range(2, 11)]
    result: dict[str, int | str] = dict(zip(fields, values, strict=True))
    result["hash"] = result_hash
    return result


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--report", required=True, type=Path)
    duration = parser.add_mutually_exclusive_group(required=True)
    duration.add_argument("--cycles", type=int)
    duration.add_argument("--duration-seconds", type=int)
    parser.add_argument(
        "--qualification",
        action="store_true",
        help="run each cycle through the 24-logical-hour worker",
    )
    args = parser.parse_args()
    if args.cycles is not None and args.cycles < 1:
        parser.error("--cycles must be positive")
    if args.duration_seconds is not None and args.duration_seconds < 1:
        parser.error("--duration-seconds must be positive")
    binary = args.binary.resolve()
    if not binary.is_file():
        parser.error("--binary must name an existing regular file")
    report_path = args.report.resolve()
    mode = "qualification" if args.qualification else "smoke"
    requested_seconds = args.duration_seconds
    started_at = utc_now()
    started = time.monotonic()
    totals = {
        "logical_hours": 0,
        "ticks": 0,
        "encounters": 0,
        "victories": 0,
        "defeats": 0,
        "commands": 0,
        "campaigns": 0,
        "battle_ticks": 0,
        "checkpoints": 0,
    }
    report: dict[str, object] = {
        "schema_version": 1,
        "game": "kilix-fantasy",
        "status": "running",
        "mode": mode,
        "binary_sha256": sha256(binary),
        "platform": {
            "system": platform.system().lower(),
            "machine": platform.machine().lower(),
            "bits": 64 if os.sys.maxsize > 2**32 else 32,
        },
        "started_at": started_at,
        "completed_at": None,
        "requested_cycles": args.cycles,
        "requested_duration_seconds": requested_seconds,
        "elapsed_seconds": 0.0,
        "cycles": 0,
        "totals": totals,
        "maximum_rss_kib": 0,
        "qualified": False,
    }
    write_report(report_path, report)
    cycles = 0
    try:
        while True:
            if args.cycles is not None and cycles >= args.cycles:
                break
            if (
                requested_seconds is not None
                and cycles > 0
                and time.monotonic() - started >= requested_seconds
            ):
                break
            completed = subprocess.run(
                [str(binary), str(EXPECTED[mode]["argument"])],
                cwd=binary.parent,
                check=False,
                text=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                timeout=600,
            )
            if completed.returncode != 0:
                raise RuntimeError(
                    completed.stderr.strip() or "soak worker failed"
                )
            cycle = validate_cycle(completed.stdout, mode)
            cycles += 1
            for field in totals:
                totals[field] += int(cycle[field])
            elapsed = time.monotonic() - started
            usage = resource.getrusage(resource.RUSAGE_CHILDREN)
            report.update(
                {
                    "elapsed_seconds": round(elapsed, 3),
                    "cycles": cycles,
                    "totals": totals,
                    "maximum_rss_kib": int(usage.ru_maxrss),
                }
            )
            write_report(report_path, report)
    except (KeyboardInterrupt, RuntimeError, subprocess.TimeoutExpired) as exc:
        report.update(
            {
                "status": "interrupted"
                if isinstance(exc, KeyboardInterrupt)
                else "failed",
                "completed_at": utc_now(),
                "elapsed_seconds": round(time.monotonic() - started, 3),
                "cycles": cycles,
                "totals": totals,
                "error": "interrupted"
                if isinstance(exc, KeyboardInterrupt)
                else str(exc),
            }
        )
        write_report(report_path, report)
        if not isinstance(exc, KeyboardInterrupt):
            print(f"FAIL soak-runner: {exc}", file=os.sys.stderr)
            return 1
        return 130
    elapsed = time.monotonic() - started
    qualified = qualifies(mode, requested_seconds, elapsed, cycles)
    report.update(
        {
            "status": "passed",
            "completed_at": utc_now(),
            "elapsed_seconds": round(elapsed, 3),
            "cycles": cycles,
            "totals": totals,
            "qualified": qualified,
        }
    )
    write_report(report_path, report)
    print(
        "PASS soak-runner "
        f"mode={mode} cycles={cycles} logical-hours={totals['logical_hours']} "
        f"campaigns={totals['campaigns']} "
        f"elapsed={elapsed:.3f}s qualified={'yes' if qualified else 'no'}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
