#!/usr/bin/env python3
"""Validate Legend of Kilix campaign data and emit its C catalog."""

from __future__ import annotations

import argparse
import hashlib
import json
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Iterable


ROOM_KINDS = {
    "overworld": "LOK_WORLD_OVERWORLD",
    "settlement": "LOK_WORLD_SETTLEMENT",
    "cave": "LOK_WORLD_CAVE",
    "lair": "LOK_WORLD_LAIR",
}
DIRECTIONS = {
    "north": "LOK_WORLD_NORTH",
    "south": "LOK_WORLD_SOUTH",
    "west": "LOK_WORLD_WEST",
    "east": "LOK_WORLD_EAST",
}
OPPOSITE = {
    "north": "south",
    "south": "north",
    "west": "east",
    "east": "west",
}
PICKUP_KINDS = {
    "salvaged-rifle": "LOK_PICKUP_SALVAGED_RIFLE",
    "health": "LOK_PICKUP_HEALTH",
    "charge": "LOK_PICKUP_CHARGE",
    "sparks": "LOK_PICKUP_SPARKS",
    "echo-scanner": "LOK_PICKUP_ECHO_SCANNER",
    "circuit-key": "LOK_PICKUP_CIRCUIT_KEY",
    "beam-emitter": "LOK_PICKUP_BEAM_EMITTER",
    "cinder-charges": "LOK_PICKUP_CINDER_CHARGES",
    "forge-paws": "LOK_PICKUP_FORGE_PAWS",
    "magline": "LOK_PICKUP_MAGLINE",
    "hearth-prism": "LOK_PICKUP_HEARTH_PRISM",
    "arcstep-soles": "LOK_PICKUP_ARCSTEP_SOLES",
    "echo-stabilizer": "LOK_PICKUP_ECHO_STABILIZER",
    "current-proof": "LOK_PICKUP_CURRENT_PROOF",
    "phase-dial": "LOK_PICKUP_PHASE_DIAL",
    "tuner-whistle": "LOK_PICKUP_TUNER_WHISTLE",
    "leaf-sigil": "LOK_PICKUP_LEAF_SIGIL",
    "wave-sigil": "LOK_PICKUP_WAVE_SIGIL",
    "peak-sigil": "LOK_PICKUP_PEAK_SIGIL",
    "rail-core": "LOK_PICKUP_RAIL_CORE",
    "crown-core": "LOK_PICKUP_CROWN_CORE",
    "hearth-core": "LOK_PICKUP_HEARTH_CORE",
    "core-fragment": "LOK_PICKUP_CORE_FRAGMENT",
    "capacitor-shard": "LOK_PICKUP_CAPACITOR_SHARD",
    "focusing-coil": "LOK_PICKUP_FOCUSING_COIL",
    "emberguard-plate": "LOK_PICKUP_EMBERGUARD_PLATE",
    "site-schematic": "LOK_PICKUP_SITE_SCHEMATIC",
    "pulse-locator": "LOK_PICKUP_PULSE_LOCATOR",
}
FLAGS = {
    "salvaged-rifle": "LOK_WORLD_FLAG_SALVAGED_RIFLE",
    "echo-scanner": "LOK_WORLD_FLAG_ECHO_SCANNER",
    "circuit-key": "LOK_WORLD_FLAG_CIRCUIT_KEY",
    "cold-spark-cleared": "LOK_WORLD_FLAG_COLD_SPARK_CLEARED",
    "beam-emitter": "LOK_WORLD_FLAG_BEAM_EMITTER",
    "hearthmarket-canister": "LOK_WORLD_FLAG_HEARTHMARKET_CANISTER",
    "cinder-charges": "LOK_WORLD_FLAG_CINDER_CHARGES",
    "forge-paws": "LOK_WORLD_FLAG_FORGE_PAWS",
    "magline": "LOK_WORLD_FLAG_MAGLINE",
    "leaf-sigil": "LOK_WORLD_FLAG_LEAF_SIGIL",
    "wave-sigil": "LOK_WORLD_FLAG_WAVE_SIGIL",
    "peak-sigil": "LOK_WORLD_FLAG_PEAK_SIGIL",
    "relay-any": "LOK_WORLD_FLAG_RELAY_ANY",
    "echo-stabilizer": "LOK_WORLD_FLAG_ECHO_STABILIZER",
    "phase-dial": "LOK_WORLD_FLAG_PHASE_DIAL",
    "tuner-whistle": "LOK_WORLD_FLAG_TUNER_WHISTLE",
    "hearth-prism": "LOK_WORLD_FLAG_HEARTH_PRISM",
    "arcstep-soles": "LOK_WORLD_FLAG_ARCSTEP_SOLES",
    "current-proof": "LOK_WORLD_FLAG_CURRENT_PROOF",
    "rail-core": "LOK_WORLD_FLAG_RAIL_CORE",
    "crown-core": "LOK_WORLD_FLAG_CROWN_CORE",
    "sovereign-defeated": "LOK_WORLD_FLAG_SOVEREIGN_DEFEATED",
    "focusing-coil-1": "LOK_WORLD_FLAG_FOCUSING_COIL_1",
    "focusing-coil-2": "LOK_WORLD_FLAG_FOCUSING_COIL_2",
    "emberguard-1": "LOK_WORLD_FLAG_EMBERGUARD_1",
    "emberguard-2": "LOK_WORLD_FLAG_EMBERGUARD_2",
    "range-medal": "LOK_WORLD_FLAG_RANGE_MEDAL",
    "circuit-medal": "LOK_WORLD_FLAG_CIRCUIT_MEDAL",
    "relay-medal": "LOK_WORLD_FLAG_RELAY_MEDAL",
    "common-hearth-lit": "LOK_WORLD_FLAG_COMMON_HEARTH_LIT",
}
PICKUP_FLAGS = {
    "salvaged-rifle": "salvaged-rifle",
    "echo-scanner": "echo-scanner",
    "circuit-key": "circuit-key",
    "beam-emitter": "beam-emitter",
    "cinder-charges": "cinder-charges",
    "forge-paws": "forge-paws",
    "magline": "magline",
    "hearth-prism": "hearth-prism",
    "arcstep-soles": "arcstep-soles",
    "echo-stabilizer": "echo-stabilizer",
    "current-proof": "current-proof",
    "phase-dial": "phase-dial",
    "tuner-whistle": "tuner-whistle",
    "leaf-sigil": "leaf-sigil",
    "wave-sigil": "wave-sigil",
    "peak-sigil": "peak-sigil",
    "rail-core": "rail-core",
    "crown-core": "crown-core",
    "hearth-core": "common-hearth-lit",
}
REQUIRED_SLICE_PICKUPS = {
    "health", "charge", "sparks", "echo-scanner",
    "circuit-key", "beam-emitter",
}
REQUIRED_CAMPAIGN_FLAGS = {
    "salvaged-rifle", "echo-scanner", "circuit-key",
    "cold-spark-cleared", "beam-emitter", "cinder-charges",
    "forge-paws", "magline", "leaf-sigil", "wave-sigil",
    "peak-sigil", "relay-any", "echo-stabilizer", "phase-dial",
    "tuner-whistle", "hearth-prism", "arcstep-soles",
    "current-proof", "rail-core", "crown-core",
    "sovereign-defeated", "common-hearth-lit",
}
REQUIRED_STANDARD_ENEMIES = {
    "ash-hopper", "soot-sprig", "relay-wisp", "copperjaw-crab",
    "pump-leech", "current-skater", "glasswing-kite", "shard-roller",
    "bellows-bat", "rail-tick", "kiln-hound", "cinder-carriage",
    "frost-siphon", "aurora-moth", "blackfrost-ram", "echo-husk",
    "null-eye", "signal-mimic",
}
REQUIRED_ELITES = {
    "briar-bulwark", "delta-coilguard", "mesa-prismback",
    "furnace-marshal", "crown-howler", "null-rewriter",
}
REQUIRED_BOSSES = {
    "rootglass-hart", "tidecoil-leviathan", "bellows-colossus",
    "furnace-choir", "aurora-crown-roc", "null-hearth-sovereign",
}
REQUIRED_LAIR_SITES = {
    "rootglass-foundry", "tidecoil-pumpworks", "bellows-engine",
    "furnace-cathedral", "aurora-array",
}
MINIGAMES = {"ember-range", "circuit-weave", "relay-run"}
SURFACE_KINDS = {"overworld", "settlement"}
TOOL_HOME_SITES = {
    "echo-scanner": "cold-spark",
    "cinder-charges": "rootglass-foundry",
    "magline": "tidecoil-pumpworks",
    "forge-paws": "bellows-engine",
    "hearth-prism": "furnace-cathedral",
    "arcstep-soles": "aurora-array",
}
MAIN_LAIR_TOOLS = {
    "rootglass-foundry": "cinder-charges",
    "tidecoil-pumpworks": "magline",
    "bellows-engine": "forge-paws",
    "furnace-cathedral": "hearth-prism",
    "aurora-array": "arcstep-soles",
}
OPTIONAL_GROWTH = {
    "core-fragment", "capacitor-shard",
    "focusing-coil", "emberguard-plate",
}

ROOM_COLUMNS = 16
ROOM_ROWS = 11
ROOM_CELL_COUNT = ROOM_COLUMNS * ROOM_ROWS
LOGICAL_TILE = 32
GRID_ALPHABET = (
    "0123456789"
    "abcdefghijklmnopqrstuvwxyz"
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    "#$%&*+-=@^~?!:;<>()[]{}|/_"
)
GRID_EMPTY = "."
GRID_SLOTS = {char: index for index, char in enumerate(GRID_ALPHABET)}
TILE_GRIDS = ("ground", "structure", "decoration_low", "decoration_high")
DECORATION_GRIDS = ("decoration_low", "decoration_high")

WALKABLE = 0
SOLID = 1
HAZARD = 2
LEDGE = 3
CLASS_NAMES = ("walkable", "solid", "hazard", "ledge")
COLLISION_CHARS = {
    ".": WALKABLE,
    "o": WALKABLE,
    "#": SOLID,
    "~": HAZARD,
    "^": LEDGE,
}

# Page id -> (C enum, band count, band stride, slots reachable from a grid).
TILE_PAGES = {
    "hearthside-overworld": ("LOK_TILE_PAGE_HEARTHSIDE", 6, 96, 88),
    "echo-overworld": ("LOK_TILE_PAGE_ECHO", 6, 96, 88),
    "interiors-lairs": ("LOK_TILE_PAGE_INTERIORS", 9, 64, 64),
}
SURFACE_PAGES = {"hearthside-overworld", "echo-overworld"}
INTERIOR_PAGE = "interiors-lairs"
# Surface slot families: 20-43 blocking terrain and structures, 44-47
# doors, 72-75 water/pit, 76-79 hazard surfaces, 92-95 solid animated.
SURFACE_SLOT_CLASSES = tuple(
    SOLID if 20 <= slot < 44 or 72 <= slot < 76 or slot >= 92
    else HAZARD if 76 <= slot < 80
    else WALKABLE
    for slot in range(96))
# Interior slot families: 8-23 walls, 25-28 shut doors, 30-31 solid
# hazards, 32-37 traversal hazards, 40-45 solid mechanisms, 60-63
# site signatures.
INTERIOR_SLOT_CLASSES = tuple(
    SOLID if 8 <= slot < 24 or 25 <= slot < 29 or 30 <= slot < 32
    or 40 <= slot < 46 or slot >= 60
    else HAZARD if 32 <= slot < 38
    else WALKABLE
    for slot in range(64))
SURFACE_DOOR_SLOTS = frozenset(range(44, 48))
INTERIOR_DOOR_SLOTS = frozenset(range(24, 30))
ANIMATED_SLOTS = frozenset(range(88, 96))
DOOR_PROP_KINDS = {"door", "gate", "hatch", "threshold"}
WORLD_PROP_ATLAS_CELLS = 36
SITE_THEME_INDEX = {
    "cold-spark": 2,
    "rootglass-foundry": 3,
    "tidecoil-pumpworks": 4,
    "bellows-engine": 5,
    "furnace-cathedral": 6,
    "aurora-array": 7,
    "null-hearth": 8,
}
UNSITED_INTERIOR_BANDS = (0, 1)
MUSIC_SCENES = {
    "overworld", "settlement", "lair", "boss", "echo", "minigame",
}
WALKABLE_BANDS = {
    "overworld": (45.0, 70.0),
    "settlement": (35.0, 60.0),
    "cave": (35.0, 65.0),
    "lair": (30.0, 65.0),
    "lair-boss": (55.0, 80.0),
}
# Framed exit opening: the edge cell plus the first two cells inward,
# at least two cells wide (contract 7.2).
LANE_DEPTH = 3
ENTRY_SAFETY_RADIUS = 24.0
MAX_ENTRY_SAFETY_RADIUS = 96.0
SCENE_BUDGET = 56
BOSS_FOOTPRINT_RADIUS_CELLS = 1
# An Echo room counts as materially rerouted when this many cells flip
# between walkable and blocked, or when its exit graph differs.
ECHO_MATERIAL_FLIPS = 4
ECHO_ANCHOR_CELLS = 4
REQUIRED_ECHO_MATERIAL_PAIRS = 32
# The largest open rectangle an overworld room may leave undesigned.
OPEN_RECT_COLUMNS = 9
OPEN_RECT_ROWS = 6
MAX_REPORTED_ERRORS = 200


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def c_string(value: str) -> str:
    return json.dumps(value, ensure_ascii=True)


def c_optional_string(value: str | None) -> str:
    return "NULL" if value is None else c_string(value)


def c_float(value: int | float) -> str:
    number = float(value)
    require(number == number and abs(number) != float("inf"),
            f"non-finite coordinate {value!r}")
    text = f"{number:.6f}".rstrip("0").rstrip(".")
    if "." not in text:
        text += ".0"
    return text + "f"


def names(value: str | list[str] | None, label: str) -> list[str]:
    if value is None:
        return []
    result = [value] if isinstance(value, str) else value
    require(
        isinstance(result, list) and result and
        all(isinstance(item, str) and item for item in result),
        f"{label} must be a flag name or nonempty flag-name list")
    require(len(set(result)) == len(result),
            f"{label} repeats a flag")
    for name in result:
        require(name in FLAGS, f"{label} has unknown flag {name!r}")
    return result


def flag_expression(value: str | list[str] | None,
                    label: str = "flag") -> str:
    selected = names(value, label)
    if not selected:
        return "LOK_WORLD_FLAG_NONE"
    return " | ".join(f"(uint64_t){FLAGS[name]}" for name in selected)


def validate_point(value: Any, label: str) -> tuple[float, float]:
    require(isinstance(value, list) and len(value) == 2,
            f"{label} must be a two-number array")
    x, y = value
    require(isinstance(x, (int, float)) and
            isinstance(y, (int, float)),
            f"{label} must contain numbers")
    require(0 < x < 512 and 0 < y < 352,
            f"{label} lies outside the logical room")
    return float(x), float(y)


def progress_flags(room: dict[str, Any]) -> Iterable[str]:
    for item in room["pickups"]:
        flag = PICKUP_FLAGS.get(item["kind"])
        if flag:
            yield flag
    yield from names(room.get("grants"), f"{room['id']}.grants")


def address_graph(room: dict[str, Any],
                  by_id: dict[str, dict[str, Any]]) -> set[tuple[Any, ...]]:
    return {
        (
            value["direction"],
            by_id[value["target"]]["layer"],
            *by_id[value["target"]]["address"],
        )
        for value in room["exits"]
    }


@dataclass
class RoomLayers:
    """One parsed, band-resolved authored room definition."""

    room_id: str
    page: str
    page_enum: str
    band: int
    stride: int
    slot_limit: int
    slot_classes: tuple[int, ...]
    tiles: dict[str, list[int]]
    collision: list[int]
    props: list[dict[str, Any]]
    entry_safety: list[dict[str, Any]]
    music_scene: str
    ambient_scene: str
    signature: str
    duplicate_of: str | None
    grid_key: tuple[str, ...]
    solid_prop_cells: set[tuple[int, int]] = field(default_factory=set)

    def tile(self, name: str, column: int, row: int) -> int:
        return self.tiles[name][row * ROOM_COLUMNS + column]

    def cell_class(self, column: int, row: int) -> int:
        return self.collision[row * ROOM_COLUMNS + column]

    def tile_class(self, slot: int) -> int:
        return WALKABLE if slot < 0 else self.slot_classes[slot]

    def global_index(self, slot: int) -> int:
        return -1 if slot < 0 else self.band * self.stride + slot

    def walkable_cells(self) -> set[tuple[int, int]]:
        """Cells the player can stand on, props included.

        The runtime blocks movement with a swept ellipse around every prop
        that declares a footprint, so a reachability proof that ignores prop
        bases is proving something the game does not implement.  Flat props
        (footprint 0) are deliberately walk-through and are skipped here for
        the same reason.
        """
        return {
            cell
            for cell in (
                (index % ROOM_COLUMNS, index // ROOM_COLUMNS)
                for index, value in enumerate(self.collision)
                if value == WALKABLE)
            if cell not in self.solid_prop_cells
        }


def cell_of(x: float, y: float) -> tuple[int, int]:
    column = min(ROOM_COLUMNS - 1, max(0, int(x) // LOGICAL_TILE))
    row = min(ROOM_ROWS - 1, max(0, int(y) // LOGICAL_TILE))
    return int(column), int(row)


def cell_centre(column: int, row: int) -> tuple[float, float]:
    return (column * LOGICAL_TILE + LOGICAL_TILE / 2.0,
            row * LOGICAL_TILE + LOGICAL_TILE / 2.0)


def inside_room(column: int, row: int) -> bool:
    return 0 <= column < ROOM_COLUMNS and 0 <= row < ROOM_ROWS


def expected_page(room: dict[str, Any]) -> str:
    if room["kind"] in SURFACE_KINDS:
        return ("echo-overworld" if room["layer"] == "echo"
                else "hearthside-overworld")
    return INTERIOR_PAGE


def expected_bands(room: dict[str, Any],
                   regions: list[str]) -> tuple[int, ...]:
    if room["kind"] in SURFACE_KINDS:
        return (regions.index(room["region"]),)
    site = room.get("site")
    if site in SITE_THEME_INDEX:
        return (SITE_THEME_INDEX[site],)
    return UNSITED_INTERIOR_BANDS


def lane_cells(direction: str, perpendicular: int,
               depth: int = LANE_DEPTH) -> list[tuple[int, int]]:
    """Cells from the edge inward along an exit opening."""
    cells: list[tuple[int, int]] = []
    for step in range(depth):
        if direction == "north":
            cells.append((perpendicular, step))
        elif direction == "south":
            cells.append((perpendicular, ROOM_ROWS - 1 - step))
        elif direction == "west":
            cells.append((step, perpendicular))
        else:
            cells.append((ROOM_COLUMNS - 1 - step, perpendicular))
    return cells


def lane_axis(direction: str) -> int:
    return 0 if direction in ("north", "south") else 1


def spawn_perpendicular(direction: str, x: float, y: float) -> int:
    column, row = cell_of(x, y)
    return column if lane_axis(direction) == 0 else row


def perpendicular_limit(direction: str) -> int:
    return ROOM_COLUMNS if lane_axis(direction) == 0 else ROOM_ROWS


DEFAULT_ENTRY_SPAWNS = {
    "north": (256.0, 48.0),
    "south": (256.0, 304.0),
    "west": (48.0, 176.0),
    "east": (464.0, 176.0),
}


def entry_spawns(room: dict[str, Any],
                 by_id: dict[str, dict[str, Any]]
                 ) -> list[tuple[str, float, float]]:
    """Where the player materialises when re-entering through each exit.

    The point lives on the neighbour's reciprocal exit, because an exit
    record stores the spawn used in its target room.
    """
    result: list[tuple[str, float, float]] = []
    for exit_data in room["exits"]:
        direction = exit_data["direction"]
        target = by_id.get(exit_data["target"])
        spawn = None
        if target is not None:
            opposite = OPPOSITE[direction]
            spawn = next((
                candidate["spawn"] for candidate in target["exits"]
                if candidate["direction"] == opposite and
                candidate["target"] == room["id"]
            ), None)
        if spawn is None:
            spawn = DEFAULT_ENTRY_SPAWNS[direction]
        result.append((direction, float(spawn[0]), float(spawn[1])))
    return result


def flood_walkable(walkable: set[tuple[int, int]],
                   sources: Iterable[tuple[int, int]]
                   ) -> set[tuple[int, int]]:
    seen = {cell for cell in sources if cell in walkable}
    stack = list(seen)
    while stack:
        column, row = stack.pop()
        for step_column, step_row in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            cell = (column + step_column, row + step_row)
            if cell in walkable and cell not in seen:
                seen.add(cell)
                stack.append(cell)
    return seen


def parse_grid(label: str, rows: list[str], slot_limit: int,
               errors: list[str]) -> list[int]:
    values: list[int] = []
    for row_index, row in enumerate(rows):
        for column, char in enumerate(row):
            if char == GRID_EMPTY:
                values.append(-1)
                continue
            slot = GRID_SLOTS.get(char)
            if slot is None:
                errors.append(
                    f"{label} cell ({column},{row_index}) uses illegal "
                    f"character {char!r}; use one of the 88 grid symbols "
                    f"or {GRID_EMPTY!r} for an empty cell")
                values.append(-1)
                continue
            if slot >= slot_limit:
                errors.append(
                    f"{label} cell ({column},{row_index}) selects local "
                    f"slot {slot} ({char!r}); this page only exposes "
                    f"slots 0-{slot_limit - 1} through a grid")
                values.append(-1)
                continue
            values.append(slot)
    return values


def parse_grid_rows(label: str, value: Any,
                    errors: list[str]) -> list[str] | None:
    if not isinstance(value, list) or len(value) != ROOM_ROWS or \
            not all(isinstance(row, str) for row in value):
        shape = (f"{len(value)} rows" if isinstance(value, list)
                 else type(value).__name__)
        errors.append(
            f"{label} must be {ROOM_ROWS} strings of exactly "
            f"{ROOM_COLUMNS} characters; got {shape}")
        return None
    widths = {len(row) for row in value}
    if widths != {ROOM_COLUMNS}:
        errors.append(
            f"{label} rows must all be exactly {ROOM_COLUMNS} characters "
            f"wide; got widths {sorted(widths)}")
        return None
    return value


def parse_props(label: str, value: Any, page: str, band: int,
                stride: int, errors: list[str]) -> list[dict[str, Any]]:
    props: list[dict[str, Any]] = []
    if not isinstance(value, list):
        errors.append(f"{label} must be an array of prop instances")
        return props
    for prop_index, item in enumerate(value):
        prop_label = f"{label}[{prop_index}]"
        if not isinstance(item, dict):
            errors.append(f"{prop_label} must be an object")
            continue
        kind = item.get("kind")
        if not isinstance(kind, str) or not kind:
            errors.append(f"{prop_label} has no kind string")
            kind = "unknown"
        atlas_index = item.get("atlas_index")
        if not isinstance(atlas_index, int) or isinstance(atlas_index, bool):
            errors.append(f"{prop_label} has no integer atlas_index")
            continue
        animated = kind == "animated"
        slot = -1
        if animated:
            if page not in SURFACE_PAGES:
                errors.append(
                    f"{prop_label} is animated, but page {page!r} places "
                    "its animated cells through the grid; only the "
                    "surface pages use animated props")
                continue
            local = atlas_index % stride
            if atlas_index // stride != band or local not in ANIMATED_SLOTS:
                errors.append(
                    f"{prop_label} animated atlas_index {atlas_index} "
                    f"resolves to band {atlas_index // stride} slot "
                    f"{local}; it must be band {band} slot 88-95 "
                    f"({band * stride + 88}-{band * stride + 95})")
                continue
            slot = local
        elif not 0 <= atlas_index < WORLD_PROP_ATLAS_CELLS:
            errors.append(
                f"{prop_label} atlas_index {atlas_index} is outside the "
                f"world-props atlas (0-{WORLD_PROP_ATLAS_CELLS - 1})")
            continue
        try:
            x, y = validate_point(item.get("position"),
                                  f"{prop_label}.position")
        except ValueError as error:
            errors.append(str(error))
            continue
        footprint = item.get("footprint")
        if not isinstance(footprint, list) or len(footprint) != 2 or \
                not all(isinstance(number, (int, float)) and
                        not isinstance(number, bool) and
                        0.0 <= float(number) <= 128.0
                        for number in footprint):
            errors.append(
                f"{prop_label}.footprint must be two half-extents in "
                "logical pixels between 0 and 128")
            continue
        props.append({
            "atlas_index": atlas_index,
            "kind": kind,
            "animated": animated,
            "slot": slot,
            "x": x,
            "y": y,
            "half_width": float(footprint[0]),
            "half_height": float(footprint[1]),
            # Rooms are authored with a centred half-extent, but the engine
            # tests a feet box rising from the prop's anchor.  Taking the
            # half-extent as the box height keeps the solid region on the
            # ground side of the anchor, and matches the proportions the
            # hand-authored prop tables used (height ~= 0.55 * half_width).
            "height": float(footprint[1]),
        })
    return props


def prop_stable_key(prop: dict) -> int:
    """Draw-order tie-break that survives reordering the prop array.

    Derived from the authored identity and position rather than the index, so
    two rooms listing the same props in a different order still sort - and
    therefore render - identically.
    """
    seed = f"{prop['kind']}:{prop['slot']}:{prop['x']:.3f}:{prop['y']:.3f}"
    digest = 0xCBF29CE484222325
    for byte in seed.encode("utf-8"):
        digest = ((digest ^ byte) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return digest


def parse_entry_safety(label: str, value: Any,
                       errors: list[str]) -> list[dict[str, Any]]:
    volumes: list[dict[str, Any]] = []
    if not isinstance(value, list):
        errors.append(f"{label} must be an array of entry-safety volumes")
        return volumes
    for volume_index, item in enumerate(value):
        volume_label = f"{label}[{volume_index}]"
        if not isinstance(item, dict):
            errors.append(f"{volume_label} must be an object")
            continue
        direction = item.get("direction")
        if direction not in DIRECTIONS:
            errors.append(
                f"{volume_label}.direction {direction!r} is not one of "
                f"{sorted(DIRECTIONS)}")
            continue
        try:
            x, y = validate_point(item.get("position"),
                                  f"{volume_label}.position")
        except ValueError as error:
            errors.append(str(error))
            continue
        radius = item.get("radius")
        if not isinstance(radius, (int, float)) or \
                isinstance(radius, bool) or \
                not ENTRY_SAFETY_RADIUS <= float(radius) <= \
                MAX_ENTRY_SAFETY_RADIUS:
            errors.append(
                f"{volume_label}.radius must be at least "
                f"{ENTRY_SAFETY_RADIUS:g} and at most "
                f"{MAX_ENTRY_SAFETY_RADIUS:g} logical pixels")
            continue
        volumes.append({
            "direction": direction,
            "x": x,
            "y": y,
            "radius": float(radius),
        })
    return volumes


def parse_room_layers(room: dict[str, Any], regions: list[str],
                      errors: list[str]) -> RoomLayers | None:
    room_id = room["id"]
    label = f"{room_id}.layers"
    block = room.get("layers")
    if not isinstance(block, dict):
        errors.append(
            f"{room_id}: production room has no layers block; every room "
            "needs one authored by tools/author_rooms.py")
        return None
    page = block.get("page")
    if page not in TILE_PAGES:
        errors.append(
            f"{label}.page {page!r} is not one of {sorted(TILE_PAGES)}")
        return None
    page_enum, band_count, stride, slot_limit = TILE_PAGES[page]
    wanted_page = expected_page(room)
    if page != wanted_page:
        errors.append(
            f"{label}.page is {page!r} but {room_id} is a {room['kind']} "
            f"room on the {room['layer']} layer, which must use "
            f"{wanted_page!r}")
    band = block.get("band")
    if not isinstance(band, int) or isinstance(band, bool) or \
            not 0 <= band < band_count:
        errors.append(
            f"{label}.band must be an integer in 0-{band_count - 1} for "
            f"page {page!r}")
        return None
    wanted_bands = expected_bands(room, regions)
    if band not in wanted_bands:
        errors.append(
            f"{label}.band is {band} but {room_id} "
            f"({room['region']}, site {room.get('site')!r}) must use band "
            + " or ".join(str(value) for value in wanted_bands))
    slot_classes = (SURFACE_SLOT_CLASSES if page in SURFACE_PAGES
                    else INTERIOR_SLOT_CLASSES)

    grid_rows: dict[str, list[str]] = {}
    for name in TILE_GRIDS + ("collision",):
        rows = parse_grid_rows(f"{label}.{name}", block.get(name), errors)
        if rows is None:
            return None
        grid_rows[name] = rows

    tiles: dict[str, list[int]] = {}
    for name in TILE_GRIDS:
        tiles[name] = parse_grid(
            f"{label}.{name}", grid_rows[name], slot_limit, errors)
    for index, slot in enumerate(tiles["ground"]):
        if slot < 0 and grid_rows["ground"][index // ROOM_COLUMNS][
                index % ROOM_COLUMNS] == GRID_EMPTY:
            errors.append(
                f"{label}.ground cell "
                f"({index % ROOM_COLUMNS},{index // ROOM_COLUMNS}) is "
                f"{GRID_EMPTY!r}; the ground layer must fill every cell")

    collision: list[int] = []
    for row_index, row in enumerate(grid_rows["collision"]):
        for column, char in enumerate(row):
            value = COLLISION_CHARS.get(char)
            if value is None:
                errors.append(
                    f"{label}.collision cell ({column},{row_index}) uses "
                    f"illegal character {char!r}; use one of "
                    f"{sorted(COLLISION_CHARS)}")
                value = WALKABLE
            collision.append(value)

    props = parse_props(f"{label}.props", block.get("props"), page, band,
                        stride, errors)
    entry_safety = parse_entry_safety(
        f"{label}.entry_safety", block.get("entry_safety"), errors)

    music_scene = block.get("music_scene")
    if music_scene not in MUSIC_SCENES:
        errors.append(
            f"{label}.music_scene {music_scene!r} is not one of "
            f"{sorted(MUSIC_SCENES)}")
        music_scene = "overworld"
    ambient_scene = block.get("ambient_scene")
    if not isinstance(ambient_scene, str) or not ambient_scene:
        errors.append(f"{label}.ambient_scene must be a nonempty name")
        ambient_scene = "silence"
    signature = block.get("signature")
    if not isinstance(signature, str) or len(signature) != 8 or \
            any(char not in "0123456789abcdef" for char in signature):
        errors.append(
            f"{label}.signature must be eight lowercase hex characters "
            "hashed from the five grids")
        signature = "00000000"
    duplicate_of = block.get("duplicate_of")
    if duplicate_of is not None and (not isinstance(duplicate_of, str) or
                                     not duplicate_of):
        errors.append(
            f"{label}.duplicate_of must be null or the room id this room "
            "intentionally copies")
        duplicate_of = None

    entry = RoomLayers(
        room_id=room_id,
        page=page,
        page_enum=page_enum,
        band=band,
        stride=stride,
        slot_limit=slot_limit,
        slot_classes=slot_classes,
        tiles=tiles,
        collision=collision,
        props=props,
        entry_safety=entry_safety,
        music_scene=music_scene,
        ambient_scene=ambient_scene,
        signature=signature,
        duplicate_of=duplicate_of,
        grid_key=tuple(
            "\n".join(grid_rows[name])
            for name in TILE_GRIDS + ("collision",)),
    )
    entry.solid_prop_cells = blocked_prop_cells(props)
    return entry


# The runtime rejects a player foot point that falls inside a prop's ellipse
# (src/game.c lok_player_motion_clear_of_actors), so a cell is only impassable
# when NO point in it is standable.  Blocking the whole cell that merely
# contains a prop's anchor would invent obstructions the game does not have.
PLAYER_HALF_WIDTH = 12.0
PLAYER_HALF_HEIGHT = 8.0
CELL_SAMPLES = 5


def blocked_prop_cells(
        props: list[dict[str, Any]]) -> set[tuple[int, int]]:
    solids = [
        (prop["x"], prop["y"],
         prop["half_width"] + PLAYER_HALF_WIDTH,
         prop["half_height"] + PLAYER_HALF_HEIGHT)
        for prop in props
        if (prop["animated"] and
            SURFACE_SLOT_CLASSES[prop["slot"]] == SOLID) or
        (not prop["animated"] and
         prop["half_width"] > 0.0 and prop["half_height"] > 0.0)
    ]
    if not solids:
        return set()
    blocked: set[tuple[int, int]] = set()
    for row in range(ROOM_ROWS):
        for column in range(ROOM_COLUMNS):
            standable = False
            for sample_y in range(CELL_SAMPLES):
                for sample_x in range(CELL_SAMPLES):
                    point_x = (column * LOGICAL_TILE +
                               (sample_x + 0.5) * LOGICAL_TILE /
                               CELL_SAMPLES)
                    point_y = (row * LOGICAL_TILE +
                               (sample_y + 0.5) * LOGICAL_TILE /
                               CELL_SAMPLES)
                    if all(
                            ((point_x - x) / w) ** 2 +
                            ((point_y - y) / h) ** 2 >= 1.0
                            for x, y, w, h in solids):
                        standable = True
                        break
                if standable:
                    break
            if not standable:
                blocked.add((column, row))
    return blocked


def check_tile_collision(entry: RoomLayers, errors: list[str]) -> None:
    """Art and collision must explain each other (contract 7.1, 3.1)."""
    label = f"{entry.room_id}.layers"
    for row in range(ROOM_ROWS):
        for column in range(ROOM_COLUMNS):
            ground = entry.tile("ground", column, row)
            structure = entry.tile("structure", column, row)
            actual = entry.cell_class(column, row)
            governing = entry.tile_class(
                structure if structure >= 0 else ground)
            if governing == SOLID and actual != SOLID:
                source = "structure" if structure >= 0 else "ground"
                slot = structure if structure >= 0 else ground
                errors.append(
                    f"{label} cell ({column},{row}) draws solid {source} "
                    f"slot {slot} but collision is "
                    f"{CLASS_NAMES[actual]}; mark it '#'")
            elif governing == HAZARD and actual not in (HAZARD, SOLID):
                errors.append(
                    f"{label} cell ({column},{row}) draws a hazard tile "
                    f"but collision is {CLASS_NAMES[actual]}; mark it "
                    "'~' or '#'")
            if actual == SOLID and governing != SOLID and \
                    (column, row) not in entry.solid_prop_cells:
                errors.append(
                    f"{label} cell ({column},{row}) is solid but nothing "
                    "solid is visible on structure; draw the blocker or "
                    "clear the collision cell")
            if actual == HAZARD and governing != HAZARD:
                errors.append(
                    f"{label} cell ({column},{row}) is a hazard but no "
                    "hazard tile is visible there")
            for name in DECORATION_GRIDS:
                slot = entry.tile(name, column, row)
                if slot >= 0 and entry.tile_class(slot) != WALKABLE:
                    errors.append(
                        f"{label}.{name} cell ({column},{row}) uses slot "
                        f"{slot}, which is "
                        f"{CLASS_NAMES[entry.tile_class(slot)]}; "
                        "decoration must never change collision")


def check_overhead(room: dict[str, Any], entry: RoomLayers,
                   errors: list[str]) -> None:
    covered: list[tuple[str, float, float]] = [
        (f"pickup {item['id']}", *item["position"])
        for item in room["pickups"]
    ] + [
        (f"npc {npc['id']}", *npc["position"]) for npc in room["npcs"]
    ]
    for name, x, y in covered:
        column, row = cell_of(x, y)
        if entry.tile("decoration_high", column, row) >= 0:
            errors.append(
                f"{entry.room_id}.layers.decoration_high cell "
                f"({column},{row}) permanently covers {name}; move the "
                "overhead piece or the object")


def check_openings(room: dict[str, Any], entry: RoomLayers,
                   spawns: list[tuple[str, float, float]],
                   errors: list[str]) -> None:
    label = f"{entry.room_id}.layers"
    blocked = [
        (f"prop {prop['kind']}", prop["x"], prop["y"])
        for prop in entry.props if not prop["animated"]
    ] + [
        (f"npc {npc['id']}", *npc["position"]) for npc in room["npcs"]
    ] + [
        (f"enemy {enemy['archetype']}", *enemy["position"])
        for enemy in room["enemies"]
    ]
    blocked_cells: dict[tuple[int, int], str] = {}
    for name, x, y in blocked:
        blocked_cells.setdefault(cell_of(x, y), name)

    open_edges: set[tuple[int, int]] = set()
    for exit_data, (direction, x, y) in zip(room["exits"], spawns):
        perpendicular = spawn_perpendicular(direction, x, y)
        limit = perpendicular_limit(direction)
        lane = lane_cells(direction, perpendicular)
        for offset in (-1, 0, 1):
            index = perpendicular + offset
            if 0 <= index < limit:
                open_edges.add(lane_cells(direction, index, 1)[0])
        solid = [
            cell for cell in lane
            if entry.cell_class(*cell) != WALKABLE
        ]
        if solid:
            column, row = solid[0]
            errors.append(
                f"{label}: the {direction} exit opening lane is blocked "
                f"at cell ({column},{row}) "
                f"({CLASS_NAMES[entry.cell_class(column, row)]}); the "
                f"edge cell and the first {LANE_DEPTH - 1} cells inward "
                "must be walkable")
        widened = False
        for offset in (-1, 1):
            index = perpendicular + offset
            if not 0 <= index < limit:
                continue
            if all(entry.cell_class(*cell) == WALKABLE
                   for cell in lane_cells(direction, index)):
                widened = True
        if not widened:
            errors.append(
                f"{label}: the {direction} exit opening is only one cell "
                "wide; contract 7.2 requires a two-cell framed opening")
        for cell in lane:
            if cell in blocked_cells:
                errors.append(
                    f"{label}: {blocked_cells[cell]} stands in the "
                    f"{direction} exit opening at cell {cell}; keep the "
                    "lane clear")
        if exit_data.get("requires_key"):
            door_slots = (SURFACE_DOOR_SLOTS if entry.page in SURFACE_PAGES
                          else INTERIOR_DOOR_SLOTS)
            opening = {
                cell
                for offset in (-1, 0, 1)
                if 0 <= perpendicular + offset < limit
                for cell in lane_cells(direction, perpendicular + offset)
            }
            visible = any(
                entry.tile(name, *cell) in door_slots
                for cell in opening for name in TILE_GRIDS
            ) or any(
                prop["kind"] in DOOR_PROP_KINDS and
                cell_of(prop["x"], prop["y"]) in opening
                for prop in entry.props
            )
            if not visible:
                errors.append(
                    f"{label}: the {direction} exit is gated but its "
                    "opening shows no door state; place a door tile or a "
                    "door prop so the lock is visible")

    for column in range(ROOM_COLUMNS):
        for row in range(ROOM_ROWS):
            if 0 < column < ROOM_COLUMNS - 1 and 0 < row < ROOM_ROWS - 1:
                continue
            if (column, row) in open_edges:
                continue
            if entry.cell_class(column, row) != SOLID:
                errors.append(
                    f"{label}: edge cell ({column},{row}) is "
                    f"{CLASS_NAMES[entry.cell_class(column, row)]} but is "
                    "not an exit opening; close every other edge cell")
            elif entry.tile("structure", column, row) < 0 and \
                    entry.tile_class(
                        entry.tile("ground", column, row)) != SOLID:
                errors.append(
                    f"{label}: edge cell ({column},{row}) blocks movement "
                    "with nothing drawn on structure; close it visibly")


def entry_volumes(room: dict[str, Any], entry: RoomLayers,
                  spawns: list[tuple[str, float, float]],
                  errors: list[str]) -> list[dict[str, Any]]:
    """Declared plus graph-derived safe-return volumes."""
    label = f"{entry.room_id}.layers.entry_safety"
    declared = {volume["direction"] for volume in entry.entry_safety}
    wanted = {direction for direction, _, _ in spawns}
    if declared != wanted:
        errors.append(
            f"{label} covers {sorted(declared)} but the room has exits "
            f"{sorted(wanted)}; author one volume per exit")
    allowed: dict[str, set[tuple[float, float]]] = {
        direction: {(x, y)} for direction, x, y in spawns
    }
    for exit_data in room["exits"]:
        spawn = exit_data["spawn"]
        allowed.setdefault(exit_data["direction"], set()).add(
            (float(spawn[0]), float(spawn[1])))
    for volume in entry.entry_safety:
        direction = volume["direction"]
        if direction in allowed and \
                (volume["x"], volume["y"]) not in allowed[direction]:
            errors.append(
                f"{label}: the {direction} volume sits at "
                f"({volume['x']:g},{volume['y']:g}) but that exit spawns "
                "at " + " or ".join(
                    f"({x:g},{y:g})"
                    for x, y in sorted(allowed[direction])))
    volumes = [
        {"label": f"the declared {volume['direction']} entry volume",
         "x": volume["x"], "y": volume["y"], "radius": volume["radius"]}
        for volume in entry.entry_safety
    ]
    known = {(volume["x"], volume["y"]) for volume in volumes}
    for direction, x, y in spawns:
        if (x, y) not in known:
            volumes.append({
                "label": f"the {direction} entry spawn volume",
                "x": x, "y": y, "radius": ENTRY_SAFETY_RADIUS,
            })
    return volumes


def check_actor_placement(room: dict[str, Any], entry: RoomLayers,
                          volumes: list[dict[str, Any]],
                          errors: list[str]) -> None:
    label = f"{entry.room_id}.layers"
    actors: list[tuple[str, float, float, float, float]] = [
        (f"prop {prop['kind']} (atlas {prop['atlas_index']})",
         prop["x"], prop["y"], prop["half_width"], prop["half_height"])
        for prop in entry.props
    ]
    actors += [
        (f"npc {npc['id']}", npc["position"][0], npc["position"][1],
         0.0, 0.0) for npc in room["npcs"]
    ]
    actors += [
        (f"enemy {enemy['archetype']}", enemy["position"][0],
         enemy["position"][1], 0.0, 0.0) for enemy in room["enemies"]
    ]
    actors += [
        (f"pickup {item['id']}", item["position"][0],
         item["position"][1], 0.0, 0.0) for item in room["pickups"]
    ]
    for name, x, y, half_width, half_height in actors:
        column, row = cell_of(x, y)
        if entry.cell_class(column, row) == SOLID:
            errors.append(
                f"{label}: {name} stands in solid cell ({column},{row}); "
                "move it onto a walkable cell")
        for volume in volumes:
            gap_x = max(0.0, abs(x - volume["x"]) - half_width)
            gap_y = max(0.0, abs(y - volume["y"]) - half_height)
            if gap_x * gap_x + gap_y * gap_y < \
                    volume["radius"] * volume["radius"]:
                errors.append(
                    f"{label}: {name} intrudes into {volume['label']} at "
                    f"({volume['x']:g},{volume['y']:g}) radius "
                    f"{volume['radius']:g}; keep entry volumes clear")
    for volume in volumes:
        for column in range(ROOM_COLUMNS):
            for row in range(ROOM_ROWS):
                centre_x, centre_y = cell_centre(column, row)
                offset_x = centre_x - volume["x"]
                offset_y = centre_y - volume["y"]
                if offset_x * offset_x + offset_y * offset_y >= \
                        volume["radius"] * volume["radius"]:
                    continue
                if entry.cell_class(column, row) != WALKABLE:
                    errors.append(
                        f"{label}: cell ({column},{row}) inside "
                        f"{volume['label']} is "
                        f"{CLASS_NAMES[entry.cell_class(column, row)]}; "
                        "entry volumes must be clear")


def check_reachability(room: dict[str, Any], entry: RoomLayers,
                       spawns: list[tuple[str, float, float]],
                       start_spawn: tuple[float, float] | None,
                       errors: list[str]) -> set[tuple[int, int]]:
    label = f"{entry.room_id}.layers"
    walkable = entry.walkable_cells()
    sources: list[tuple[int, int]] = []
    for direction, x, y in spawns:
        cell = cell_of(x, y)
        if cell not in walkable:
            errors.append(
                f"{label}: the {direction} entry spawn cell {cell} is "
                f"{CLASS_NAMES[entry.cell_class(*cell)]}; a spawn point "
                "must be walkable")
        else:
            sources.append(cell)
    if start_spawn is not None:
        cell = cell_of(*start_spawn)
        if cell not in walkable:
            errors.append(
                f"{label}: the campaign start spawn cell {cell} is "
                f"{CLASS_NAMES[entry.cell_class(*cell)]}")
        else:
            sources.append(cell)
    if not sources:
        return set()
    # One component must serve every entry, so flood from the first and
    # prove the rest of the room joins it.
    reached = flood_walkable(walkable, sources[:1])
    for cell in sources[1:]:
        if cell not in reached:
            errors.append(
                f"{label}: entry spawn {cell} is cut off from entry spawn "
                f"{sources[0]}; every entry must share one walkable "
                "region")
    targets: list[tuple[str, tuple[int, int]]] = [
        (f"pickup {item['id']}", cell_of(*item["position"]))
        for item in room["pickups"]
    ] + [
        (f"npc {npc['id']}", cell_of(*npc["position"]))
        for npc in room["npcs"]
    ] + [
        (f"the {direction} exit opening",
         lane_cells(direction, spawn_perpendicular(direction, x, y), 1)[0])
        for direction, x, y in spawns
    ]
    for name, cell in targets:
        if cell not in reached:
            errors.append(
                f"{label}: {name} at cell {cell} is not reachable by a "
                "4-connected walk from every entry spawn")
    isolated = sorted(walkable - reached)
    if isolated:
        errors.append(
            f"{label}: {len(isolated)} walkable cells form pockets that "
            f"no entry spawn can reach, starting at {isolated[0]}; "
            "connect or close them")
    return reached


def largest_open_rect(entry: RoomLayers,
                      occupied: set[tuple[int, int]]) -> bool:
    """True when an undesigned open rectangle exceeds the doc's limit."""
    plain_columns = [0] * ROOM_COLUMNS
    for column in range(ROOM_COLUMNS):
        mask = 0
        for row in range(ROOM_ROWS):
            if entry.cell_class(column, row) != WALKABLE:
                continue
            if (column, row) in occupied:
                continue
            if any(entry.tile(name, column, row) >= 0
                   for name in DECORATION_GRIDS):
                continue
            mask |= 1 << row
        plain_columns[column] = mask
    for top in range(ROOM_ROWS - OPEN_RECT_ROWS + 1):
        for bottom in range(top + OPEN_RECT_ROWS - 1, ROOM_ROWS):
            span = 0
            for row in range(top, bottom + 1):
                span |= 1 << row
            run = 0
            for column in range(ROOM_COLUMNS):
                run = run + 1 if plain_columns[column] & span == span else 0
                if run >= OPEN_RECT_COLUMNS:
                    return True
    return False


def check_composition(room: dict[str, Any], entry: RoomLayers,
                      errors: list[str]) -> float:
    label = f"{entry.room_id}.layers"
    walkable = len(entry.walkable_cells())
    percentage = 100.0 * walkable / ROOM_CELL_COUNT
    key = "lair-boss" if room["kind"] == "lair" and room["boss"] \
        else room["kind"]
    low, high = WALKABLE_BANDS[key]
    if not low <= percentage <= high:
        errors.append(
            f"{label}: {percentage:.1f}% of cells are walkable but a "
            f"{key} room must stay between {low:g}% and {high:g}% "
            f"({walkable} of {ROOM_CELL_COUNT} cells)")
    scene = (len(entry.props) + len(room["npcs"]) + len(room["pickups"]) +
             len(room["enemies"]) + 1)
    if scene > SCENE_BUDGET:
        errors.append(
            f"{label}: {scene} scene entries exceed the {SCENE_BUDGET} "
            "per-room budget from contract 3.2")
    if room["kind"] == "overworld":
        occupied = {
            cell_of(prop["x"], prop["y"]) for prop in entry.props
        } | {
            cell_of(*npc["position"]) for npc in room["npcs"]
        } | {
            cell_of(*enemy["position"]) for enemy in room["enemies"]
        } | {
            cell_of(*item["position"]) for item in room["pickups"]
        }
        if largest_open_rect(entry, occupied):
            errors.append(
                f"{label}: an open {OPEN_RECT_COLUMNS}x{OPEN_RECT_ROWS} "
                "rectangle carries no obstacle, decoration or actor; "
                "wilderness rooms may not leave a purposeless open field")
    return percentage


def check_boss_arena(room: dict[str, Any], entry: RoomLayers,
                     spawns: list[tuple[str, float, float]],
                     reached: set[tuple[int, int]],
                     errors: list[str]) -> None:
    if not room["boss"]:
        return
    label = f"{entry.room_id}.layers"
    for enemy in room["enemies"]:
        if not enemy.get("boss", False):
            continue
        column, row = cell_of(*enemy["position"])
        span = BOSS_FOOTPRINT_RADIUS_CELLS
        footprint = [
            (column + offset_column, row + offset_row)
            for offset_column in range(-span, span + 1)
            for offset_row in range(-span, span + 1)
        ]
        outside = [
            cell for cell in footprint
            if not inside_room(*cell) or cell not in reached
        ]
        if outside:
            errors.append(
                f"{label}: the arena does not contain the "
                f"{enemy['archetype']} footprint; cell {outside[0]} is "
                "blocked or cut off from the entries")
    for direction, x, y in spawns:
        if cell_of(x, y) not in reached:
            errors.append(
                f"{label}: the {direction} entry safety is outside the "
                "boss arena; the arena must contain every entry")


def check_signatures(rooms: list[dict[str, Any]],
                     parsed: dict[str, RoomLayers],
                     errors: list[str]) -> tuple[int, int]:
    by_grid: dict[tuple[str, ...], list[str]] = {}
    by_signature: dict[str, set[tuple[str, ...]]] = {}
    for room in rooms:
        entry = parsed.get(room["id"])
        if entry is None:
            continue
        by_grid.setdefault(entry.grid_key, []).append(entry.room_id)
        by_signature.setdefault(entry.signature, set()).add(entry.grid_key)
    duplicates = 0
    for room_ids in by_grid.values():
        signatures = {parsed[room_id].signature for room_id in room_ids}
        if len(signatures) != 1:
            errors.append(
                f"{room_ids[0]}: rooms {sorted(room_ids)} share identical "
                f"grids but declare signatures {sorted(signatures)}; the "
                "signature must be a function of the five grids")
        if len(room_ids) == 1:
            continue
        originals = [
            room_id for room_id in room_ids
            if parsed[room_id].duplicate_of is None
        ]
        duplicates += len(room_ids) - 1
        if len(originals) != 1:
            errors.append(
                f"{room_ids[0]}: rooms {sorted(room_ids)} repeat the same "
                "authored layers; exactly one may omit duplicate_of and "
                "the rest must name it as an intentional state copy")
    for room_id, entry in parsed.items():
        named = entry.duplicate_of
        if named is None:
            continue
        if named not in parsed:
            errors.append(
                f"{room_id}.layers.duplicate_of names unknown room "
                f"{named!r}")
        elif named == room_id:
            errors.append(
                f"{room_id}.layers.duplicate_of names itself; only a copy "
                "may carry the field")
        elif parsed[named].grid_key != entry.grid_key:
            errors.append(
                f"{room_id}.layers.duplicate_of names {named!r}, whose "
                "grids differ; point it at the room it really copies")
    for signature, keys in by_signature.items():
        if len(keys) > 1:
            errors.append(
                f"signature {signature} is claimed by rooms with "
                "different grids; signatures must stay unique across the "
                "campaign")
    return len(by_signature), duplicates


def echo_anchor_preserved(echo: RoomLayers, hearth: RoomLayers,
                          echo_room: dict[str, Any],
                          hearth_room: dict[str, Any]) -> bool:
    declared = echo_room["layers"].get("echo_anchor")
    if isinstance(declared, str) and declared:
        return True
    hearth_props = {
        (prop["kind"], prop["x"], prop["y"]) for prop in hearth.props
    }
    if any((prop["kind"], prop["x"], prop["y"]) in hearth_props
           for prop in echo.props):
        return True
    shared = 0
    for row in range(1, ROOM_ROWS - 1):
        for column in range(1, ROOM_COLUMNS - 1):
            slot = echo.tile("structure", column, row)
            if slot >= 0 and slot == hearth.tile("structure", column, row):
                shared += 1
    return shared >= ECHO_ANCHOR_CELLS


def route_shape(room: dict[str, Any],
                by_id: dict[str, dict[str, Any]]) -> set[tuple[Any, ...]]:
    """Exit shape ignoring which layer the neighbours live on.

    address_graph() records the target layer, so an Echo room always
    differs from its Hearthside counterpart there; the paired-layer
    comparison needs the layer-agnostic shape.
    """
    return {
        (exit_data["direction"], *by_id[exit_data["target"]]["address"])
        for exit_data in room["exits"]
    }


def check_echo_pairs(rooms: list[dict[str, Any]],
                     parsed: dict[str, RoomLayers],
                     by_id: dict[str, dict[str, Any]],
                     surface_by_address: dict[tuple[Any, ...],
                                              dict[str, Any]],
                     errors: list[str]) -> int:
    material = 0
    for room in rooms:
        if room["layer"] != "echo" or room["kind"] not in SURFACE_KINDS:
            continue
        counterpart = surface_by_address.get(
            ("hearthside", *room["address"]))
        if counterpart is None:
            continue
        echo = parsed.get(room["id"])
        hearth = parsed.get(counterpart["id"])
        if echo is None or hearth is None:
            continue
        if not echo_anchor_preserved(echo, hearth, room, counterpart):
            errors.append(
                f"{room['id']}.layers preserves no anchor landmark from "
                f"{counterpart['id']}; keep a shared structure mass or a "
                "shared landmark prop, or declare layers.echo_anchor")
        flips = sum(
            1 for index in range(ROOM_CELL_COUNT)
            if (echo.collision[index] == WALKABLE) !=
            (hearth.collision[index] == WALKABLE)
        )
        rerouted = flips >= ECHO_MATERIAL_FLIPS or \
            route_shape(room, by_id) != route_shape(counterpart, by_id)
        if not rerouted:
            errors.append(
                f"{room['id']}.layers changes only {flips} walkable cells "
                f"against {counterpart['id']}; an Echo room must "
                "materially change collision or route, not just palette")
        else:
            material += 1
    if material < REQUIRED_ECHO_MATERIAL_PAIRS:
        errors.append(
            f"only {material} Echo pairs materially differ in their "
            f"authored layers; contract 7.7 requires at least "
            f"{REQUIRED_ECHO_MATERIAL_PAIRS}")
    return material


def enemy_home_regions(rooms: list[dict[str, Any]],
                       regions: list[str]) -> dict[str, str]:
    """Plurality region per archetype, tie-broken by region order."""
    counts: dict[str, dict[str, int]] = {}
    for room in rooms:
        for enemy in room["enemies"]:
            tally = counts.setdefault(enemy["archetype"], {})
            tally[room["region"]] = tally.get(room["region"], 0) + 1
    return {
        archetype: min(
            tally, key=lambda region: (-tally[region],
                                       regions.index(region)))
        for archetype, tally in counts.items()
    }


def validate_layers(data: dict[str, Any],
                    by_id: dict[str, dict[str, Any]],
                    surface_by_address: dict[tuple[Any, ...],
                                             dict[str, Any]]
                    ) -> tuple[dict[str, RoomLayers], dict[str, Any]]:
    rooms = data["rooms"]
    regions = data["regions"]
    errors: list[str] = []
    parsed: dict[str, RoomLayers] = {}
    for room in rooms:
        entry = parse_room_layers(room, regions, errors)
        if entry is not None:
            parsed[room["id"]] = entry
    home_regions = enemy_home_regions(rooms, regions)
    walkable_by_kind: dict[str, list[float]] = {}
    pages: dict[str, int] = {}
    natives: list[tuple[str, int, int]] = []
    animated = 0
    for room in rooms:
        entry = parsed.get(room["id"])
        native = sum(
            1 for enemy in room["enemies"]
            if home_regions.get(enemy["archetype"]) == room["region"])
        natives.append(
            (room["id"], native, len(room["enemies"]) - native))
        if entry is None:
            continue
        pages[entry.page] = pages.get(entry.page, 0) + 1
        animated += sum(1 for prop in entry.props if prop["animated"])
        spawns = entry_spawns(room, by_id)
        start_spawn = None
        if data["start"]["room"] == room["id"]:
            spawn = data["start"]["spawn"]
            start_spawn = (float(spawn[0]), float(spawn[1]))
        check_tile_collision(entry, errors)
        check_overhead(room, entry, errors)
        check_openings(room, entry, spawns, errors)
        volumes = entry_volumes(room, entry, spawns, errors)
        check_actor_placement(room, entry, volumes, errors)
        reached = check_reachability(
            room, entry, spawns, start_spawn, errors)
        percentage = check_composition(room, entry, errors)
        check_boss_arena(room, entry, spawns, reached, errors)
        key = "lair-boss" if room["kind"] == "lair" and room["boss"] \
            else room["kind"]
        walkable_by_kind.setdefault(key, []).append(percentage)
    unique_signatures, duplicates = check_signatures(rooms, parsed, errors)
    material = check_echo_pairs(
        rooms, parsed, by_id, surface_by_address, errors)
    if errors:
        shown = errors[:MAX_REPORTED_ERRORS]
        remainder = len(errors) - len(shown)
        report = "\n".join(f"  - {message}" for message in shown)
        if remainder:
            report += f"\n  - ... and {remainder} further layer problems"
        raise ValueError(
            f"authored room layers rejected ({len(errors)} problems):\n"
            + report)
    return parsed, {
        "rooms": len(rooms),
        "layers": len(parsed),
        "pages": pages,
        "walkable": walkable_by_kind,
        "echo_material": material,
        "signatures": unique_signatures,
        "duplicates": duplicates,
        "props": sum(len(entry.props) for entry in parsed.values()),
        "animated": animated,
        "natives": natives,
    }


def validate_world(data: dict[str, Any]
                   ) -> tuple[dict[str, int], dict[str, RoomLayers],
                              dict[str, Any]]:
    require(data.get("schema_version") == 3,
            "world schema_version must be 3")
    require(data.get("logical_room") == {
        "width": 512, "height": 352, "tile_size": 32,
        "columns": 16, "rows": 11,
    }, "logical room contract changed")
    require(data.get("address_grid") == {"columns": 16, "rows": 8},
            "address grid contract changed")
    layers = data.get("layers")
    regions = data.get("regions")
    rooms = data.get("rooms")
    require(layers == ["hearthside", "echo"],
            "world layers must retain hearthside and echo order")
    require(isinstance(regions, list) and len(regions) == 6 and
            len(set(regions)) == 6,
            "world must name six unique regions")
    require(isinstance(rooms, list) and rooms and len(rooms) <= 256,
            "world must contain at most 256 rooms")

    by_id: dict[str, dict[str, Any]] = {}
    surface_addresses: set[tuple[str, int, int]] = set()
    kind_counts = {kind: 0 for kind in ROOM_KINDS}
    surface_counts = {layer: 0 for layer in layers}
    pickup_kinds: set[str] = set()
    pickup_ids: set[str] = set()
    standard_enemies: set[str] = set()
    elite_enemies: set[str] = set()
    bosses: set[str] = set()
    minigames: set[str] = set()
    lair_sites: set[str] = set()
    shop_settlements = 0

    for room_index, value in enumerate(rooms):
        label = f"room[{room_index}]"
        require(isinstance(value, dict), f"{label} must be an object")
        room_id = value.get("id")
        require(isinstance(room_id, str) and room_id,
                f"{label} has no id")
        require(room_id not in by_id, f"duplicate room id {room_id}")
        by_id[room_id] = value
        kind = value.get("kind")
        layer = value.get("layer")
        require(kind in ROOM_KINDS,
                f"{room_id} has unknown kind {kind!r}")
        require(layer in layers, f"{room_id} has unknown layer")
        kind_counts[kind] += 1
        if kind in SURFACE_KINDS:
            surface_counts[layer] += 1
        address = value.get("address")
        require(isinstance(address, list) and len(address) == 2 and
                all(isinstance(item, int) for item in address),
                f"{room_id} has invalid address")
        x, y = address
        require(0 <= x < 16 and 0 <= y < 8,
                f"{room_id} address is outside the grid")
        if kind in SURFACE_KINDS:
            address_key = (layer, x, y)
            require(address_key not in surface_addresses,
                    f"{room_id} duplicates surface address {address_key}")
            surface_addresses.add(address_key)
        require(value.get("region") in regions,
                f"{room_id} has unknown region")
        require(value.get("theme") in {
            "hearthside", "echo", "interiors", "lairs",
        }, f"{room_id} has unknown theme")
        site = value.get("site")
        site_index = value.get("site_index")
        require(site is None or isinstance(site, str) and site,
                f"{room_id} has invalid site")
        require(isinstance(site_index, int) and -1 <= site_index < 7,
                f"{room_id} has invalid site index")
        require((site is None) == (site_index == -1),
                f"{room_id} site identity is incomplete")
        if kind == "lair":
            require(site is not None, f"{room_id} lair has no site")
            lair_sites.add(site)
        require(isinstance(value.get("phase_gate"), bool),
                f"{room_id} has invalid phase gate")
        game = value.get("minigame")
        require(game is None or game in MINIGAMES,
                f"{room_id} has invalid minigame")
        if game is not None:
            minigames.add(game)
        require(isinstance(value.get("echo_changed"), bool),
                f"{room_id} has invalid Echo-change marker")

        exits = value.get("exits")
        enemies = value.get("enemies")
        npcs = value.get("npcs")
        pickups = value.get("pickups")
        require(isinstance(exits, list) and len(exits) <= 4,
                f"{room_id} has invalid exits")
        require(isinstance(enemies, list) and len(enemies) <= 16,
                f"{room_id} has invalid enemies")
        require(isinstance(npcs, list), f"{room_id} has invalid npcs")
        require(isinstance(pickups, list),
                f"{room_id} has invalid pickups")
        directions: set[str] = set()
        for exit_index, exit_data in enumerate(exits):
            exit_label = f"{room_id}.exit[{exit_index}]"
            direction = exit_data.get("direction")
            require(direction in DIRECTIONS and direction not in directions,
                    f"{exit_label} has invalid or duplicate direction")
            directions.add(direction)
            require(isinstance(exit_data.get("target"), str),
                    f"{exit_label} has no target")
            validate_point(exit_data.get("spawn"), f"{exit_label}.spawn")
            names(exit_data.get("requires"), f"{exit_label}.requires")
            require(isinstance(exit_data.get("requires_key", False), bool),
                    f"{exit_label} has invalid key lock")
            if exit_data.get("requires_key"):
                require(site is not None,
                        f"{exit_label} key lock is outside a lair site")

        room_has_boss = False
        for enemy_index, enemy_data in enumerate(enemies):
            enemy_label = f"{room_id}.enemy[{enemy_index}]"
            archetype = enemy_data.get("archetype")
            require(isinstance(archetype, str) and archetype,
                    f"{enemy_label} has no archetype")
            validate_point(enemy_data.get("position"),
                           f"{enemy_label}.position")
            require(isinstance(enemy_data.get("vitality"), int) and
                    enemy_data["vitality"] > 0,
                    f"{enemy_label} has invalid vitality")
            atlas_index = enemy_data.get("atlas_index")
            require(isinstance(atlas_index, int) and
                    0 <= atlas_index < 24,
                    f"{enemy_label} has invalid atlas index")
            require(isinstance(enemy_data.get("ranged"), bool),
                    f"{enemy_label} has invalid ranged flag")
            is_boss = enemy_data.get("boss", False)
            require(isinstance(is_boss, bool),
                    f"{enemy_label} has invalid boss flag")
            boss_atlas = enemy_data.get("boss_atlas_index", -1)
            require(isinstance(boss_atlas, int) and -1 <= boss_atlas < 6,
                    f"{enemy_label} has invalid boss atlas index")
            if is_boss:
                room_has_boss = True
                bosses.add(archetype)
            elif archetype in REQUIRED_ELITES:
                elite_enemies.add(archetype)
            elif archetype in REQUIRED_STANDARD_ENEMIES:
                standard_enemies.add(archetype)
        require(value.get("boss") == room_has_boss,
                f"{room_id} boss metadata disagrees")
        names(value.get("grants"), f"{room_id}.grants")
        if value.get("grants") is not None:
            require(room_has_boss,
                    f"{room_id} grants a clear flag without a boss")

        for npc_index, npc in enumerate(npcs):
            npc_label = f"{room_id}.npc[{npc_index}]"
            require(isinstance(npc.get("id"), str) and npc["id"],
                    f"{npc_label} has no id")
            validate_point(npc.get("position"),
                           f"{npc_label}.position")
            require(isinstance(npc.get("atlas_index"), int) and
                    0 <= npc["atlas_index"] < 16,
                    f"{npc_label} has invalid atlas index")
        for pickup_index, item in enumerate(pickups):
            pickup_label = f"{room_id}.pickup[{pickup_index}]"
            require(isinstance(item.get("id"), str) and item["id"],
                    f"{pickup_label} has no id")
            require(item["id"] not in pickup_ids,
                    f"duplicate pickup id {item['id']}")
            pickup_ids.add(item["id"])
            kind_name = item.get("kind")
            require(kind_name in PICKUP_KINDS,
                    f"{pickup_label} has unknown kind")
            pickup_kinds.add(kind_name)
            validate_point(item.get("position"),
                           f"{pickup_label}.position")
        shop = value.get("shop")
        require(isinstance(shop, bool),
                f"{room_id} has invalid shop flag")
        if kind == "settlement" and shop and len(npcs) >= 2:
            shop_settlements += 1

    undirected_exits: set[tuple[str, str]] = set()
    for room_id, value in by_id.items():
        for exit_data in value["exits"]:
            target_id = exit_data["target"]
            require(target_id in by_id,
                    f"{room_id} exits to missing room {target_id}")
            opposite = OPPOSITE[exit_data["direction"]]
            target_exits = by_id[target_id]["exits"]
            reverse = next((
                candidate for candidate in target_exits
                if candidate["direction"] == opposite and
                candidate["target"] == room_id
            ), None)
            require(reverse is not None,
                    f"{room_id} -> {target_id} is not reciprocal")
            if exit_data.get("requires_key"):
                require(reverse.get("requires_key", False),
                        f"{room_id} key door is not shared by both sides")
            undirected_exits.add(tuple(sorted((room_id, target_id))))
    require(len(undirected_exits) <= 512,
            "world exceeds persistent exit capacity")

    start = data.get("start")
    require(isinstance(start, dict) and start.get("room") in by_id,
            "world start room is missing")
    validate_point(start.get("spawn"), "start.spawn")
    require(len(pickup_ids) <= 512,
            "world exceeds persistent pickup capacity")

    prefix = rooms[:15]
    slice_contract = data.get("vertical_slice")
    require(isinstance(slice_contract, dict),
            "vertical_slice contract is missing")
    prefix_counts = {kind: 0 for kind in ROOM_KINDS}
    prefix_pickups: set[str] = set()
    prefix_archetypes: set[str] = set()
    prefix_bosses = 0
    prefix_shop = False
    for value in prefix:
        prefix_counts[value["kind"]] += 1
        prefix_pickups.update(item["kind"] for item in value["pickups"])
        prefix_archetypes.update(
            item["archetype"] for item in value["enemies"]
            if not item.get("boss", False))
        prefix_bosses += int(value["boss"])
        prefix_shop = prefix_shop or (
            value["kind"] == "settlement" and value["shop"] and
            len(value["npcs"]) >= 2)
    for kind, key in (
        ("overworld", "overworld_rooms"),
        ("settlement", "settlement_rooms"),
        ("cave", "cave_rooms"),
        ("lair", "lair_rooms"),
    ):
        require(prefix_counts[kind] == slice_contract.get(key),
                f"vertical slice {kind} prefix changed")
    require(len(prefix_archetypes) >=
            slice_contract.get("required_enemy_archetypes", 0),
            "vertical slice enemy coverage changed")
    require(prefix_bosses >= slice_contract.get("required_bosses", 0) and
            prefix_shop and REQUIRED_SLICE_PICKUPS <= prefix_pickups,
            "vertical slice content contract changed")

    campaign = data.get("campaign")
    require(isinstance(campaign, dict),
            "campaign contract is missing")
    require(surface_counts["hearthside"] ==
            campaign.get("hearthside_surface_rooms") == 88,
            "campaign must have 88 Hearthside surface rooms")
    require(surface_counts["echo"] ==
            campaign.get("echo_surface_rooms") == 48,
            "campaign must have 48 Echo surface rooms")
    require(kind_counts["settlement"] ==
            campaign.get("settlements") == 4 and
            shop_settlements == 4,
            "campaign must have four inhabited settlement services")
    require(kind_counts["cave"] ==
            campaign.get("caves_and_interiors") == 20,
            "campaign must have twenty caves/interiors")
    require(REQUIRED_STANDARD_ENEMIES <= standard_enemies,
            "campaign lacks standard enemy archetypes: " +
            ", ".join(sorted(REQUIRED_STANDARD_ENEMIES - standard_enemies)))
    require(REQUIRED_ELITES <= elite_enemies,
            "campaign lacks regional elites: " +
            ", ".join(sorted(REQUIRED_ELITES - elite_enemies)))
    require(REQUIRED_BOSSES <= bosses,
            "campaign lacks regional/final bosses: " +
            ", ".join(sorted(REQUIRED_BOSSES - bosses)))
    require(REQUIRED_LAIR_SITES <= lair_sites and
            "null-hearth" in lair_sites,
            "campaign lacks required lair sites")
    require(minigames == MINIGAMES,
            "campaign must place all three minigames")

    surface_by_address = {
        (value["layer"], *value["address"]): value
        for value in rooms if value["kind"] in SURFACE_KINDS
    }
    changed_echo = 0
    for value in rooms:
        if value["layer"] != "echo" or \
                value["kind"] not in SURFACE_KINDS:
            continue
        counterpart = surface_by_address.get(
            ("hearthside", *value["address"]))
        require(counterpart is not None,
                f"{value['id']} has no Hearthside coordinate")
        if value["echo_changed"]:
            require(address_graph(value, by_id) !=
                    address_graph(counterpart, by_id),
                    f"{value['id']} is marked changed without a graph change")
            changed_echo += 1
    require(changed_echo >=
            campaign.get("materially_changed_echo_rooms", 0) >= 32,
            "campaign lacks 32 materially changed Echo rooms")

    for tool, home_site in TOOL_HOME_SITES.items():
        gate_edges = {
            tuple(sorted((value["id"], exit_data["target"])))
            for value in rooms
            for exit_data in value["exits"]
            if tool in names(
                exit_data.get("requires"),
                f"{value['id']}.exit.requires")
        }
        outside_edges = {
            edge for edge in gate_edges
            if by_id[edge[0]].get("site") != home_site and
            by_id[edge[1]].get("site") != home_site
        }
        pickup_rooms = {
            value["id"] for value in rooms
            if any(item["kind"] == tool for item in value["pickups"])
        }
        require(any(by_id[room_id].get("site") == home_site
                    for room_id in pickup_rooms),
                f"{tool} is not taught in its home site")
        require(len(outside_edges) >= 3,
                f"{tool} lacks three outside-world callbacks")
        require(any(
            by_id[edge[0]]["layer"] == "echo" or
            by_id[edge[1]]["layer"] == "echo"
            for edge in gate_edges),
            f"{tool} has no paired-layer callback")

    for site, tool in MAIN_LAIR_TOOLS.items():
        site_rooms = [
            value for value in rooms if value.get("site") == site]
        site_ids = {value["id"] for value in site_rooms}
        internal_edges = {
            tuple(sorted((value["id"], exit_data["target"])))
            for value in site_rooms
            for exit_data in value["exits"]
            if exit_data["target"] in site_ids
        }
        site_pickups = [
            item["kind"] for value in site_rooms
            for item in value["pickups"]
        ]
        circuit_edges = {
            edge for edge in internal_edges
            if any(
                exit_data["target"] in edge and
                exit_data.get("requires_key", False)
                for room_id in edge
                for exit_data in by_id[room_id]["exits"]
                if exit_data["target"] in edge
            )
        }
        require(len(site_rooms) == 8 and
                len(internal_edges) >= len(site_rooms),
                f"{site} must be an eight-room branching loop")
        require(site_pickups.count("circuit-key") == 1 and
                circuit_edges,
                f"{site} has an invalid local-key economy")
        require(site_pickups.count("site-schematic") == 1 and
                site_pickups.count("pulse-locator") == 1,
                f"{site} lacks its schematic or Pulse Locator")
        require(site_pickups.count(tool) == 1,
                f"{site} does not teach exactly one {tool}")
        require(any(value["boss"] for value in site_rooms) and
                any(
                    enemy["archetype"] in REQUIRED_ELITES
                    for value in site_rooms
                    for enemy in value["enemies"]),
                f"{site} lacks its midpoint elite or boss")
        require(any(kind in OPTIONAL_GROWTH for kind in site_pickups),
                f"{site} lacks an optional mastery cache")

    null_rooms = [
        value for value in rooms if value.get("site") == "null-hearth"]
    require(len(null_rooms) == 9 and
            sum(int(value["boss"]) for value in null_rooms) == 1 and
            not any(
                item["kind"] in TOOL_HOME_SITES
                for value in null_rooms for item in value["pickups"]),
            "Null Hearth must be a nine-room full-vocabulary finale")

    optional_growth = [
        (value, item) for value in rooms for item in value["pickups"]
        if item["kind"] in OPTIONAL_GROWTH
    ]
    require(len(optional_growth) >= 12 and
            OPTIONAL_GROWTH <= {
                item["kind"] for _, item in optional_growth},
            "campaign lacks broad optional vitality, charge, weapon, and "
            "armor growth")

    for region in regions:
        region_surface = {
            value["id"] for value in rooms
            if value["region"] == region and
            value["layer"] == "hearthside" and
            value["kind"] in SURFACE_KINDS
        }
        region_edges = {
            tuple(sorted((value["id"], exit_data["target"])))
            for value in rooms if value["id"] in region_surface
            for exit_data in value["exits"]
            if exit_data["target"] in region_surface
        }
        border_edges = {
            tuple(sorted((value["id"], exit_data["target"])))
            for value in rooms if value["id"] in region_surface
            for exit_data in value["exits"]
            if by_id[exit_data["target"]]["layer"] == "hearthside" and
            by_id[exit_data["target"]]["kind"] in SURFACE_KINDS and
            by_id[exit_data["target"]]["region"] != region
        }
        echo_tool_gates = [
            exit_data for value in rooms
            if value["region"] == region and value["layer"] == "echo"
            for exit_data in value["exits"]
            if set(names(
                exit_data.get("requires"),
                f"{value['id']}.exit.requires")) &
               set(TOOL_HOME_SITES)
        ]
        require(len(region_edges) >= len(region_surface),
                f"{region} has no persistent surface loop")
        require(region == "embercross-basin" or len(border_edges) >= 2,
                f"{region} lacks two eventual surface entrances")
        require(echo_tool_gates,
                f"{region} lacks a paired-layer tool route")

    for value in rooms:
        if value["kind"] != "settlement":
            continue
        require(value["shop"] and len(value["npcs"]) >= 3,
                f"{value['id']} lacks a visible service and optional NPC")

    reachable = {start["room"]}
    flags: set[str] = set()
    changed = True
    while changed:
        changed = False
        for room_id in tuple(reachable):
            value = by_id[room_id]
            acquired = set(progress_flags(value))
            if not acquired <= flags:
                flags.update(acquired)
                changed = True
            for exit_data in value["exits"]:
                requirements = set(names(
                    exit_data.get("requires"),
                    f"{room_id}.exit.requires"))
                if exit_data.get("requires_key"):
                    requirements.add("circuit-key")
                target_id = exit_data["target"]
                if requirements <= flags and target_id not in reachable:
                    reachable.add(target_id)
                    changed = True
            if value["phase_gate"] and {
                    "phase-dial", "echo-stabilizer"} <= flags:
                other_layer = (
                    "echo" if value["layer"] == "hearthside"
                    else "hearthside")
                counterpart = surface_by_address.get(
                    (other_layer, *value["address"]))
                if counterpart is not None and \
                        counterpart["id"] not in reachable:
                    reachable.add(counterpart["id"])
                    changed = True
    require(reachable == set(by_id),
            "campaign progression leaves rooms unreachable: " +
            ", ".join(sorted(set(by_id) - reachable)))
    require(REQUIRED_CAMPAIGN_FLAGS <= flags,
            "campaign progression cannot acquire flags: " +
            ", ".join(sorted(REQUIRED_CAMPAIGN_FLAGS - flags)))
    layers_by_room, report = validate_layers(
        data, by_id, surface_by_address)
    report["changed_echo_graphs"] = changed_echo
    return (
        {room_id: index for index, room_id in enumerate(by_id)},
        layers_by_room,
        report,
    )


def emit_cell_array(kind: str, name: str, values: list[int],
                    per_line: int) -> list[str]:
    lines = [f"static const {kind} {name}[LOK_ROOM_CELL_COUNT] = {{"]
    for start in range(0, ROOM_CELL_COUNT, per_line):
        chunk = values[start:start + per_line]
        lines.append("    " + " ".join(f"{value}," for value in chunk))
    lines.extend(["};", ""])
    return lines


def emit_room_layers(room_index: int, entry: RoomLayers) -> list[str]:
    prefix = f"lok_room_{room_index}"
    lines: list[str] = []
    for name in TILE_GRIDS:
        lines.extend(emit_cell_array(
            "int16_t", f"{prefix}_{name}",
            [entry.global_index(slot) for slot in entry.tiles[name]],
            ROOM_COLUMNS))
    lines.extend(emit_cell_array(
        "uint8_t", f"{prefix}_collision", entry.collision, ROOM_COLUMNS))
    if entry.props:
        lines.append(f"static const lok_world_prop {prefix}_props[] = {{")
        for prop in entry.props:
            lines.append(
                "    {"
                f"{prop['atlas_index']}, "
                f"{c_float(prop['x'])}, {c_float(prop['y'])}, "
                f"{c_float(prop['half_width'])}, "
                f"{c_float(prop['height'])}, "
                f"UINT64_C({prop_stable_key(prop)})"
                "},")
        lines.extend(["};", ""])
    if entry.entry_safety:
        lines.append(
            f"static const lok_world_entry_safety "
            f"{prefix}_entry_safety[] = {{")
        for volume in entry.entry_safety:
            lines.append(
                "    {"
                f"{DIRECTIONS[volume['direction']]}, "
                f"{c_float(volume['x'])}, {c_float(volume['y'])}, "
                f"{c_float(volume['radius'])}"
                "},")
        lines.extend(["};", ""])
    props_ptr = f"{prefix}_props" if entry.props else "NULL"
    safety_ptr = (
        f"{prefix}_entry_safety" if entry.entry_safety else "NULL")
    lines.extend([
        f"static const lok_world_layers {prefix}_layers = {{",
        f"    {entry.page_enum}, {entry.band},",
        f"    {prefix}_ground, {prefix}_structure,",
        f"    {prefix}_decoration_low, {prefix}_decoration_high,",
        f"    {prefix}_collision,",
        f"    {props_ptr}, {len(entry.props)}u,",
        f"    {safety_ptr}, {len(entry.entry_safety)}u,",
        f"    {c_string(entry.music_scene)}, "
        f"{c_string(entry.ambient_scene)},",
        f"    UINT32_C(0x{entry.signature})",
        "};",
        "",
    ])
    return lines


def emit_world(data: dict[str, Any], room_indices: dict[str, int],
               layers_by_room: dict[str, RoomLayers],
               source_hash: str) -> str:
    rooms = data["rooms"]
    exit_keys = sorted({
        tuple(sorted((value["id"], exit_data["target"])))
        for value in rooms for exit_data in value["exits"]
    })
    exit_indices = {
        key: index for index, key in enumerate(exit_keys)
    }
    lines = [
        "/* Generated by tools/compile_world.py. Do not edit manually. */",
        '#include "generated_world.h"',
        "",
    ]
    pickup_state_index = 0
    for room_index, value in enumerate(rooms):
        prefix = f"lok_room_{room_index}"
        if value["exits"]:
            lines.append(
                f"static const lok_world_exit {prefix}_exits[] = {{")
            for exit_data in value["exits"]:
                spawn_x, spawn_y = exit_data["spawn"]
                key = tuple(sorted((value["id"], exit_data["target"])))
                lines.append(
                    "    {"
                    f"{DIRECTIONS[exit_data['direction']]}, "
                    f"{room_indices[exit_data['target']]}u, "
                    f"{c_float(spawn_x)}, {c_float(spawn_y)}, "
                    f"{flag_expression(exit_data.get('requires'))}, "
                    f"{exit_indices[key]}u, "
                    f"{str(exit_data.get('requires_key', False)).lower()}"
                    "},")
            lines.extend(["};", ""])
        if value["enemies"]:
            lines.append(
                f"static const lok_world_enemy_spawn "
                f"{prefix}_enemies[] = {{")
            for enemy_data in value["enemies"]:
                x, y = enemy_data["position"]
                lines.append(
                    "    {"
                    f"{c_string(enemy_data['archetype'])}, "
                    f"{c_float(x)}, {c_float(y)}, "
                    f"{enemy_data['vitality']}, "
                    f"{enemy_data['atlas_index']}, "
                    f"{enemy_data.get('boss_atlas_index', -1)}, "
                    f"{str(enemy_data['ranged']).lower()}, "
                    f"{str(enemy_data.get('boss', False)).lower()}"
                    "},")
            lines.extend(["};", ""])
        if value["npcs"]:
            lines.append(
                f"static const lok_world_npc_spawn {prefix}_npcs[] = {{")
            for npc in value["npcs"]:
                x, y = npc["position"]
                lines.append(
                    "    {"
                    f"{c_string(npc['id'])}, {c_float(x)}, "
                    f"{c_float(y)}, {npc['atlas_index']}"
                    "},")
            lines.extend(["};", ""])
        if value["pickups"]:
            lines.append(
                f"static const lok_world_pickup {prefix}_pickups[] = {{")
            for item in value["pickups"]:
                x, y = item["position"]
                lines.append(
                    "    {"
                    f"{c_string(item['id'])}, "
                    f"{PICKUP_KINDS[item['kind']]}, "
                    f"{c_float(x)}, {c_float(y)}, "
                    f"{pickup_state_index}u"
                    "},")
                pickup_state_index += 1
            lines.extend(["};", ""])
        lines.extend(
            emit_room_layers(room_index, layers_by_room[value["id"]]))

    lines.append("const lok_world_room lok_world_rooms[] = {")
    for room_index, value in enumerate(rooms):
        prefix = f"lok_room_{room_index}"
        address_x, address_y = value["address"]
        exits_ptr = f"{prefix}_exits" if value["exits"] else "NULL"
        enemies_ptr = (
            f"{prefix}_enemies" if value["enemies"] else "NULL")
        npcs_ptr = f"{prefix}_npcs" if value["npcs"] else "NULL"
        pickups_ptr = (
            f"{prefix}_pickups" if value["pickups"] else "NULL")
        lines.extend([
            "    {",
            f"        {c_string(value['id'])}, "
            f"{ROOM_KINDS[value['kind']]},",
            f"        {c_string(value['layer'])}, "
            f"{address_x}, {address_y},",
            f"        {c_string(value['region'])}, "
            f"{c_string(value['theme'])},",
            f"        {c_optional_string(value['site'])}, "
            f"{value['site_index']},",
            f"        {exits_ptr}, {len(value['exits'])}u,",
            f"        {enemies_ptr}, {len(value['enemies'])}u,",
            f"        {npcs_ptr}, {len(value['npcs'])}u,",
            f"        {pickups_ptr}, {len(value['pickups'])}u,",
            f"        {flag_expression(value.get('grants'))}, "
            f"{str(value['shop']).lower()}, "
            f"{str(value['boss']).lower()}, "
            f"{str(value['phase_gate']).lower()}, "
            f"{c_optional_string(value['minigame'])},",
            f"        &{prefix}_layers",
            "    },",
        ])
    start = data["start"]
    start_x, start_y = start["spawn"]
    lines.extend([
        "};",
        "",
        "const size_t lok_world_room_count =",
        "    sizeof lok_world_rooms / sizeof lok_world_rooms[0];",
        f"const size_t lok_world_pickup_count = {pickup_state_index}u;",
        f"const size_t lok_world_exit_count = {len(exit_keys)}u;",
        f"const size_t lok_world_start_room = "
        f"{room_indices[start['room']]}u;",
        f"const float lok_world_start_x = {c_float(start_x)};",
        f"const float lok_world_start_y = {c_float(start_y)};",
        f"const char lok_world_source_sha256[] = {c_string(source_hash)};",
        "",
    ])
    return "\n".join(lines)


def histogram(values: list[float]) -> str:
    buckets: dict[int, int] = {}
    for value in values:
        buckets[int(value) // 10 * 10] = \
            buckets.get(int(value) // 10 * 10, 0) + 1
    return " ".join(
        f"{low}-{low + 9}%:{buckets[low]}" for low in sorted(buckets))


def print_report(report: dict[str, Any]) -> None:
    print(f"authored layers: {report['layers']} of {report['rooms']} "
          "rooms")
    print("  pages: " + ", ".join(
        f"{page} {count}" for page, count in sorted(
            report["pages"].items())))
    print("  walkable percentage per room kind:")
    for kind in sorted(report["walkable"]):
        values = sorted(report["walkable"][kind])
        low, high = WALKABLE_BANDS[kind]
        median = values[len(values) // 2]
        print(f"    {kind:<11} n={len(values):<4} "
              f"min={values[0]:.1f}% median={median:.1f}% "
              f"max={values[-1]:.1f}% band={low:g}-{high:g}%")
        print(f"      {histogram(values)}")
    print(f"  materially changed Echo pairs: {report['echo_material']} "
          f"(layers) / {report['changed_echo_graphs']} (exit graphs), "
          f"minimum {REQUIRED_ECHO_MATERIAL_PAIRS}")
    print(f"  unique layer signatures: {report['signatures']} "
          f"({report['duplicates']} declared duplicates)")
    print(f"  props: {report['props']} instances, "
          f"{report['animated']} animated cells")
    populated = [entry for entry in report["natives"] if entry[1] + entry[2]]
    print(f"  native/migrant enemies in {len(populated)} populated rooms "
          f"({sum(entry[1] for entry in populated)} native, "
          f"{sum(entry[2] for entry in populated)} migrant):")
    for room_id, native, migrant in populated:
        print(f"    {room_id:<32} {native} native / {migrant} migrant")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "source", nargs="?", default="content/world.json")
    parser.add_argument(
        "output", nargs="?", default="src/generated_world.c")
    parser.add_argument("--check", action="store_true")
    arguments = parser.parse_args()
    source_path = Path(arguments.source)
    output_path = Path(arguments.output)
    source_bytes = source_path.read_bytes()
    data = json.loads(source_bytes)
    require(isinstance(data, dict), "world root must be an object")
    try:
        room_indices, layers_by_room, report = validate_world(data)
        generated = emit_world(
            data, room_indices, layers_by_room,
            hashlib.sha256(source_bytes).hexdigest())
        if arguments.check:
            require(output_path.exists(),
                    f"generated world is missing: {output_path}")
            require(output_path.read_text(encoding="utf-8") == generated,
                    "generated world is stale; run make world")
    except ValueError as error:
        print(f"world validation failed: {error}")
        return 1
    if arguments.check:
        print_report(report)
    elif not output_path.exists() or \
            output_path.read_text(encoding="utf-8") != generated:
        output_path.write_text(generated, encoding="utf-8")
    print(
        f"world validation passed: {len(data['rooms'])} rooms, "
        f"{sum(len(room['exits']) for room in data['rooms'])} exits, "
        f"{sum(len(room['enemies']) for room in data['rooms'])} enemies")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
