#!/usr/bin/env python3
"""Generate Kilix Fantasy's eight original deterministic music loops.

The project owns the arrangements below. The sibling sound-generator checkout
provides only synthesis, mastering, and PCM writing helpers; no recordings or
sample banks are used.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path
import sys
import tempfile
import wave


SAMPLE_RATE = 44_100
MUSIC_GROUP = "music"
COMPOSITION_VERSION = 1


SONGS = (
    {
        "cue": "music_crystal_road",
        "file": "crystal-road.wav",
        "title": "The Crystal Road",
        "bpm": 96.0,
        "melody": (
            69, 0, 72, 74, 76, 74, 72, 69,
            67, 69, 72, 0, 71, 69, 67, 64,
            69, 72, 76, 74, 72, 69, 67, 69,
            64, 67, 69, 72, 71, 67, 64, 0,
        ),
        "bass": (
            45, 45, 45, 45, 41, 41, 41, 41,
            43, 43, 43, 43, 40, 40, 40, 40,
            45, 45, 45, 45, 41, 41, 41, 41,
            40, 40, 43, 43, 45, 45, 45, 45,
        ),
        "chords": (
            57, 57, 57, 57, 53, 53, 53, 53,
            55, 55, 55, 55, 52, 52, 52, 52,
            57, 57, 57, 57, 53, 53, 53, 53,
            52, 52, 55, 55, 57, 57, 57, 57,
        ),
    },
    {
        "cue": "music_lumen_hearth",
        "file": "lumen-hearth.wav",
        "title": "Lumen Hearth",
        "bpm": 84.0,
        "melody": (
            72, 0, 76, 79, 76, 74, 72, 0,
            69, 72, 74, 76, 74, 72, 69, 0,
            67, 69, 72, 74, 72, 69, 67, 64,
            69, 72, 76, 74, 72, 69, 67, 0,
        ),
        "bass": (
            48, 48, 48, 48, 45, 45, 45, 45,
            41, 41, 41, 41, 43, 43, 43, 43,
            40, 40, 40, 40, 43, 43, 43, 43,
            45, 45, 45, 45, 48, 48, 48, 48,
        ),
        "chords": (
            60, 60, 60, 60, 57, 57, 57, 57,
            53, 53, 53, 53, 55, 55, 55, 55,
            52, 52, 52, 52, 55, 55, 55, 55,
            57, 57, 57, 57, 60, 60, 60, 60,
        ),
    },
    {
        "cue": "music_rootglass_depths",
        "file": "rootglass-depths.wav",
        "title": "Rootglass Depths",
        "bpm": 76.0,
        "melody": (
            57, 0, 60, 0, 64, 63, 60, 0,
            55, 0, 58, 0, 62, 60, 58, 0,
            57, 60, 64, 63, 57, 55, 52, 0,
            53, 57, 60, 58, 55, 53, 52, 0,
        ),
        "bass": (
            33, 33, 33, 33, 36, 36, 36, 36,
            31, 31, 31, 31, 34, 34, 34, 34,
            33, 33, 33, 33, 29, 29, 29, 29,
            31, 31, 31, 31, 33, 33, 33, 33,
        ),
        "chords": (
            45, 45, 45, 45, 48, 48, 48, 48,
            43, 43, 43, 43, 46, 46, 46, 46,
            45, 45, 45, 45, 41, 41, 41, 41,
            43, 43, 43, 43, 45, 45, 45, 45,
        ),
    },
    {
        "cue": "music_sky_ledger",
        "file": "sky-ledger.wav",
        "title": "Sky Ledger",
        "bpm": 108.0,
        "melody": (
            74, 78, 81, 0, 83, 81, 78, 74,
            76, 79, 83, 0, 81, 79, 76, 71,
            74, 76, 78, 81, 86, 83, 81, 78,
            76, 74, 71, 74, 78, 76, 74, 0,
        ),
        "bass": (
            50, 50, 50, 50, 47, 47, 47, 47,
            52, 52, 52, 52, 43, 43, 43, 43,
            50, 50, 47, 47, 45, 45, 43, 43,
            47, 47, 50, 50, 50, 50, 50, 50,
        ),
        "chords": (
            62, 62, 62, 62, 59, 59, 59, 59,
            64, 64, 64, 64, 55, 55, 55, 55,
            62, 62, 59, 59, 57, 57, 55, 55,
            59, 59, 62, 62, 62, 62, 62, 62,
        ),
    },
    {
        "cue": "music_crown_crater",
        "file": "crown-crater.wav",
        "title": "Crown Crater",
        "bpm": 124.0,
        "melody": (
            64, 65, 67, 64, 70, 67, 65, 64,
            62, 64, 65, 62, 69, 65, 64, 62,
            60, 64, 67, 70, 69, 67, 64, 60,
            59, 62, 65, 64, 62, 59, 57, 0,
        ),
        "bass": (
            40, 40, 41, 40, 40, 43, 41, 40,
            38, 38, 40, 38, 38, 41, 40, 38,
            36, 36, 40, 36, 41, 41, 40, 40,
            35, 35, 38, 38, 40, 40, 40, 40,
        ),
        "chords": (
            52, 52, 53, 52, 52, 55, 53, 52,
            50, 50, 52, 50, 50, 53, 52, 50,
            48, 48, 52, 48, 53, 53, 52, 52,
            47, 47, 50, 50, 52, 52, 52, 52,
        ),
    },
    {
        "cue": "music_lantern_current",
        "file": "lantern-current.wav",
        "title": "Lantern Current",
        "bpm": 102.0,
        "melody": (
            67, 71, 74, 76, 74, 71, 67, 64,
            69, 72, 76, 79, 76, 72, 69, 64,
            67, 69, 71, 74, 76, 74, 71, 69,
            64, 67, 71, 69, 67, 64, 62, 0,
        ),
        "bass": (
            43, 43, 43, 43, 40, 40, 40, 40,
            45, 45, 45, 45, 40, 40, 40, 40,
            43, 43, 47, 47, 48, 48, 47, 47,
            40, 40, 43, 43, 43, 43, 43, 43,
        ),
        "chords": (
            55, 55, 55, 55, 52, 52, 52, 52,
            57, 57, 57, 57, 52, 52, 52, 52,
            55, 55, 59, 59, 60, 60, 59, 59,
            52, 52, 55, 55, 55, 55, 55, 55,
        ),
    },
    {
        "cue": "music_overprint",
        "file": "overprint.wav",
        "title": "Storm-Written Overprint",
        "bpm": 88.0,
        "melody": (
            61, 0, 67, 66, 61, 58, 55, 0,
            63, 0, 69, 68, 63, 60, 56, 0,
            61, 67, 70, 69, 66, 61, 58, 55,
            56, 63, 66, 64, 61, 58, 55, 0,
        ),
        "bass": (
            37, 37, 37, 37, 34, 34, 34, 34,
            39, 39, 39, 39, 36, 36, 36, 36,
            37, 37, 34, 34, 42, 42, 39, 39,
            32, 32, 36, 36, 37, 37, 37, 37,
        ),
        "chords": (
            49, 49, 49, 49, 46, 46, 46, 46,
            51, 51, 51, 51, 48, 48, 48, 48,
            49, 49, 46, 46, 54, 54, 51, 51,
            44, 44, 48, 48, 49, 49, 49, 49,
        ),
    },
    {
        "cue": "music_manyroad",
        "file": "manyroad.wav",
        "title": "The Manyroad",
        "bpm": 112.0,
        "melody": (
            69, 72, 76, 81, 79, 76, 72, 69,
            71, 74, 78, 83, 81, 78, 74, 71,
            72, 76, 79, 84, 83, 79, 76, 72,
            67, 71, 74, 79, 76, 74, 71, 0,
        ),
        "bass": (
            45, 45, 45, 45, 41, 41, 41, 41,
            47, 47, 47, 47, 43, 43, 43, 43,
            48, 48, 48, 48, 45, 45, 45, 45,
            43, 43, 43, 43, 45, 45, 45, 45,
        ),
        "chords": (
            57, 57, 57, 57, 53, 53, 53, 53,
            59, 59, 59, 59, 55, 55, 55, 55,
            60, 60, 60, 60, 57, 57, 57, 57,
            55, 55, 55, 55, 57, 57, 57, 57,
        ),
    },
)


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def midi_frequency(note: int) -> float:
    return 440.0 * (2.0 ** ((note - 69) / 12.0))


def note_track(
    notes: tuple[int, ...],
    seconds_per_step: float,
    waveform: str,
    gain: float,
) -> list[float]:
    from python_sound_generator._audio import chiptune

    frames_per_step = round(seconds_per_step * SAMPLE_RATE)
    frequencies: list[float] = []
    envelope: list[float] = []
    attack = max(1, round(0.012 * SAMPLE_RATE))
    release = max(
        1, round(min(0.075, seconds_per_step * 0.24) * SAMPLE_RATE)
    )
    for note in notes:
        frequency = 0.0 if note <= 0 else midi_frequency(note)
        for frame in range(frames_per_step):
            frequencies.append(frequency)
            if note <= 0:
                envelope.append(0.0)
            else:
                onset = min(1.0, frame / attack)
                remaining = frames_per_step - frame - 1
                ending = min(1.0, remaining / release)
                envelope.append(min(onset, ending) * gain)
    voice = chiptune.oscillator_track(
        frequencies, waveform=waveform, duty=0.28
    )
    return [
        sample * level
        for sample, level in zip(voice, envelope, strict=True)
    ]


def chord_track(
    roots: tuple[int, ...],
    seconds_per_step: float,
    gain: float,
) -> list[float]:
    thirds = tuple(note + 3 if note > 0 else 0 for note in roots)
    fifths = tuple(note + 7 if note > 0 else 0 for note in roots)
    root = note_track(roots, seconds_per_step, "sine", gain)
    third = note_track(thirds, seconds_per_step, "triangle", gain * 0.48)
    fifth = note_track(fifths, seconds_per_step, "sine", gain * 0.38)
    return [
        first + second + third_sample
        for first, second, third_sample in zip(
            root, third, fifth, strict=True
        )
    ]


def level_dbfs(samples: list[float]) -> tuple[float, float]:
    peak = max(abs(sample) for sample in samples)
    rms = math.sqrt(
        sum(sample * sample for sample in samples) / len(samples)
    )
    peak_db = 20.0 * math.log10(max(peak, 1.0e-12))
    rms_db = 20.0 * math.log10(max(rms, 1.0e-12))
    return round(peak_db, 3), round(rms_db, 3)


def wav_dimensions(path: Path) -> tuple[int, int, int]:
    with wave.open(str(path), "rb") as source:
        if source.getsampwidth() != 2:
            raise ValueError(f"{path}: expected signed 16-bit PCM")
        return (
            source.getnchannels(),
            source.getframerate(),
            source.getnframes(),
        )


def render_music(destination: Path) -> list[dict[str, object]]:
    from python_sound_generator._audio import dsp, pcm

    destination.mkdir(parents=True, exist_ok=True)
    records: list[dict[str, object]] = []
    for song in SONGS:
        seconds_per_step = 60.0 / float(song["bpm"]) / 2.0
        melody = note_track(
            tuple(song["melody"]), seconds_per_step, "triangle", 0.31
        )
        bass = note_track(
            tuple(song["bass"]), seconds_per_step, "pulse", 0.15
        )
        chords = chord_track(
            tuple(song["chords"]), seconds_per_step, 0.07
        )
        mixed = dsp.mix(melody, bass, chords)
        mastered = dsp.normalize(dsp.soft_limit(mixed, 1.10), -7.0)
        if (
            not mastered
            or abs(mastered[0]) > 1.0e-9
            or abs(mastered[-1]) > 1.0e-9
        ):
            raise ValueError(f"{song['cue']}: loop boundary is not silent")
        output = destination / str(song["file"])
        pcm.write_mono_pcm16(output, mastered, SAMPLE_RATE)
        channels, sample_rate, frames = wav_dimensions(output)
        peak_dbfs, rms_dbfs = level_dbfs(mastered)
        records.append(
            {
                "file": f"music/{song['file']}",
                "cue": song["cue"],
                "group": MUSIC_GROUP,
                "seed": 0,
                "variation": 1,
                "options": {
                    "title": song["title"],
                    "bpm": song["bpm"],
                    "composition_version": COMPOSITION_VERSION,
                    "synthesis": "triangle-pulse-sine",
                },
                "sources": [],
                "duration_seconds": round(frames / sample_rate, 6),
                "peak_dbfs": peak_dbfs,
                "rms_dbfs": rms_dbfs,
                "sha256": sha256(output),
                "loop": True,
                "channels": channels,
                "sample_rate": sample_rate,
                "frames": frames,
                "procedural_only": True,
            }
        )
    return records


def expected_files() -> set[str]:
    return {f"music/{song['file']}" for song in SONGS}


def music_generation_contract() -> dict[str, object]:
    return {
        "composition": "original-kilix-fantasy",
        "composition_version": COMPOSITION_VERSION,
        "generator": "tools/generate_music.py",
        "provider": "python_sound_generator._audio",
        "pure_synthesis": True,
        "source_recordings": [],
        "track_count": len(SONGS),
    }


def check(
    manifest_path: Path,
    audio_root: Path,
    rendered: list[dict[str, object]],
) -> None:
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    if manifest.get("music_generation") != music_generation_contract():
        raise ValueError("music generation contract differs")
    actual = {
        record.get("file"): record
        for record in manifest.get("artifacts", [])
        if record.get("group") == MUSIC_GROUP
    }
    generated = {record["file"]: record for record in rendered}
    if set(actual) != expected_files() or set(generated) != expected_files():
        raise ValueError("music manifest file set differs")
    disk = {
        path.relative_to(audio_root).as_posix()
        for path in (audio_root / MUSIC_GROUP).glob("*.wav")
    }
    if disk != expected_files():
        raise ValueError("runtime music file set differs")
    for relative, record in generated.items():
        source = actual[relative]
        path = audio_root / relative
        if source != record:
            raise ValueError(f"music recipe drift: {relative}")
        if sha256(path) != record["sha256"]:
            raise ValueError(f"music file checksum mismatch: {relative}")


def write_manifest(
    manifest_path: Path,
    rendered: list[dict[str, object]],
) -> None:
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    artifacts = manifest.get("artifacts")
    if not isinstance(artifacts, list):
        raise ValueError("audio manifest artifact list is absent")
    manifest["artifacts"] = [
        record
        for record in artifacts
        if not (
            isinstance(record, dict)
            and (
                record.get("group") == MUSIC_GROUP
                or str(record.get("file", "")).startswith("music/")
            )
        )
    ] + rendered
    manifest["music_generation"] = music_generation_contract()
    manifest_path.write_text(
        json.dumps(manifest, indent=2) + "\n",
        encoding="utf-8",
    )


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--generator-root", type=Path, required=True)
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--audio-root", type=Path, required=True)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()

    generator_root = args.generator_root.resolve()
    manifest = args.manifest.resolve()
    audio_root = args.audio_root.resolve()
    if not (
        generator_root / "python_sound_generator" / "__init__.py"
    ).is_file():
        parser.error("--generator-root is not a sound-generator checkout")
    if not manifest.is_file() or manifest.parent != audio_root:
        parser.error("--manifest must be inside --audio-root")
    sys.path.insert(0, str(generator_root))

    if args.check:
        with tempfile.TemporaryDirectory(prefix="kilix-fantasy-music-") as tmp:
            rendered = render_music(Path(tmp) / MUSIC_GROUP)
            check(manifest, audio_root, rendered)
        print(f"PASS music tracks={len(SONGS)} synthesis=procedural")
        return 0

    music_root = audio_root / MUSIC_GROUP
    existing = {
        path.name for path in music_root.glob("*.wav")
    } if music_root.is_dir() else set()
    expected = {str(song["file"]) for song in SONGS}
    if existing - expected:
        raise ValueError(
            f"unowned music files present: {sorted(existing - expected)}"
        )
    rendered = render_music(music_root)
    write_manifest(manifest, rendered)
    print(f"generated {len(rendered)} original music loops")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
