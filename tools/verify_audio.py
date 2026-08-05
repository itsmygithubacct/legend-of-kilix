#!/usr/bin/env python3
"""Independently verify the shipped Legend of Kilix WAV bank and provenance."""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import math
import struct
import sys
import wave
from pathlib import Path
from typing import Any


EXPECTED_RATE = 44_100
EXPECTED_CHANNELS = 1
EXPECTED_WIDTH = 2
MAX_STEP_RATIO = 1.0
MAX_LEVEL_DRIFT = 4.0


class AuditError(RuntimeError):
    pass


def _hash(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def _rms(samples: list[float]) -> float:
    return math.sqrt(sum(value * value for value in samples) / max(1, len(samples)))


def _seam(samples: list[float]) -> tuple[float, float]:
    if len(samples) < 2:
        raise AuditError("loop has fewer than two frames")
    largest_step = max(
        abs(samples[index] - samples[index - 1])
        for index in range(1, len(samples))
    )
    wrap_step = abs(samples[0] - samples[-1])
    width = max(1, min(len(samples) // 2, round(0.05 * EXPECTED_RATE)))
    head = _rms(samples[:width])
    tail = _rms(samples[-width:])
    return (
        wrap_step / max(largest_step, 1e-12),
        tail / max(head, 1e-12),
    )


def _read_wav(path: Path) -> tuple[list[float], int]:
    try:
        with wave.open(str(path), "rb") as wav:
            if wav.getnchannels() != EXPECTED_CHANNELS:
                raise AuditError(f"{path}: expected mono, got {wav.getnchannels()} channels")
            if wav.getsampwidth() != EXPECTED_WIDTH:
                raise AuditError(
                    f"{path}: expected 16-bit PCM, got {wav.getsampwidth() * 8}-bit"
                )
            if wav.getframerate() != EXPECTED_RATE:
                raise AuditError(
                    f"{path}: expected {EXPECTED_RATE} Hz, got {wav.getframerate()} Hz"
                )
            if wav.getcomptype() != "NONE":
                raise AuditError(f"{path}: expected uncompressed PCM")
            frame_count = wav.getnframes()
            payload = wav.readframes(frame_count)
    except (EOFError, wave.Error) as error:
        raise AuditError(f"{path}: invalid RIFF/WAVE: {error}") from error
    if frame_count < 1 or len(payload) != frame_count * EXPECTED_WIDTH:
        raise AuditError(f"{path}: empty or truncated PCM payload")
    integers = struct.unpack(f"<{frame_count}h", payload)
    return [value / 32767.0 for value in integers], frame_count


def _safe_asset(root: Path, relative: str) -> Path:
    candidate = Path(relative)
    if candidate.is_absolute() or ".." in candidate.parts or candidate.suffix != ".wav":
        raise AuditError(f"unsafe asset path in manifest: {relative!r}")
    target = (root / candidate).resolve()
    try:
        target.relative_to(root)
    except ValueError:
        raise AuditError(f"asset escapes audio root: {relative!r}") from None
    return target


def _verify_provenance(
    root: Path,
    manifest: dict[str, Any],
    used_sources: set[str],
) -> None:
    provenance_name = manifest.get("provenance")
    if not isinstance(provenance_name, str):
        raise AuditError("manifest does not name a provenance document")
    provenance_path = (root / provenance_name).resolve()
    try:
        provenance_path.relative_to(root)
    except ValueError:
        raise AuditError("provenance document escapes audio root") from None
    provenance = json.loads(provenance_path.read_text(encoding="utf-8"))
    if provenance.get("schema_version") != 1:
        raise AuditError("unsupported provenance schema")
    if provenance.get("generator", {}).get("revision") != manifest["generator"]["revision"]:
        raise AuditError("manifest and provenance generator revisions differ")
    source_rows = provenance.get("recording_sources", {})
    if set(source_rows) != used_sources:
        missing = sorted(used_sources - set(source_rows))
        extra = sorted(set(source_rows) - used_sources)
        raise AuditError(f"recording-source index mismatch; missing={missing}, extra={extra}")
    ledgers = provenance.get("authoritative_ledgers", {})
    for name, row in source_rows.items():
        digest = row.get("sha256", "")
        if not isinstance(digest, str) or len(digest) != 64:
            raise AuditError(f"source {name!r} has no valid SHA-256")
        if not isinstance(row.get("bytes"), int) or row["bytes"] < 1:
            raise AuditError(f"source {name!r} has no valid byte count")
        ledger_name = row.get("provenance_ledger")
        if ledger_name not in ledgers:
            raise AuditError(f"source {name!r} has no embedded authoritative ledger")
    for ledger_name, ledger in ledgers.items():
        collections = ledger.get("collections", [])
        if not collections:
            raise AuditError(f"provenance ledger {ledger_name!r} has no collections")
        for collection in collections:
            license_name = str(collection.get("license", "")).lower()
            if "cc0" not in license_name and "public domain" not in license_name:
                raise AuditError(
                    f"non-CC0/public-domain collection in {ledger_name}: "
                    f"{collection.get('name')} ({collection.get('license')})"
                )



# Files the engine can actually reach. Half the audio the game ships was
# authored, verified and packaged, but had no entry in the cue table, so it
# could never play: 269 of 381 WAVs at the time this was written. That is a
# content gap
# rather than a defect, and it stayed invisible because nothing compared what
# ships against what is wired. This reports the gap on every run and fails if
# it widens, so cues can be connected over time without the number drifting
# back the other way.
WIRED_BASELINE = 139

# The engine mixes from one pcmmix bank and PCMMIX_BANK_CUES_MAX is 64. The
# game now defines exactly 64 cues, so nothing further can be wired without
# a second bank: this is the reason most of the audio is unreachable, not an
# oversight in connecting it.
CUE_CEILING = 64


def wired_artifacts(game_root: Path) -> set[str]:
    """WAV paths named in the engine's cue spec table."""
    source = (game_root / "src/audio.c").read_text(encoding="utf-8")
    return {
        match.replace("assets/audio/", "")
        for match in re.findall(r'"(assets/audio/[^"]+\.wav)"', source)
    }


def report_wiring(game_root: Path, artifacts: list) -> None:
    try:
        wired = wired_artifacts(game_root)
    except OSError:
        return
    shipped = {
        entry["file"].replace("assets/audio/", "")
        for entry in artifacts
        if isinstance(entry, dict) and isinstance(entry.get("file"), str)
    }
    reachable = shipped & wired
    silent = shipped - wired
    print(
        f"ok: {len(reachable)} of {len(shipped)} WAVs reachable from the cue "
        f"table, {len(silent)} authored but unwired"
    )
    try:
        header = (game_root / "src/legend_of_kilix.h").read_text(
            encoding="utf-8")
        cue_block = re.search(
            r"typedef enum lok_audio_cue \{(.*?)\} lok_audio_cue;",
            header, re.S)
        if cue_block is not None:
            defined = len(re.findall(r"LOK_AUDIO_[A-Z0-9_]+,",
                                     cue_block.group(1)))
            print(f"ok: {defined} of {CUE_CEILING} mixer cue slots used")
            if defined > CUE_CEILING:
                raise AuditError(
                    f"{defined} cues defined but the mixer bank holds "
                    f"{CUE_CEILING}; the bank will fail to load")
    except OSError:
        pass
    if len(reachable) < WIRED_BASELINE:
        raise AuditError(
            f"cue table reaches {len(reachable)} WAVs, fewer than the "
            f"{WIRED_BASELINE} it did before; wiring must not go backwards")


def audit(manifest_path: Path) -> None:
    manifest_path = manifest_path.resolve()
    root = manifest_path.parent
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    if manifest.get("schema_version") != 1:
        raise AuditError("unsupported audio manifest schema")
    if manifest.get("commercial_reference_audio_used") is not False:
        raise AuditError("commercial-reference audio boundary is not explicit")
    audio_format = manifest.get("format", {})
    expected = {
        "container": "RIFF/WAVE",
        "encoding": "signed PCM",
        "sample_rate": EXPECTED_RATE,
        "channels": EXPECTED_CHANNELS,
        "bits_per_sample": EXPECTED_WIDTH * 8,
    }
    if audio_format != expected:
        raise AuditError(f"unexpected manifest audio format: {audio_format}")

    cues = manifest.get("cues", {})
    artifacts = manifest.get("artifacts", [])
    if not isinstance(cues, dict) or not isinstance(artifacts, list):
        raise AuditError("manifest cues/artifacts have the wrong shape")
    artifact_files: set[str] = set()
    artifact_cues: dict[str, list[str]] = {name: [] for name in cues}
    used_sources: set[str] = set()
    total_frames = 0
    loop_count = 0
    for row in artifacts:
        cue_id = row.get("cue_id")
        relative = row.get("file")
        if cue_id not in cues or not isinstance(relative, str):
            raise AuditError(f"artifact has unknown cue or path: {row}")
        if relative in artifact_files:
            raise AuditError(f"duplicate artifact path: {relative}")
        artifact_files.add(relative)
        artifact_cues[cue_id].append(relative)
        path = _safe_asset(root, relative)
        if not path.is_file():
            raise AuditError(f"missing WAV: {relative}")
        if _hash(path) != row.get("sha256"):
            raise AuditError(f"SHA-256 mismatch: {relative}")
        samples, frames = _read_wav(path)
        total_frames += frames
        peak = max(abs(value) for value in samples)
        rms = _rms(samples)
        if peak >= 1.0:
            raise AuditError(f"clipped PCM sample: {relative}")
        if rms <= 1e-6:
            raise AuditError(f"silent or near-silent artifact: {relative}")
        duration = frames / EXPECTED_RATE
        if abs(duration - float(row.get("duration_seconds", -1.0))) > 1e-6:
            raise AuditError(f"duration mismatch: {relative}")
        # Manifest metrics are measured immediately before 16-bit quantization.
        if abs(peak - float(row.get("peak", -1.0))) > 5e-5:
            raise AuditError(f"peak mismatch after PCM quantization: {relative}")
        if abs(rms - float(row.get("rms", -1.0))) > 5e-5:
            raise AuditError(f"RMS mismatch after PCM quantization: {relative}")
        sources = row.get("recording_sources", [])
        if not isinstance(sources, list) or not all(isinstance(item, str) for item in sources):
            raise AuditError(f"bad recording-source list: {relative}")
        used_sources.update(sources)
        if bool(row.get("loop")):
            loop_count += 1
            step_ratio, level_ratio = _seam(samples)
            if step_ratio > MAX_STEP_RATIO:
                raise AuditError(f"audible wrap step in loop: {relative}")
            if not 1.0 / MAX_LEVEL_DRIFT <= level_ratio <= MAX_LEVEL_DRIFT:
                raise AuditError(f"head/tail level drift in loop: {relative}")
            recorded = row.get("seam", {})
            if not recorded.get("seamless"):
                raise AuditError(f"manifest marks loop non-seamless: {relative}")
            if abs(step_ratio - float(recorded.get("step_ratio", -1.0))) > 5e-4:
                raise AuditError(f"loop step metric mismatch: {relative}")
            if abs(level_ratio - float(recorded.get("level_ratio", -1.0))) > 5e-4:
                raise AuditError(f"loop level metric mismatch: {relative}")

    for cue_id, cue_row in cues.items():
        indexed = cue_row.get("files")
        if indexed != artifact_cues[cue_id]:
            raise AuditError(f"cue file index mismatch: {cue_id}")
        if not indexed:
            raise AuditError(f"cue has no artifacts: {cue_id}")
        if bool(cue_row.get("loop")) != all(
            row["loop"] for row in artifacts if row["cue_id"] == cue_id
        ):
            raise AuditError(f"cue loop flag mismatch: {cue_id}")
    for domain, required in manifest.get("coverage", {}).items():
        missing = sorted(set(required) - set(cues))
        if missing:
            raise AuditError(f"coverage domain {domain!r} is missing {missing}")

    actual_wavs = {
        path.relative_to(root).as_posix() for path in root.rglob("*.wav")
    }
    if actual_wavs != artifact_files:
        missing = sorted(artifact_files - actual_wavs)
        extra = sorted(actual_wavs - artifact_files)
        raise AuditError(f"WAV inventory mismatch; missing={missing}, extra={extra}")
    counts = manifest.get("counts", {})
    if counts.get("logical_cues") != len(cues):
        raise AuditError("logical cue count mismatch")
    if counts.get("wav_files") != len(artifacts):
        raise AuditError("WAV count mismatch")
    if counts.get("seamless_loops") != loop_count:
        raise AuditError("loop count mismatch")
    if counts.get("recording_inputs") != len(used_sources):
        raise AuditError("recording-input count mismatch")
    _verify_provenance(root, manifest, used_sources)
    total_seconds = total_frames / EXPECTED_RATE
    total_bytes = sum((root / path).stat().st_size for path in artifact_files)
    print(
        f"ok: {len(cues)} cues, {len(artifacts)} WAVs, {loop_count} seamless "
        f"loops, {len(used_sources)} CC0/public-domain inputs, "
        f"{total_seconds:.1f}s PCM, {total_bytes / (1024 * 1024):.1f} MiB"
    )
    report_wiring(manifest_path.parents[2], artifacts)


def parse_args() -> argparse.Namespace:
    game_root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "manifest", nargs="?", type=Path,
        default=game_root / "assets/audio/manifest.json",
    )
    return parser.parse_args()


def main() -> int:
    try:
        audit(parse_args().manifest)
    except (AuditError, OSError, ValueError, json.JSONDecodeError) as error:
        print(f"verify_audio.py: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
