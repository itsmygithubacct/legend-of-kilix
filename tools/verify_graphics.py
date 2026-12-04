#!/usr/bin/env python3
"""Verify Legend of Kilix runtime graphics and their recorded provenance."""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
from pathlib import Path
from typing import Any

import numpy as np
from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_MANIFEST = ROOT / "assets" / "graphics" / "manifest.json"

# The three construction-kit pages are 32x18 grids of 32x32 logical cells,
# each cell an exact 2x expansion of a 16x16 authored base cell.
TILE_PAGE_COLUMNS = 32
TILE_PAGE_ROWS = 18
LOGICAL_TILE = 32
BASE_TILE = 16
TILE_PAGE_SIZE = (
    TILE_PAGE_COLUMNS * LOGICAL_TILE,
    TILE_PAGE_ROWS * LOGICAL_TILE,
)
TILE_PAGE_CELLS = TILE_PAGE_COLUMNS * TILE_PAGE_ROWS
TILE_PAGE_IDS = ("hearthside-overworld", "echo-overworld", "interiors-lairs")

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
    "terrain_tiles": 1728,
    "regional_landscapes": 12,
    "regional_playfields": 0,
    "cinematic_scenes": 11,
    "minigame_playfields": 3,
    "world_maps": 2,
}

EXPECTED_DIMENSIONS = {
    "assets/graphics/atlases/player.png": (1024, 512),
    "assets/graphics/tilesets/field-banks.png": (384, 128),
    "assets/graphics/atlases/npcs.png": (256, 1024),
    "assets/graphics/atlases/enemies.png": (384, 1792),
    "assets/graphics/atlases/bosses.png": (576, 384),
    "assets/graphics/atlases/items.png": (256, 192),
    "assets/graphics/atlases/world-props.png": (384, 384),
    "assets/graphics/atlases/minigames/circuit-pieces.png": (192, 192),
    "assets/graphics/effects/vfx.png": (512, 384),
    "assets/graphics/portraits/dialogue-portraits.png": (384, 288),
    "assets/graphics/ui/ui-kit.png": (768, 512),
    "assets/graphics/ui/legend-of-kilix-wordmark.png": (768, 320),
    "assets/graphics/tilesets/hearthside-overworld.png": TILE_PAGE_SIZE,
    "assets/graphics/tilesets/echo-overworld.png": TILE_PAGE_SIZE,
    "assets/graphics/tilesets/interiors-lairs.png": TILE_PAGE_SIZE,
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

# The prop atlas is a 6x6 grid of 64x64 cells, each an exact 2x expansion of a
# 32x32 authored base cell.  src/render.c draws it through
# lok_draw_foot_sprite, which blits the cell at (foot_x - 32, foot_y - 60), so
# the lowest opaque base row has to be row 29 or every prop floats.  Base
# bounds come straight from the parity contract's scale hierarchy.
PROP_COLUMNS = 6
PROP_ROWS = 6
PROP_CELL = 64
PROP_BASE_CELL = PROP_CELL // 2
PROP_GROUND_ROW = 29
PROP_FOOT_ANCHOR = [32, 60]
PROP_SIZE_CLASSES = {
    "small": (12, 20, 12, 24),
    "landmark": (24, 64, 24, 64),
}

# --- Terrain-energy gate ----------------------------------------------------
#
# The parity contract puts a hard ceiling on how much texture ordinary ground
# may carry: "Terrain texture uses clusters of one to three base pixels and
# leaves quiet areas around actors and paths", "A common ground tile may not
# contain a large unique mark that exposes its repetition", "Random speckle,
# photographic grain, procedural noise, painterly detail, and separately lit
# tile swatches are forbidden", and "Ordinary ground remains low contrast.
# Collision edges, doors, actors, hazards, pickups, and interaction highlights
# own the strongest value boundaries."
#
# Two numbers per cell decide that.  Contrast: the mean absolute deviation of
# luma from the cell's own median, which is how far the texture travels from
# the material's base value.  Coverage: the fraction of opaque pixels that are
# not the cell's modal colour, which is how much of the cell the texture
# touches.  Both have to be small, because either one alone is defeatable — a
# one-step lattice printed over every pixel is still an allover pattern, and a
# handful of far-apart pixels is still speckle.
#
# The slot-to-family map is restated here rather than read from the compiler's
# own kit-layout.json, so a change on the authoring side cannot quietly move
# the gate; the recorded layout is then checked against this table.
SURFACE_SLOTS = 96
INTERIOR_SLOTS = 64
SURFACE_FAMILY_BANDS = (
    (0, 7, "ground"),
    (8, 19, "road"),
    (20, 35, "blocking-terrain"),
    (36, 43, "structure"),
    (44, 47, "structure-threshold"),
    (48, 71, "transition"),
    (72, 75, "water"),
    (76, 79, "hazard"),
    (80, 87, "decoration"),
    (88, 95, "animated"),
)
INTERIOR_FAMILY_BANDS = (
    (0, 7, "floor"),
    (8, 23, "wall"),
    (24, 29, "door"),
    (30, 37, "hazard"),
    (38, 45, "mechanism"),
    (46, 53, "decoration"),
    (54, 59, "overhead"),
    (60, 63, "signature"),
)

# Ceilings for the walkable ground and floor families.  Both come from the
# measured kit: the worst ground cell is 5.90 MAD / 0.387 coverage and the
# worst floor cell is 5.69 MAD / 0.453 coverage, against family means of 2.03
# and 2.18 MAD, so these leave room for authored variation without leaving
# room for an allover pattern.
CALM_FAMILIES = ("ground", "floor")
CALM_MAD_LIMIT = 8.0
CALM_COVERAGE_LIMIT = 0.55

# The other half of the rule.  Blocking terrain, built structures, and
# interior walls are collision, so they are expected to break the calm ceiling
# — and they must, or the noise has been "fixed" by flattening the whole kit to
# one mid value and the walkable/blocking value separation is gone.  Measured:
# median MAD 15.0 / 21.4 / 36.4 and 79% / 97% / 100% of cells above the calm
# ceiling.
STRONG_FAMILIES = ("blocking-terrain", "structure", "wall")
STRONG_MEDIAN_MAD = 12.0
STRONG_SHARE_OVER_CALM = 0.60

EXPECTED_RENDERER_PACKAGES = {
    "player": ("assets/graphics/atlases/player.png", (1024, 512)),
    "hearthside-overworld": (
        "assets/graphics/tilesets/hearthside-overworld.png",
        TILE_PAGE_SIZE,
    ),
    "world-props": (
        "assets/graphics/atlases/world-props.png",
        (384, 384),
    ),
    "npcs": ("assets/graphics/atlases/npcs.png", (256, 1024)),
    "enemies": ("assets/graphics/atlases/enemies.png", (384, 1792)),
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


def cell_structure(cell: np.ndarray) -> np.ndarray:
    """Value-only signature of one base cell, independent of its palette."""
    grey = cell[..., :3].astype(np.float64) @ np.array([0.299, 0.587, 0.114])
    grey *= cell[..., 3] / 255.0
    grey -= grey.mean()
    spread = grey.std()
    return grey / spread if spread > 1e-6 else grey


def base_cell(page: np.ndarray, index: int) -> np.ndarray:
    """One 16x16 authored cell out of a de-doubled construction-kit page."""
    column, row = index % TILE_PAGE_COLUMNS, index // TILE_PAGE_COLUMNS
    return page[
        row * BASE_TILE:(row + 1) * BASE_TILE,
        column * BASE_TILE:(column + 1) * BASE_TILE,
    ]


def verify_tile_pages() -> dict[str, np.ndarray]:
    """Check the three construction-kit pages against the parity contract."""
    bases: dict[str, np.ndarray] = {}
    for page_id in TILE_PAGE_IDS:
        path = ROOT / "assets" / "graphics" / "tilesets" / f"{page_id}.png"
        with Image.open(path) as handle:
            page = handle.convert("RGBA")
        if page.size != TILE_PAGE_SIZE:
            raise VerificationError(
                f"{page_id}: expected {TILE_PAGE_SIZE}, found {page.size}"
            )
        pixels = np.asarray(page)
        alpha = np.unique(pixels[..., 3])
        if not set(alpha.tolist()) <= {0, 255}:
            raise VerificationError(f"{page_id}: tile alpha is not hard-edged")
        # Every logical pixel must belong to a 2x2 block, which is what makes
        # the page an exact nearest-neighbour expansion of 16x16 base cells.
        block = pixels[0::2, 0::2]
        for offset_y, offset_x in ((0, 1), (1, 0), (1, 1)):
            if not np.array_equal(pixels[offset_y::2, offset_x::2], block):
                raise VerificationError(
                    f"{page_id}: art is not an exact 2x base-pixel expansion"
                )
        seen: dict[bytes, int] = {}
        for index in range(TILE_PAGE_CELLS):
            column, row = index % TILE_PAGE_COLUMNS, index // TILE_PAGE_COLUMNS
            cell = block[
                row * BASE_TILE:(row + 1) * BASE_TILE,
                column * BASE_TILE:(column + 1) * BASE_TILE,
            ]
            if len(np.unique(cell.reshape(-1, 4), axis=0)) < 2:
                raise VerificationError(
                    f"{page_id}: cell {index} is one flat colour"
                )
            key = cell.tobytes()
            if key in seen:
                raise VerificationError(
                    f"{page_id}: cell {index} duplicates cell {seen[key]}"
                )
            seen[key] = index
        bases[page_id] = block

    # Echo is a second authored state.  A palette-only conversion leaves the
    # value structure untouched, so at least the contracted 48 cells per
    # region must differ once colour is discarded.
    hearthside = bases["hearthside-overworld"]
    echo = bases["echo-overworld"]

    for region in range(6):
        distinct = sum(
            1
            for slot in range(96)
            if float(
                np.abs(
                    cell_structure(base_cell(hearthside, region * 96 + slot))
                    - cell_structure(base_cell(echo, region * 96 + slot))
                ).mean()
            )
            >= 0.30
        )
        if distinct < 48:
            raise VerificationError(
                f"region {region}: only {distinct} Echo cells differ in "
                "shape; palette-only Echo conversion is forbidden"
            )
    return bases


def cell_energy(cell: np.ndarray) -> tuple[float, float]:
    """Texture energy of one base cell, as (contrast, coverage).

    Contrast is the mean absolute deviation of luma from the cell's own
    median: how far the texture travels from the material's base value.
    Coverage is the fraction of opaque pixels that are not the cell's modal
    colour: how much of the cell the texture touches.  Both are measured on
    opaque pixels only, so a transparent autotile margin does not dilute the
    reading of the mass inside it.
    """
    opaque = cell[..., 3] > 0
    if not opaque.any():
        return 0.0, 0.0
    grey = cell[..., :3].astype(np.float64) @ np.array([0.299, 0.587, 0.114])
    values = grey[opaque]
    contrast = float(np.abs(values - np.median(values)).mean())
    _, counts = np.unique(cell[..., :3][opaque], axis=0, return_counts=True)
    coverage = 1.0 - float(counts.max()) / float(counts.sum())
    return contrast, coverage


def slot_families(
    bands: tuple[tuple[int, int, str], ...], slots: int
) -> tuple[str, ...]:
    families: list[str] = []
    for slot in range(slots):
        family = next(
            (name for low, high, name in bands if low <= slot <= high), None
        )
        if family is None:
            raise VerificationError(f"slot {slot} has no declared family")
        families.append(family)
    return tuple(families)


def verify_terrain_energy(bases: dict[str, np.ndarray]) -> tuple[float, float]:
    """Hold ordinary ground and floor to a calm texture-energy budget.

    Ground and floor are what the player walks on and what every actor,
    pickup, hazard, and door is read against.  They are held under a ceiling
    on both contrast and coverage.  Blocking terrain, structures, and interior
    walls are collision: they are required to break that ceiling, which is
    what stops a future change from satisfying this gate by flattening the
    whole kit to one mid value.
    """
    layout = load_json(
        ROOT / "assets" / "graphics" / "tilesets" / "kit-layout.json"
    )
    pages = (
        ("hearthside-overworld", SURFACE_SLOTS, SURFACE_FAMILY_BANDS,
         "surface_slots"),
        ("echo-overworld", SURFACE_SLOTS, SURFACE_FAMILY_BANDS,
         "surface_slots"),
        ("interiors-lairs", INTERIOR_SLOTS, INTERIOR_FAMILY_BANDS,
         "interior_slots"),
    )
    strong: dict[str, list[float]] = {name: [] for name in STRONG_FAMILIES}
    worst_contrast = 0.0
    worst_coverage = 0.0
    for page_id, slots, bands, layout_key in pages:
        families = slot_families(bands, slots)
        records = layout.get(layout_key)
        if not isinstance(records, list) or len(records) != slots:
            raise VerificationError(f"kit layout is missing {layout_key}")
        recorded = tuple(str(record.get("family")) for record in records)
        if recorded != families:
            raise VerificationError(
                f"{page_id}: recorded slot families disagree with the "
                "terrain-energy gate's own table"
            )
        names = tuple(str(record.get("name")) for record in records)
        page = bases[page_id]
        for index in range(TILE_PAGE_CELLS):
            band, slot = divmod(index, slots)
            family = families[slot]
            if family not in CALM_FAMILIES and family not in STRONG_FAMILIES:
                continue
            contrast, coverage = cell_energy(base_cell(page, index))
            if family in STRONG_FAMILIES:
                strong[family].append(contrast)
                continue
            worst_contrast = max(worst_contrast, contrast)
            worst_coverage = max(worst_coverage, coverage)
            if contrast > CALM_MAD_LIMIT or coverage > CALM_COVERAGE_LIMIT:
                raise VerificationError(
                    f"{page_id} band {band} {names[slot]}: {family} texture "
                    f"energy {contrast:.2f} MAD / {coverage:.3f} coverage "
                    f"exceeds the calm budget "
                    f"{CALM_MAD_LIMIT:.2f} / {CALM_COVERAGE_LIMIT:.2f}; "
                    "ordinary ground must stay low contrast and mostly base "
                    "tone"
                )
    for family, values in strong.items():
        if not values:
            raise VerificationError(f"no {family} cells were measured")
        median = float(np.median(values))
        share = sum(1 for value in values if value >= CALM_MAD_LIMIT) / len(
            values
        )
        if median < STRONG_MEDIAN_MAD or share < STRONG_SHARE_OVER_CALM:
            raise VerificationError(
                f"{family}: median texture energy {median:.2f} MAD with "
                f"{share:.0%} of cells above the calm ceiling; collision "
                "families must keep the strongest value boundaries, so the "
                "walkable/blocking separation has been flattened"
            )
    return worst_contrast, worst_coverage


def verify_prop_atlas() -> None:
    """Check the world-prop atlas against the parity contract.

    The props are authored procedurally at base resolution, so this pass can
    assert what the old generated master could never satisfy: a strict 2x
    base-pixel expansion, hard alpha, a base that lands on the renderer's foot
    offset, and a silhouette inside the scale hierarchy's bounds.
    """
    path = ROOT / "assets" / "graphics" / "atlases" / "world-props.png"
    with Image.open(path) as handle:
        atlas = handle.convert("RGBA")
    if atlas.size != (PROP_COLUMNS * PROP_CELL, PROP_ROWS * PROP_CELL):
        raise VerificationError(f"world-props: wrong size {atlas.size}")
    pixels = np.asarray(atlas)
    if not set(np.unique(pixels[..., 3]).tolist()) <= {0, 255}:
        raise VerificationError("world-props: prop alpha is not hard-edged")
    if np.any(pixels[pixels[..., 3] == 0, :3]):
        raise VerificationError("world-props: transparent RGB is not cleared")
    block = pixels[0::2, 0::2]
    for offset_y, offset_x in ((0, 1), (1, 0), (1, 1)):
        if not np.array_equal(pixels[offset_y::2, offset_x::2], block):
            raise VerificationError(
                "world-props: art is not an exact 2x base-pixel expansion"
            )

    index = load_json(ROOT / "assets" / "graphics" / "atlases" / "index.json")
    props = (index.get("atlases") or {}).get("world_props")
    if not isinstance(props, dict):
        raise VerificationError("atlas index is missing the world_props atlas")
    if (props.get("cell_width"), props.get("cell_height")) != (
        PROP_CELL, PROP_CELL
    ):
        raise VerificationError("world-props: recorded cell size is wrong")
    if props.get("base_cell") != PROP_BASE_CELL:
        raise VerificationError("world-props: recorded base cell is wrong")
    if props.get("foot_anchor") != PROP_FOOT_ANCHOR:
        raise VerificationError(
            "world-props: recorded foot anchor disagrees with "
            "lok_draw_foot_sprite"
        )
    entries = props.get("entries")
    if not isinstance(entries, list) or len(entries) != 36:
        raise VerificationError("world-props: expected 36 prop entries")

    seen: dict[bytes, str] = {}
    for entry in entries:
        name = entry.get("name")
        column, row = entry.get("column"), entry.get("row")
        size_class = entry.get("size_class")
        bounds = PROP_SIZE_CLASSES.get(str(size_class))
        if bounds is None:
            raise VerificationError(f"{name}: unknown prop size class")
        cell = block[
            row * PROP_BASE_CELL:(row + 1) * PROP_BASE_CELL,
            column * PROP_BASE_CELL:(column + 1) * PROP_BASE_CELL,
        ]
        rows, columns = np.nonzero(cell[..., 3])
        if not len(rows):
            raise VerificationError(f"{name}: prop cell is empty")
        width = int(columns.max() - columns.min()) + 1
        height = int(rows.max() - rows.min()) + 1
        if int(rows.max()) != PROP_GROUND_ROW:
            raise VerificationError(
                f"{name}: base sits on base row {int(rows.max())}, not "
                f"{PROP_GROUND_ROW}; the 60px foot offset would float it"
            )
        if (width, height) != (entry.get("base_width"),
                               entry.get("base_height")):
            raise VerificationError(f"{name}: recorded base bounds are wrong")
        low_w, high_w, low_h, high_h = bounds
        if not low_w <= width <= high_w or not low_h <= height <= high_h:
            raise VerificationError(
                f"{name}: {width}x{height} base breaks the {size_class} "
                f"bounds ({low_w}-{high_w})x({low_h}-{high_h})"
            )
        key = cell.tobytes()
        if key in seen:
            raise VerificationError(f"{name}: duplicates {seen[key]}")
        seen[key] = str(name)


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
    retired = ROOT / "assets" / "graphics" / "backgrounds" / "playable"
    if retired.exists():
        raise VerificationError(
            "retired regional playfields are still on disk: "
            "authored room layers replaced them"
        )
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


UI_ASSETS = {
    # path under assets/graphics/ui: (width, height)
    "menu-icons.png": (384, 32),
    "hud-icons.png": (192, 32),
}


def verify_ui_assets() -> int:
    """Front-end art added in 0.2.4, outside the compiled manifest.

    Each runtime image needs exact dimensions, binary alpha with cleared
    transparent colour, its retained master, a prompt record in
    ui/prompts.json, and its hash quoted in PROVENANCE.md.
    """
    ui = ROOT / "assets" / "graphics" / "ui"
    prompts = load_json(ui / "prompts.json")
    provenance = (ROOT / "assets" / "graphics" / "PROVENANCE.md").read_text(
        encoding="utf-8")
    for name, dimensions in UI_ASSETS.items():
        path = ui / name
        if not path.is_file():
            raise VerificationError(f"missing UI asset: ui/{name}")
        with Image.open(path) as image:
            if image.mode != "RGBA" or image.size != dimensions:
                raise VerificationError(
                    f"ui/{name} must be {dimensions[0]}x{dimensions[1]} RGBA")
            pixels = np.asarray(image)
        alpha = pixels[:, :, 3]
        if not np.isin(alpha, (0, 255)).all():
            raise VerificationError(f"ui/{name} alpha is not binary")
        if pixels[alpha == 0][:, :3].any():
            raise VerificationError(
                f"ui/{name} keeps colour under transparent pixels")
        master = ui / name.replace(".png", "-master.png")
        if not master.is_file():
            raise VerificationError(f"ui/{name} has no retained master")
        record = prompts.get(name)
        if not isinstance(record, dict) or not record.get("prompt") or \
                not record.get("post_processing"):
            raise VerificationError(f"ui/{name} has no prompt record")
        if sha256(path) not in provenance:
            raise VerificationError(
                f"ui/{name} hash is not recorded in PROVENANCE.md")
    return len(UI_ASSETS)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", nargs="?", type=Path, default=DEFAULT_MANIFEST)
    args = parser.parse_args()
    try:
        runtime_count, source_count, bundle_count = verify_manifest(
            args.manifest
        )
        verify_player()
        contrast, coverage = verify_terrain_energy(verify_tile_pages())
        verify_prop_atlas()
        verify_atlas_index()
        verify_cinematic_index()
        ui_count = verify_ui_assets()
    except VerificationError as error:
        print(f"graphics verification failed: {error}")
        return 1
    print(
        "graphics verification passed: "
        f"{runtime_count} runtime assets, {source_count} source masters, "
        f"{bundle_count} renderer packages, 128 player frames, "
        f"{EXPECTED_COUNTS['terrain_tiles']} construction-kit cells, "
        f"{EXPECTED_COUNTS['world_props']} top-down props, "
        "12 paired landscapes, 11 cinematic scenes, "
        f"{ui_count} front-end UI strips, "
        f"busiest {'/'.join(CALM_FAMILIES)} cell at "
        f"{contrast:.2f}/{CALM_MAD_LIMIT:.2f} MAD and "
        f"{coverage:.3f}/{CALM_COVERAGE_LIMIT:.2f} coverage"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
