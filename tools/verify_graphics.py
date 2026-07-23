#!/usr/bin/env python3
"""Verify Legend of Kilix runtime graphics and their recorded provenance."""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
from pathlib import Path
from typing import Any

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_MANIFEST = ROOT / "assets" / "graphics" / "manifest.json"

EXPECTED_CINEMATICS = (
    ("opening-crash", "01-opening-crash", "intro.crash.01"),
    ("cold-spark-vision", "02-cold-spark-vision", "coldspark.signal.01"),
    (
        "sootbloom-restored",
        "03-sootbloom-restored",
        "boss.rootglass.defeat.01",
    ),
    (
        "copperwash-restored",
        "04-copperwash-restored",
        "boss.tidecoil.defeat.01",
    ),
    (
        "glasswind-restored",
        "05-glasswind-restored",
        "boss.bellows.defeat.01",
    ),
    ("venn-rescue", "06-venn-rescue", "parallax.venn.01"),
    (
        "cinderrail-restored",
        "07-cinderrail-restored",
        "boss.choir.defeat.01",
    ),
    (
        "frostline-restored",
        "08-frostline-restored",
        "boss.roc.defeat.01",
    ),
    (
        "null-hearth-confrontation",
        "09-null-hearth-confrontation",
        "boss.sovereign.title",
    ),
    (
        "common-hearth-ignition",
        "10-common-hearth-ignition",
        "ending.kilix.01",
    ),
    (
        "epilogue-departure",
        "11-epilogue-departure",
        "epilogue.rook.01",
    ),
)

EXPECTED_COUNTS = {
    "player_frames": 128,
    "npcs": 16,
    "standard_enemies": 18,
    "elite_enemies": 6,
    "bosses": 6,
    "item_icons": 48,
    "vfx_sprites": 48,
    "world_props": 36,
    "circuit_pieces": 16,
    "portraits": 12,
    "terrain_tiles": 192,
    "regional_landscapes": 12,
    "cinematic_scenes": 11,
    "minigame_playfields": 3,
    "world_maps": 2,
}

EXPECTED_DIMENSIONS = {
    "assets/graphics/atlases/player.png": (1024, 512),
    "assets/graphics/atlases/npcs.png": (256, 256),
    "assets/graphics/atlases/enemies.png": (384, 256),
    "assets/graphics/atlases/bosses.png": (576, 384),
    "assets/graphics/atlases/items.png": (256, 192),
    "assets/graphics/atlases/world-props.png": (384, 384),
    "assets/graphics/atlases/minigames/circuit-pieces.png": (192, 192),
    "assets/graphics/effects/vfx.png": (512, 384),
    "assets/graphics/portraits/dialogue-portraits.png": (384, 288),
    "assets/graphics/ui/ui-kit.png": (768, 512),
    "assets/graphics/ui/legend-of-kilix-wordmark.png": (768, 320),
    "assets/graphics/tilesets/hearthside-overworld.png": (256, 256),
    "assets/graphics/tilesets/echo-overworld.png": (256, 256),
    "assets/graphics/tilesets/interiors-lairs.png": (256, 256),
    "assets/graphics/maps/hearthside-world-map.png": (512, 352),
    "assets/graphics/maps/echo-world-map.png": (512, 352),
    "assets/graphics/backgrounds/minigames/ember-range.png": (512, 352),
    "assets/graphics/backgrounds/minigames/relay-run.png": (512, 352),
    "assets/graphics/backgrounds/minigames/circuit-weave.png": (512, 352),
    "assets/graphics/backgrounds/title-background.png": (1280, 800),
    "assets/graphics/backgrounds/title-screen.png": (1280, 800),
}
EXPECTED_DIMENSIONS.update(
    {
        f"assets/graphics/cinematics/{file_name}.png": (1280, 800)
        for _, file_name, _ in EXPECTED_CINEMATICS
    }
)

EXPECTED_PLAYER_CLIPS = {
    "idle": 4,
    "walk": 8,
    "rifle_butt": 6,
    "rifle_fire": 6,
    "hurt": 2,
    "item_raise": 2,
    "death": 2,
    "spare": 2,
}

EXPECTED_RENDERER_PACKAGES = {
    "player": ("assets/graphics/atlases/player.png", (1024, 512)),
    "hearthside-overworld": (
        "assets/graphics/tilesets/hearthside-overworld.png",
        (256, 256),
    ),
    "world-props": (
        "assets/graphics/atlases/world-props.png",
        (384, 384),
    ),
    "npcs": ("assets/graphics/atlases/npcs.png", (256, 256)),
    "enemies": ("assets/graphics/atlases/enemies.png", (384, 256)),
    "items": ("assets/graphics/atlases/items.png", (256, 192)),
    "vfx": ("assets/graphics/effects/vfx.png", (512, 384)),
}


class VerificationError(RuntimeError):
    pass


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def load_json(path: Path) -> dict[str, Any]:
    try:
        value = json.loads(path.read_text())
    except (OSError, json.JSONDecodeError) as error:
        raise VerificationError(f"cannot load {path}: {error}") from error
    if not isinstance(value, dict):
        raise VerificationError(f"{path}: root must be an object")
    return value


def resolve_project_path(text: str) -> Path:
    path = ROOT / text
    try:
        path.resolve().relative_to(ROOT.resolve())
    except ValueError as error:
        raise VerificationError(f"manifest path escapes project: {text}") from error
    return path


def verify_record(record: dict[str, Any], *, source: bool) -> None:
    text = record.get("path")
    if not isinstance(text, str):
        raise VerificationError("asset record is missing a string path")
    path = resolve_project_path(text)
    if not path.is_file():
        raise VerificationError(f"missing asset: {text}")
    if path.suffix.lower() != ".png":
        raise VerificationError(f"non-PNG graphics asset: {text}")
    actual_hash = sha256(path)
    if actual_hash != record.get("sha256"):
        raise VerificationError(f"checksum mismatch: {text}")
    try:
        with Image.open(path) as image:
            image.verify()
        with Image.open(path) as image:
            if image.format != "PNG":
                raise VerificationError(f"not encoded as PNG: {text}")
            if [image.width, image.height] != [
                record.get("width"), record.get("height")
            ]:
                raise VerificationError(f"recorded dimensions mismatch: {text}")
            if image.mode != record.get("mode"):
                raise VerificationError(f"recorded mode mismatch: {text}")
            alpha_required = bool(record.get("alpha_required"))
            if alpha_required and "A" not in image.getbands():
                raise VerificationError(f"missing straight alpha channel: {text}")
            if alpha_required and not source:
                extrema = image.getchannel("A").getextrema()
                if extrema != (0, 255):
                    raise VerificationError(
                        f"runtime alpha must contain transparent and opaque pixels: {text}"
                    )
                histogram = image.getchannel("A").histogram()
                if sum(histogram[1:255]) != 0:
                    raise VerificationError(f"runtime alpha is not hard-edged: {text}")
    except OSError as error:
        raise VerificationError(f"cannot decode {text}: {error}") from error


def verify_player() -> None:
    metadata_path = ROOT / "assets" / "graphics" / "atlases" / "player.json"
    metadata = load_json(metadata_path)
    if metadata.get("dimensions") != {"width": 1024, "height": 512}:
        raise VerificationError("player metadata has the wrong dimensions")
    if metadata.get("grid") != {
        "columns": 16,
        "rows": 8,
        "cell_width": 64,
        "cell_height": 64,
    }:
        raise VerificationError("player metadata has the wrong grid")
    if metadata.get("direction_order") != ["down", "left", "right", "up"]:
        raise VerificationError("player direction order violates the scope")

    atlas_path = ROOT / "assets" / "graphics" / "atlases" / "player.png"
    atlas = Image.open(atlas_path).convert("RGBA")
    occupied: set[tuple[int, int]] = set()
    clips = metadata.get("clips")
    if not isinstance(clips, dict):
        raise VerificationError("player clips are missing")
    for direction in ("down", "left", "right", "up"):
        direction_clips = clips.get(direction)
        if not isinstance(direction_clips, dict):
            raise VerificationError(f"missing player direction: {direction}")
        for clip_name, expected_count in EXPECTED_PLAYER_CLIPS.items():
            frames = direction_clips.get(clip_name)
            if not isinstance(frames, list) or len(frames) != expected_count:
                raise VerificationError(
                    f"{direction}/{clip_name}: expected {expected_count} frames"
                )
            for frame in frames:
                column, row = frame.get("column"), frame.get("row")
                duration = frame.get("duration_ms")
                if not isinstance(column, int) or not 0 <= column < 16:
                    raise VerificationError(f"bad player column in {direction}/{clip_name}")
                if not isinstance(row, int) or not 0 <= row < 8:
                    raise VerificationError(f"bad player row in {direction}/{clip_name}")
                if not isinstance(duration, int) or duration <= 0:
                    raise VerificationError(f"bad frame duration in {direction}/{clip_name}")
                coordinate = (column, row)
                if coordinate in occupied:
                    raise VerificationError(f"duplicate player frame coordinate: {coordinate}")
                occupied.add(coordinate)
                cell = atlas.crop(
                    (column * 64, row * 64, (column + 1) * 64, (row + 1) * 64)
                )
                if cell.getchannel("A").getbbox() is None:
                    raise VerificationError(f"empty player frame: {coordinate}")
    if len(occupied) != 128:
        raise VerificationError(f"player atlas covers {len(occupied)} cells, not 128")


def verify_cinematic_index() -> None:
    index = load_json(
        ROOT / "assets" / "graphics" / "cinematics" / "index.json"
    )
    if index.get("schema_version") != 1:
        raise VerificationError("unsupported cinematic index schema")
    if index.get("canvas") != {"width": 1280, "height": 800}:
        raise VerificationError("cinematic index has the wrong canvas")
    scenes = index.get("scenes")
    if not isinstance(scenes, list) or len(scenes) != len(EXPECTED_CINEMATICS):
        raise VerificationError("cinematic index has the wrong scene count")
    for order, (record, expected) in enumerate(
        zip(scenes, EXPECTED_CINEMATICS),
        start=1,
    ):
        scene_id, file_name, trigger_text_id = expected
        expected_path = f"cinematics/{file_name}.png"
        if (
            record.get("id") != scene_id
            or record.get("order") != order
            or record.get("image") != expected_path
            or record.get("width") != 1280
            or record.get("height") != 800
            or record.get("trigger_text_id") != trigger_text_id
            or not isinstance(record.get("story_beat"), str)
            or not record["story_beat"]
        ):
            raise VerificationError(
                f"cinematic index mismatch at scene {order}: {scene_id}"
            )


def verify_atlas_index() -> None:
    path = ROOT / "assets" / "graphics" / "atlases" / "index.json"
    document = load_json(path)
    atlases = document.get("atlases")
    if not isinstance(atlases, dict):
        raise VerificationError("atlas index is missing atlases")
    for atlas_name, atlas in atlases.items():
        columns, rows = atlas.get("columns"), atlas.get("rows")
        entries = atlas.get("entries")
        if not isinstance(columns, int) or not isinstance(rows, int):
            raise VerificationError(f"{atlas_name}: invalid grid")
        if not isinstance(entries, list) or len(entries) != columns * rows:
            raise VerificationError(f"{atlas_name}: entry count does not fill grid")
        names = {entry.get("name") for entry in entries}
        if None in names or len(names) != len(entries):
            raise VerificationError(f"{atlas_name}: duplicate or absent entry name")
        indexes = {entry.get("index") for entry in entries}
        if indexes != set(range(columns * rows)):
            raise VerificationError(f"{atlas_name}: indexes are not contiguous")


def verify_renderer_bundle(manifest: dict[str, Any]) -> int:
    bundle = manifest.get("renderer_bundle")
    if not isinstance(bundle, dict) or bundle.get("schema_version") != 1:
        raise VerificationError("renderer bundle metadata is missing")
    if bundle.get("format") != "LOKRGBA1" or bundle.get(
        "pixel_format"
    ) != "straight-alpha RGBA8":
        raise VerificationError("renderer bundle format is unsupported")
    packages = bundle.get("packages")
    if not isinstance(packages, list):
        raise VerificationError("renderer bundle package list is missing")
    index = load_json(
        ROOT / "assets" / "graphics" / "runtime" / "index.json"
    )
    if index != bundle:
        raise VerificationError(
            "runtime index and graphics manifest bundle disagree"
        )

    names: set[str] = set()
    for record in packages:
        if not isinstance(record, dict):
            raise VerificationError("renderer bundle record is not an object")
        name = record.get("name")
        if not isinstance(name, str) or name in names:
            raise VerificationError("duplicate or invalid renderer package name")
        names.add(name)
        expected = EXPECTED_RENDERER_PACKAGES.get(name)
        if expected is None:
            raise VerificationError(f"unexpected renderer package: {name}")
        expected_source, dimensions = expected
        path_text = record.get("path")
        source_text = record.get("source")
        if not isinstance(path_text, str) or not isinstance(source_text, str):
            raise VerificationError(f"{name}: renderer package paths are invalid")
        if source_text != expected_source:
            raise VerificationError(f"{name}: renderer package source is wrong")
        path = resolve_project_path(path_text)
        source = resolve_project_path(source_text)
        if path.suffix != ".lokrgba" or not path.is_file():
            raise VerificationError(f"{name}: renderer package is missing")
        if not source.is_file():
            raise VerificationError(f"{name}: renderer source PNG is missing")
        data = path.read_bytes()
        width, height = dimensions
        payload_size = width * height * 4
        if len(data) != 16 + payload_size or data[:8] != b"LOKRGBA1":
            raise VerificationError(f"{name}: invalid LOKRGBA1 payload size")
        encoded_width, encoded_height = struct.unpack("<II", data[8:16])
        if (encoded_width, encoded_height) != dimensions:
            raise VerificationError(f"{name}: invalid LOKRGBA1 dimensions")
        with Image.open(source) as source_image:
            expected_payload = source_image.convert("RGBA").tobytes()
        if data[16:] != expected_payload:
            raise VerificationError(
                f"{name}: renderer pixels differ from the source PNG"
            )
        expected_fields = {
            "format": "LOKRGBA1",
            "pixel_format": "straight-alpha RGBA8",
            "width": width,
            "height": height,
            "stride": width * 4,
            "header_bytes": 16,
            "payload_bytes": payload_size,
            "sha256": sha256(path),
            "source_sha256": sha256(source),
        }
        for field, value in expected_fields.items():
            if record.get(field) != value:
                raise VerificationError(
                    f"{name}: renderer package {field} is wrong"
                )
    if names != set(EXPECTED_RENDERER_PACKAGES):
        missing = sorted(set(EXPECTED_RENDERER_PACKAGES) - names)
        raise VerificationError(
            f"renderer bundle is missing packages: {', '.join(missing)}"
        )
    packaged_files = {
        path.stem
        for path in (ROOT / "assets" / "graphics" / "runtime").glob(
            "*.lokrgba"
        )
    }
    if packaged_files != set(EXPECTED_RENDERER_PACKAGES):
        raise VerificationError(
            "runtime directory contains stale or missing renderer packages"
        )
    return len(packages)


def verify_manifest(path: Path) -> tuple[int, int, int]:
    manifest = load_json(path)
    if manifest.get("schema_version") != 1:
        raise VerificationError("unsupported graphics manifest schema")
    if manifest.get("counts") != EXPECTED_COUNTS:
        raise VerificationError("graphics content counts do not match the scope")
    clean_room = manifest.get("clean_room")
    if not isinstance(clean_room, dict) or clean_room.get(
        "commercial_reference_images_used_as_generation_inputs"
    ) is not False:
        raise VerificationError("clean-room generation boundary is not recorded")

    runtime = manifest.get("runtime_assets")
    sources = manifest.get("source_masters")
    if not isinstance(runtime, list) or not isinstance(sources, list):
        raise VerificationError("manifest asset arrays are missing")
    if manifest.get("bitmaps") != []:
        raise VerificationError("shared-schema bitmap array must remain empty")
    seen: set[str] = set()
    for record in runtime:
        text = record.get("path")
        if text in seen:
            raise VerificationError(f"duplicate runtime record: {text}")
        seen.add(text)
        verify_record(record, source=False)
    for record in sources:
        verify_record(record, source=True)

    by_path = {record["path"]: record for record in runtime}
    for text, dimensions in EXPECTED_DIMENSIONS.items():
        record = by_path.get(text)
        if record is None:
            raise VerificationError(f"required runtime asset is unrecorded: {text}")
        if (record["width"], record["height"]) != dimensions:
            raise VerificationError(f"wrong runtime dimensions: {text}")
    regional = [
        record for record in runtime
        if "regional landscape" in str(record.get("role"))
    ]
    if len(regional) != 12:
        raise VerificationError("expected twelve paired regional landscapes")
    if any((entry["width"], entry["height"]) != (1280, 800) for entry in regional):
        raise VerificationError("regional landscape is not 1280x800")
    cinematics = [
        record for record in runtime
        if str(record.get("role", "")).startswith("cinematic scene:")
    ]
    if len(cinematics) != len(EXPECTED_CINEMATICS):
        raise VerificationError("expected eleven cinematic runtime scenes")
    if any((entry["width"], entry["height"]) != (1280, 800) for entry in cinematics):
        raise VerificationError("cinematic scene is not 1280x800")
    bundle_count = verify_renderer_bundle(manifest)
    return len(runtime), len(sources), bundle_count


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", nargs="?", type=Path, default=DEFAULT_MANIFEST)
    args = parser.parse_args()
    try:
        runtime_count, source_count, bundle_count = verify_manifest(
            args.manifest
        )
        verify_player()
        verify_atlas_index()
        verify_cinematic_index()
    except VerificationError as error:
        print(f"graphics verification failed: {error}")
        return 1
    print(
        "graphics verification passed: "
        f"{runtime_count} runtime assets, {source_count} source masters, "
        f"{bundle_count} renderer packages, 128 player frames, "
        "192 terrain tiles, 12 paired landscapes, 11 cinematic scenes"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
