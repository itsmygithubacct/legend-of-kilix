#!/usr/bin/env python3
"""Author the per-room tile, collision, prop, and audio layers.

`content/world.json` describes the campaign graph but says nothing about what
a room looks like or where Kilix may walk.  This module derives that from the
graph: it infers each room's purpose from its kind, region, site position,
exits, gates, and cast, composes a real 16x11 layout for that purpose out of
the regional construction kit, proves the result is fully connected, and then
re-places the actors into the authored space.

Everything is seeded from `sha256(room_id)` so two runs of the pipeline
produce byte-identical output.

Slot vocabularies
-----------------
This module does NOT define the tile slot table.  `tools/compile_graphics.py`
owns it, draws the art from it, and publishes it to
`assets/graphics/tilesets/kit-layout.json`; everything here binds to that file
by name and asserts the frozen family ranges and collision classes, so the
generator and the atlas cannot drift apart again.  See `KitLayout` below.

The agreed table, for orientation only - the file is the authority:

    surface  0- 7  ground variants
             8-19  8-11 road fill, 12-15 paved fill, 16 bridge_h,
                   17 bridge_v, 18 stair, 19 threshold
            20-35  blocking-terrain autotile: 20 fill, 21-24 face N/S/W/E,
                   25-28 outer, 29-32 inner, 33 solitary, 34-35 ridge H/V
            36-47  36 building wall, 37 roof, 38/39 roof edge W/E,
                   40/41 fence H/V, 42/43 rail H/V, 44 door open,
                   45 doorway, 46 gate open, 47 porch step
            48-71  frozen transition order: 48-59 path-area boundary pieces,
                   60-71 path-lane pieces
            72-79  72 water fill, 73 water shallow edge, 74 pit fill,
                   75 pit edge, 76 current, 77 coolant, 78 ember, 79 ice
            80-87  80 grass, 81 debris, 82 crack, 83 canopy, 84 sign mount,
                   85 scuff, 86 pebbles, 87 overhead beam
            88-95  animated; emitted as props, never through a grid

    interior 0- 7  floor variants: 0-3 chamber, 4-7 the trodden route
             8-23  frozen wall order, read as an autotile
            24-29  24 open, 25 locked, 26 sealed, 27 shuttered, 28 broken,
                   29 threshold
            30-37  30 pit, 31 coolant, 32 rail, 33 current, 34 vent, 35 ice,
                   36 signal, 37 spike
            38-45  38 switch, 39 plate, 40 relay, 41 lever, 42 terminal,
                   43 lift, 44 valve, 45 brazier
            46-53  decoration
            54-59  overhead pieces
            60-63  site signature cells

Every directional slot name records the side or corner where the OTHER
material lies, never the side the material occupies - the one exception is
the path LANE pieces 60-71, which name their arms because a one-cell lane has
no area to take a boundary from.  A path, wall, cliff or water cell picks its
sub-slot from its eight neighbours under that rule, so those materials read as
continuous masses across cell boundaries.

Prop vocabularies
-----------------
The 36-cell world-props atlas is shared by the whole campaign, so what makes a
room's furniture its own is which entries it draws and what they mean there.
Each room derives an ordered vocabulary - see `_prop_vocabulary` - from its
region, theme or site and its purpose, and then takes one prop per entry:
a shop street reaches for counters and signs, a lair chamber for mechanisms
and caches, a wilderness route for the region's own growth and route markers.
One atlas index may repeat at most `PROP_REPEAT_LIMIT` times in a room, and
only for a prop in `PROP_PAIRED` standing beside its own twin, so a repeat
always reads as one arrangement rather than as a stamped-out row.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import random
from pathlib import Path
from typing import Any, Iterable


COLUMNS = 16
ROWS = 11
TILE = 32
CELL_COUNT = COLUMNS * ROWS

GRID_ALPHABET = (
    "0123456789"
    "abcdefghijklmnopqrstuvwxyz"
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    "#$%&*+-=@^~?!:;<>()[]{}|/_"
)
GRID_EMPTY = "."

REGION_IDS = (
    "embercross-basin",
    "sootbloom-canopy",
    "copperwash-delta",
    "glasswind-mesa",
    "cinderrail-barrens",
    "frostline-crown",
)

THEME_IDS = (
    "homes-shops",
    "caves",
    "cold-spark",
    "rootglass-foundry",
    "tidecoil-pumpworks",
    "bellows-engine",
    "furnace-cathedral",
    "aurora-array",
    "null-hearth",
)

SITE_THEMES = {
    "cold-spark": 2,
    "rootglass-foundry": 3,
    "tidecoil-pumpworks": 4,
    "bellows-engine": 5,
    "furnace-cathedral": 6,
    "aurora-array": 7,
    "null-hearth": 8,
}

PAGE_HEARTHSIDE = "hearthside-overworld"
PAGE_ECHO = "echo-overworld"
PAGE_INTERIORS = "interiors-lairs"

OPPOSITE = {
    "north": "south",
    "south": "north",
    "west": "east",
    "east": "west",
}

# Where the player materialises when they walk in through each edge.  An
# exit's own `spawn` field is the arrival point in the *neighbouring* room, so
# the safety volume for this room's edge is the mirrored point.
ENTRY_POINT = {
    "north": (256.0, 48.0),
    "south": (256.0, 304.0),
    "west": (48.0, 176.0),
    "east": (464.0, 176.0),
}
ENTRY_RADIUS = 24.0

# Cells that an exit keeps walkable and free of props and actors: the lane at
# the edge plus the first two cells inward.  The spans are the smallest that
# fully cover the 24px entry-safety disc.
OPENING_RECT = {
    "west": (4, 6, 0, 2),
    "east": (4, 6, 13, 15),
    "north": (0, 2, 7, 8),
    "south": (8, 10, 7, 8),
}

# Innermost cell of each opening: where the arrival pocket joins the room.
OPENING_ANCHOR = {
    "west": (5, 2),
    "east": (5, 13),
    "north": (2, 8),
    "south": (8, 8),
}


# Materials.  A material decides collision and which slot family draws it.
MAT_GROUND = 0
MAT_PATH = 1
MAT_BLOCK = 2
MAT_WALL = 3
MAT_DOOR = 4
MAT_WATER = 5
MAT_HAZARD = 6
MAT_PIT = 7
MAT_MECH = 8

SOLID_MATERIALS = frozenset({MAT_BLOCK, MAT_WALL, MAT_WATER, MAT_PIT,
                             MAT_MECH})
WALKABLE_MATERIALS = frozenset({MAT_GROUND, MAT_PATH, MAT_DOOR})

# ---------------------------------------------------------------------------
# Tile slot table
#
# There is exactly one copy of it, and it is not this file.
# `tools/compile_graphics.py` authors the art and publishes the slot table to
# `assets/graphics/tilesets/kit-layout.json`; everything below binds to that
# file by NAME and asserts the family ranges and collision classes the parity
# contract froze.  If the two ever disagree the build stops here with the
# offending slot named, instead of silently drawing a bank face where the
# generator asked for blocking terrain.

ROOT = Path(__file__).resolve().parents[1]
KIT_LAYOUT_PATH = ROOT / "assets" / "graphics" / "tilesets" / "kit-layout.json"

# Parity contract section 2: family ranges and collision classes.  These are
# frozen, so the author checks them rather than reading them.
EXPECTED_SURFACE_FAMILIES = (
    (0, 7, "ground", "walkable"),
    (8, 19, "road", "walkable"),
    (20, 35, "blocking-terrain", "solid"),
    (36, 43, "structure", "solid"),
    (44, 47, "structure-threshold", "walkable"),
    (48, 71, "transition", "walkable"),
    (72, 75, "water", "solid"),
    (76, 79, "hazard", "hazard"),
    (80, 87, "decoration", "walkable"),
    (88, 91, "animated", "walkable"),
    (92, 95, "animated", "solid"),
)
EXPECTED_INTERIOR_FAMILIES = (
    (0, 7, "floor", "walkable"),
    (8, 23, "wall", "solid"),
    (24, 24, "door", "walkable"),
    (25, 28, "door", "solid"),
    (29, 29, "door", "walkable"),
    (30, 31, "hazard", "solid"),
    (32, 37, "hazard", "hazard"),
    (38, 39, "mechanism", "walkable"),
    (40, 45, "mechanism", "solid"),
    (46, 53, "decoration", "walkable"),
    (54, 59, "overhead", "walkable"),
    (60, 63, "signature", "solid"),
)

# The neighbourhood keys this module classifies cells into, and what the slot
# behind each key must be called.  The art side publishes the same key sets;
# a missing key, an extra key, or a key pointing at a slot with the wrong name
# or family is a hard failure.  Checking the name as well as the family is
# what catches a table that has been reordered rather than renamed - which is
# exactly how the two sides drifted apart before.
MASS_KEY_NAMES = {
    "fill": ("_fill",),
    "face_north": ("_face_n",), "face_south": ("_face_s",),
    "face_west": ("_face_w",), "face_east": ("_face_e",),
    "outer_NW": ("_outer_nw",), "outer_NE": ("_outer_ne",),
    "outer_SW": ("_outer_sw",), "outer_SE": ("_outer_se",),
    "inner_NW": ("_inner_nw",), "inner_NE": ("_inner_ne",),
    "inner_SW": ("_inner_sw",), "inner_SE": ("_inner_se",),
    "solitary": ("_solitary", "_pillar"),
    "ridge_H": ("_ridge_h",), "ridge_V": ("_ridge_v",),
}
# Interior walls answer to the same 16 keys as blocking terrain.  The parity
# contract's eight edge/face slots had no interior piece, so a filled cell in
# a thick wall had to borrow an edge and stamped a lip through the middle of
# the mass; the family range and collision class are unchanged.
WALL_KEY_NAMES = MASS_KEY_NAMES
PATH_KEY_NAMES = {
    "edge_north": ("edge_n",), "edge_south": ("edge_s",),
    "edge_west": ("edge_w",), "edge_east": ("edge_e",),
    "outer_NW": ("outer_nw",), "outer_NE": ("outer_ne",),
    "outer_SW": ("outer_sw",), "outer_SE": ("outer_se",),
    "inner_NW": ("inner_nw",), "inner_NE": ("inner_ne",),
    "inner_SW": ("inner_sw",), "inner_SE": ("inner_se",),
    "end_north": ("end_n",), "end_south": ("end_s",),
    "end_west": ("end_w",), "end_east": ("end_e",),
    "tee_north": ("junction_t_n",), "tee_south": ("junction_t_s",),
    "tee_west": ("junction_t_w",), "tee_east": ("junction_t_e",),
    "junction": ("junction_x",),
    "straight_H": ("straight_h",), "straight_V": ("straight_v",),
    "boundary": ("special_boundary",),
}


class KitMismatch(SystemExit):
    """Raised when the published tile table is not what this module needs."""

    def __init__(self, detail: str) -> None:
        super().__init__(
            "author_rooms: construction-kit slot table mismatch.\n"
            f"  {detail}\n"
            f"  published table: {KIT_LAYOUT_PATH}\n"
            "  The table is owned by tools/compile_graphics.py.  Regenerate "
            "it with `python3 tools/compile_graphics.py`, or change the table "
            "there - author_rooms.py must never carry a second copy.")


class KitLayout:
    """The published slot table, checked against what this module expects."""

    def __init__(self, data: dict) -> None:
        self.data = data
        self.surface_records = self._records("surface_slots", 96)
        self.interior_records = self._records("interior_slots", 64)
        self.surface_by_name = self._index(self.surface_records, "surface")
        self.interior_by_name = self._index(self.interior_records, "interior")
        self.geometry = data.get("geometry") or {}
        self._autotiles = data.get("autotiles") or {}
        self._check_families(self.surface_records, EXPECTED_SURFACE_FAMILIES,
                             "surface")
        self._check_families(self.interior_records,
                             EXPECTED_INTERIOR_FAMILIES, "interior")
        self._check_pages()

    def _records(self, key: str, count: int) -> list[dict]:
        records = self.data.get(key)
        if not isinstance(records, list) or len(records) != count:
            raise KitMismatch(
                f"{key} must list exactly {count} slots, found "
                f"{len(records) if isinstance(records, list) else 'nothing'}")
        for index, record in enumerate(records):
            if record.get("slot") != index:
                raise KitMismatch(
                    f"{key}[{index}] declares slot {record.get('slot')}; the "
                    "table must be in slot order")
        return records

    @staticmethod
    def _index(records: list[dict], label: str) -> dict[str, dict]:
        names: dict[str, dict] = {}
        for record in records:
            name = record.get("name")
            if not name:
                raise KitMismatch(f"{label} slot {record['slot']} has no name")
            if name in names:
                raise KitMismatch(
                    f"{label} slot name {name!r} is used twice "
                    f"({names[name]['slot']} and {record['slot']})")
            names[name] = record
        return names

    @staticmethod
    def _check_families(records: list[dict],
                        expected: tuple[tuple[int, int, str, str], ...],
                        label: str) -> None:
        for first, last, family, collision in expected:
            for slot in range(first, last + 1):
                record = records[slot]
                if record["family"] != family or \
                        record["collision"] != collision:
                    raise KitMismatch(
                        f"{label} slot {slot} ({record['name']}) is "
                        f"{record['family']}/{record['collision']}; the "
                        f"parity contract freezes {first}-{last} as "
                        f"{family}/{collision}")

    def _check_pages(self) -> None:
        pages = {page["id"]: page for page in self.data.get("pages") or []}
        for page_id, band_slots, bands in (
            (PAGE_HEARTHSIDE, 96, REGION_IDS),
            (PAGE_ECHO, 96, tuple(f"echo-{name}" for name in REGION_IDS)),
            (PAGE_INTERIORS, 64, THEME_IDS),
        ):
            page = pages.get(page_id)
            if page is None:
                raise KitMismatch(f"page {page_id!r} is not published")
            if page.get("band_slots") != band_slots:
                raise KitMismatch(
                    f"page {page_id} has {page.get('band_slots')} slots per "
                    f"band, expected {band_slots}")
            if tuple(page.get("bands") or ()) != bands:
                raise KitMismatch(
                    f"page {page_id} band order is {page.get('bands')}, "
                    f"expected {list(bands)}")

    def _slot(self, table: dict[str, dict], label: str, name: str,
              family: str, collision: str | None) -> int:
        record = table.get(name)
        if record is None:
            raise KitMismatch(
                f"{label} slot {name!r} does not exist; this module needs it "
                f"in the {family!r} family")
        if record["family"] != family:
            raise KitMismatch(
                f"{label} slot {name!r} is in family {record['family']!r}, "
                f"this module needs {family!r}")
        if collision is not None and record["collision"] != collision:
            raise KitMismatch(
                f"{label} slot {name!r} is {record['collision']}, this module "
                f"places it as {collision}")
        return record["slot"]

    def surface(self, name: str, family: str,
                collision: str | None = None) -> int:
        return self._slot(self.surface_by_name, "surface", name, family,
                          collision)

    def interior(self, name: str, family: str,
                 collision: str | None = None) -> int:
        return self._slot(self.interior_by_name, "interior", name, family,
                          collision)

    def surfaces(self, names: Iterable[str], family: str,
                 collision: str | None = None) -> tuple[int, ...]:
        return tuple(self.surface(name, family, collision) for name in names)

    def interiors(self, names: Iterable[str], family: str,
                  collision: str | None = None) -> tuple[int, ...]:
        return tuple(self.interior(name, family, collision) for name in names)

    def slots(self, page: str, family: str,
              collision: str | None = None) -> set[int]:
        """Every slot in one published family, for override validation."""
        records = (self.interior_records if page == "interior"
                   else self.surface_records)
        found = {record["slot"] for record in records
                 if record["family"] == family
                 and (collision is None or record["collision"] == collision)}
        if not found:
            raise KitMismatch(
                f"{page} family {family!r}"
                + (f"/{collision}" if collision else "") + " is empty")
        return found

    def autotile(self, name: str, expected: dict[str, tuple[str, ...]],
                 page: str, family: str) -> dict[str, int]:
        keys = frozenset(expected)
        table = self._autotiles.get(name)
        if not isinstance(table, dict):
            raise KitMismatch(f"autotile {name!r} is not published")
        missing = sorted(keys - set(table))
        extra = sorted(set(table) - keys)
        if missing or extra:
            raise KitMismatch(
                f"autotile {name!r} keys disagree: missing {missing}, "
                f"unexpected {extra}")
        records = (self.interior_records if page == "interior"
                   else self.surface_records)
        resolved: dict[str, int] = {}
        for key in sorted(keys):
            slot = table[key]
            if not isinstance(slot, int) or not 0 <= slot < len(records):
                raise KitMismatch(
                    f"autotile {name!r} key {key!r} points at slot {slot!r}")
            record = records[slot]
            if record["family"] != family:
                raise KitMismatch(
                    f"autotile {name!r} key {key!r} points at slot {slot} "
                    f"({record['name']}) in family {record['family']!r}, "
                    f"expected {family!r}")
            if not any(record["name"].endswith(suffix)
                       for suffix in expected[key]):
                raise KitMismatch(
                    f"autotile {name!r} key {key!r} points at slot {slot}, "
                    f"which is called {record['name']!r}; a slot for this key "
                    f"must be named {' or '.join(expected[key])}")
            resolved[key] = slot
        if len(set(resolved.values())) != len(resolved):
            raise KitMismatch(f"autotile {name!r} maps two keys to one slot")
        return resolved


def _load_kit_layout() -> KitLayout:
    try:
        raw = KIT_LAYOUT_PATH.read_text(encoding="utf-8")
    except OSError as error:
        raise KitMismatch(
            f"the published table cannot be read ({error.strerror})") \
            from error
    return KitLayout(json.loads(raw))


KIT = _load_kit_layout()

# Surface slots, resolved by name from the published table.
S_ROAD_FILL = KIT.surfaces(
    (f"road_fill_{suffix}" for suffix in "abcd"), "road")
S_PLAZA_FILL = KIT.surfaces(
    (f"plaza_fill_{suffix}" for suffix in "abcd"), "road")
S_BRIDGE_H = KIT.surface("bridge_h", "road")
S_BRIDGE_V = KIT.surface("bridge_v", "road")
S_STAIR = KIT.surface("stair", "road")
S_THRESHOLD = KIT.surface("threshold", "road")
S_MASS = KIT.autotile("surface_mass", MASS_KEY_NAMES, "surface",
                      "blocking-terrain")
S_BUILDING_WALL = KIT.surface("building_wall", "structure")
S_ROOF = KIT.surface("roof_field", "structure")
S_ROOF_W = KIT.surface("roof_edge_w", "structure")
S_ROOF_E = KIT.surface("roof_edge_e", "structure")
S_FENCE_H = KIT.surface("fence_h", "structure")
S_FENCE_V = KIT.surface("fence_v", "structure")
S_RAIL_H = KIT.surface("rail_h", "structure")
S_RAIL_V = KIT.surface("rail_v", "structure")
S_DOOR_OPEN = KIT.surface("door_open", "structure-threshold")
S_DOORWAY = KIT.surface("doorway", "structure-threshold")
S_GATE_OPEN = KIT.surface("gate_open", "structure-threshold")
S_PORCH = KIT.surface("porch_step", "structure-threshold")
S_TRANSITION = KIT.autotile("surface_path", PATH_KEY_NAMES, "surface",
                            "transition")
S_WATER_BODY = KIT.surface("water_fill", "water")
S_WATER_EDGE = KIT.surface("water_edge", "water")
S_PIT_BODY = KIT.surface("pit_fill", "water")
S_PIT_EDGE = KIT.surface("pit_edge", "water")
S_HAZARD = {
    name: KIT.surface(f"hazard_{name}", "hazard", "hazard")
    for name in ("current", "coolant", "ember", "ice")
}
S_DECO_GRASS = KIT.surface("decor_grass", "decoration")
S_DECO_DEBRIS = KIT.surface("decor_debris", "decoration")
S_DECO_CRACK = KIT.surface("decor_crack", "decoration")
S_DECO_CANOPY = KIT.surface("decor_canopy", "decoration")
S_DECO_SIGN = KIT.surface("decor_sign_mount", "decoration")
S_DECO_SCUFF = KIT.surface("decor_scuff", "decoration")
S_DECO_PEBBLE = KIT.surface("decor_pebbles", "decoration")
S_DECO_OVERHEAD = KIT.surface("decor_overhead", "decoration")
S_ANIMATED = {
    name: KIT.surface(f"anim_{name}", "animated", "walkable")
    for name in ("water", "flame", "relay", "vent")
}

# Interior slots.
I_FLOOR = KIT.interiors(
    ("floor_base", "floor_worn", "floor_seam", "floor_stain"), "floor")
I_LANE = KIT.interiors(
    ("lane_base", "lane_worn", "lane_seam", "lane_grit"), "floor")
I_WALL = KIT.autotile("interior_wall", WALL_KEY_NAMES, "interior",
                      "wall")
I_DOOR_OPEN = KIT.interior("door_open", "door", "walkable")
I_DOOR_LOCKED = KIT.interior("door_locked", "door", "solid")
I_DOOR_SEALED = KIT.interior("door_sealed", "door", "solid")
I_DOOR_SHUTTERED = KIT.interior("door_shuttered", "door", "solid")
I_DOOR_BROKEN = KIT.interior("door_broken", "door", "solid")
I_THRESHOLD = KIT.interior("door_threshold", "door", "walkable")
I_PIT = KIT.interior("hazard_pit", "hazard", "solid")
I_COOLANT_SOLID = KIT.interior("hazard_coolant", "hazard", "solid")
I_HAZARD = {
    name: KIT.interior(f"hazard_{name}", "hazard", "hazard")
    for name in ("rail", "current", "vent", "ice", "signal", "spike")
}
I_SWITCH = KIT.interior("mech_switch", "mechanism", "walkable")
I_PLATE = KIT.interior("mech_plate", "mechanism", "walkable")
I_MECH = KIT.interiors(
    ("mech_relay", "mech_lever", "mech_terminal", "mech_lift", "mech_valve",
     "mech_brazier"), "mechanism", "solid")
I_DECO = KIT.interiors(
    ("decor_crate", "decor_barrel", "decor_shelf", "decor_pipe",
     "decor_stain", "decor_banner", "decor_cable", "decor_sign"),
    "decoration")
I_OVERHEAD = KIT.interiors(
    ("over_beam", "over_arch", "over_canopy", "over_duct", "over_smoke",
     "over_rim"), "overhead")
I_SIGNATURE = KIT.interiors(
    ("signature_a", "signature_b", "signature_c", "signature_d"),
    "signature")

# Whole families, used to check that an authored override still belongs on
# the material its cell ended up with.
S_ROAD_SLOTS = KIT.slots("surface", "road")
S_THRESHOLD_SLOTS = KIT.slots("surface", "structure-threshold")
S_SOLID_BUILT_SLOTS = (KIT.slots("surface", "blocking-terrain")
                       | KIT.slots("surface", "structure"))
S_HAZARD_SLOTS = KIT.slots("surface", "hazard", "hazard")
I_FLOOR_SLOTS = KIT.slots("interior", "floor")
I_HAZARD_SLOTS = KIT.slots("interior", "hazard", "hazard")
I_SOLID_BUILT_SLOTS = (KIT.slots("interior", "wall")
                       | KIT.slots("interior", "door", "solid")
                       | KIT.slots("interior", "mechanism", "solid")
                       | KIT.slots("interior", "signature"))
I_MECH_SLOTS = (KIT.slots("interior", "mechanism", "solid")
                | KIT.slots("interior", "signature"))

# world-props atlas (6x6) index by name.
PROPS = {
    "supply_chest": 0, "vault_cache": 1, "circuit_door_closed": 2,
    "circuit_door_open": 3, "brittle_wall_plug": 4, "heavy_push_block": 5,
    "beacon_active": 6, "beacon_inactive": 7, "echo_gate": 8,
    "magline_anchor": 9, "pressure_switch": 10, "relay_terminal": 11,
    "town_sign": 12, "shop_sign": 13, "market_counter": 14,
    "forge_anvil": 15, "workshop_bench": 16, "map_table": 17,
    "ember_tree": 18, "sootbloom_mushrooms": 19, "glass_thicket_shrub": 20,
    "canal_bollard": 21, "mesa_wind_vane": 22, "rail_signal_mast": 23,
    "frost_antenna_ruin": 24, "blackfrost_cluster": 25, "ceramic_pump": 26,
    "kiln_furnace": 27, "rail_cart": 28, "transit_platform": 29,
    "range_target": 30, "occluder_plate": 31, "relay_ember_pedestal": 32,
    "timed_heat_vent": 33, "circuit_console": 34, "medal_cabinet": 35,
}

# What each prop is, once, for every room that places it: the instance kind
# the runtime reads and the collision half-extents at its foot.  A counter is
# always counter-sized and a floor plate is always flush, whichever room the
# prop stands in, so the same silhouette never carries two different bases.
PROP_ROLE: dict[str, tuple[str, tuple[float, float]]] = {
    "supply_chest": ("crate", (9.0, 5.0)),
    "vault_cache": ("cache", (9.0, 6.0)),
    "circuit_door_closed": ("door", (0.0, 0.0)),
    "circuit_door_open": ("door", (0.0, 0.0)),
    "brittle_wall_plug": ("plug", (10.0, 6.0)),
    "heavy_push_block": ("block", (10.0, 6.0)),
    "beacon_active": ("beacon", (7.0, 5.0)),
    "beacon_inactive": ("beacon", (7.0, 5.0)),
    "echo_gate": ("gate", (0.0, 0.0)),
    "magline_anchor": ("anchor", (7.0, 5.0)),
    "pressure_switch": ("switch", (0.0, 0.0)),
    "relay_terminal": ("machine", (10.0, 6.0)),
    "town_sign": ("sign", (5.0, 4.0)),
    "shop_sign": ("sign", (0.0, 0.0)),
    "market_counter": ("counter", (16.0, 6.0)),
    "forge_anvil": ("anvil", (9.0, 6.0)),
    "workshop_bench": ("bench", (12.0, 6.0)),
    "map_table": ("table", (11.0, 6.0)),
    "ember_tree": ("tree", (9.0, 5.0)),
    "sootbloom_mushrooms": ("growth", (9.0, 5.0)),
    "glass_thicket_shrub": ("shrub", (9.0, 5.0)),
    "canal_bollard": ("bollard", (6.0, 5.0)),
    "mesa_wind_vane": ("mast", (6.0, 5.0)),
    "rail_signal_mast": ("mast", (6.0, 5.0)),
    "frost_antenna_ruin": ("ruin", (10.0, 6.0)),
    "blackfrost_cluster": ("crystal", (8.0, 5.0)),
    "ceramic_pump": ("pump", (10.0, 6.0)),
    "kiln_furnace": ("kiln", (11.0, 7.0)),
    "rail_cart": ("cart", (11.0, 6.0)),
    "transit_platform": ("platform", (13.0, 6.0)),
    "range_target": ("target", (8.0, 5.0)),
    "occluder_plate": ("marker", (0.0, 0.0)),
    "relay_ember_pedestal": ("pedestal", (8.0, 6.0)),
    "timed_heat_vent": ("vent", (0.0, 0.0)),
    "circuit_console": ("console", (11.0, 6.0)),
    "medal_cabinet": ("cabinet", (9.0, 7.0)),
}

# The only repetitions that read as authorship rather than as a stamped-out
# row: growth that clusters, cargo that stacks, two mooring posts on one
# quay, the two anchors one magline runs between, a rank of cinder carts,
# the chevron pair that marks a lane, and a matched pair of push blocks.
# Every other prop stands at most once in a room, and a repeat only ever
# appears beside its twin - see `_mate_cell`.
PROP_PAIRED = frozenset({
    "ember_tree", "sootbloom_mushrooms", "glass_thicket_shrub",
    "blackfrost_cluster", "canal_bollard", "magline_anchor",
    "supply_chest", "rail_cart", "occluder_plate", "heavy_push_block",
})

# How often one prop may stand in one room.  `_place_props` enforces it.
PROP_REPEAT_LIMIT = 2


class RegionKit:
    """Composition personality for one surface region.

    `natural`, `route` and `works` are the region's prop vocabulary, split by
    what the prop is for: the growth and mineral masses that belong to the
    ground, the furniture that marks a way through it, and the built plant
    that works it.  A room orders those three groups by its own purpose, so
    a route decision leads with markers and an encounter leads with plant.
    """

    def __init__(self, *, barrier: str, hazard: str, mass_span: tuple,
                 mass_count: tuple, road_width: int, landmarks: tuple,
                 natural: tuple, route: tuple, works: tuple,
                 deco: tuple, canopy: bool) -> None:
        self.barrier = barrier
        self.hazard = hazard
        self.mass_span = mass_span
        self.mass_count = mass_count
        self.road_width = road_width
        self.landmarks = landmarks
        self.natural = natural
        self.route = route
        self.works = works
        self.deco = deco
        self.canopy = canopy


REGION_KITS = {
    "embercross-basin": RegionKit(
        barrier="ridge", hazard="ember", mass_span=(7, 16),
        mass_count=(2, 3), road_width=2,
        landmarks=("relay_ember_pedestal", "beacon_active", "ember_tree"),
        natural=("ember_tree", "glass_thicket_shrub"),
        route=("town_sign", "beacon_active", "beacon_inactive",
               "magline_anchor"),
        works=("relay_ember_pedestal", "supply_chest", "kiln_furnace",
               "vault_cache"),
        deco=(S_DECO_GRASS, S_DECO_PEBBLE, S_DECO_SCUFF), canopy=False),
    "sootbloom-canopy": RegionKit(
        barrier="grove", hazard="coolant", mass_span=(9, 20),
        mass_count=(3, 4), road_width=1,
        landmarks=("sootbloom_mushrooms", "ember_tree",
                   "glass_thicket_shrub"),
        natural=("sootbloom_mushrooms", "ember_tree",
                 "glass_thicket_shrub"),
        route=("town_sign", "beacon_inactive", "magline_anchor",
               "occluder_plate"),
        works=("brittle_wall_plug", "supply_chest", "ceramic_pump",
               "vault_cache"),
        deco=(S_DECO_GRASS, S_DECO_CANOPY, S_DECO_DEBRIS), canopy=True),
    "copperwash-delta": RegionKit(
        barrier="channel", hazard="current", mass_span=(6, 13),
        mass_count=(2, 3), road_width=2,
        landmarks=("ceramic_pump", "canal_bollard", "magline_anchor"),
        natural=("glass_thicket_shrub", "sootbloom_mushrooms"),
        route=("canal_bollard", "town_sign", "magline_anchor",
               "transit_platform"),
        works=("ceramic_pump", "supply_chest", "heavy_push_block",
               "vault_cache"),
        deco=(S_DECO_PEBBLE, S_DECO_SCUFF, S_DECO_DEBRIS), canopy=False),
    "glasswind-mesa": RegionKit(
        barrier="terrace", hazard="ice", mass_span=(8, 18),
        mass_count=(2, 4), road_width=1,
        landmarks=("mesa_wind_vane", "transit_platform", "occluder_plate"),
        natural=("glass_thicket_shrub", "blackfrost_cluster"),
        route=("mesa_wind_vane", "town_sign", "occluder_plate",
               "transit_platform"),
        works=("heavy_push_block", "supply_chest", "magline_anchor",
               "vault_cache"),
        deco=(S_DECO_CRACK, S_DECO_PEBBLE, S_DECO_SCUFF), canopy=False),
    "cinderrail-barrens": RegionKit(
        barrier="railcut", hazard="ember", mass_span=(6, 14),
        mass_count=(2, 3), road_width=2,
        landmarks=("rail_signal_mast", "kiln_furnace", "rail_cart"),
        natural=("ember_tree", "glass_thicket_shrub"),
        route=("rail_signal_mast", "town_sign", "magline_anchor",
               "transit_platform"),
        works=("rail_cart", "kiln_furnace", "timed_heat_vent",
               "supply_chest"),
        deco=(S_DECO_CRACK, S_DECO_DEBRIS, S_DECO_SCUFF), canopy=False),
    "frostline-crown": RegionKit(
        barrier="drift", hazard="ice", mass_span=(9, 19),
        mass_count=(3, 4), road_width=1,
        landmarks=("frost_antenna_ruin", "blackfrost_cluster",
                   "beacon_inactive"),
        natural=("blackfrost_cluster", "glass_thicket_shrub"),
        route=("frost_antenna_ruin", "beacon_inactive", "town_sign",
               "occluder_plate"),
        works=("vault_cache", "supply_chest", "heavy_push_block",
               "magline_anchor"),
        deco=(S_DECO_PEBBLE, S_DECO_DEBRIS, S_DECO_GRASS), canopy=False),
}

# Which of the region's three groups leads, by what the room is for.  A shop
# street wants counters and signs, a wilderness route wants natural masses
# and route markers, an encounter room wants the plant that justifies it.
SURFACE_GROUP_ORDER = {
    "route-decision": ("route", "natural", "works"),
    "gate": ("route", "works", "natural"),
    "landmark": ("route", "natural", "works"),
    "vista": ("natural", "route", "works"),
    "quiet-edge": ("natural", "works", "route"),
    "recovery": ("natural", "route", "works"),
    "encounter": ("works", "natural", "route"),
    "secret": ("works", "natural", "route"),
}

# A settlement's own furniture; the region's route and natural groups follow
# it, so a Frostline market street and a Copperwash quay furnish differently.
SETTLEMENT_PROPS = (
    "market_counter", "shop_sign", "workshop_bench", "forge_anvil",
    "map_table", "town_sign", "supply_chest", "transit_platform",
    "beacon_active", "magline_anchor", "kiln_furnace", "medal_cabinet",
)

# Each minigame venue leads with the apparatus that names it, so no two
# venues can read as the same room with a different label.
MINIGAME_PROPS = {
    "ember-range": ("range_target", "relay_ember_pedestal", "medal_cabinet",
                    "occluder_plate", "supply_chest"),
    "relay-run": ("transit_platform", "magline_anchor", "rail_signal_mast",
                  "beacon_active", "occluder_plate"),
    "circuit-weave": ("circuit_console", "relay_terminal", "medal_cabinet",
                      "pressure_switch", "occluder_plate"),
}

MINIGAME_LANDMARKS = {
    "ember-range": "range_target",
    "relay-run": "transit_platform",
    "circuit-weave": "circuit_console",
}

VENUE_PROPS = (
    "medal_cabinet", "map_table", "market_counter", "workshop_bench",
    "supply_chest", "town_sign", "beacon_active", "transit_platform",
)

# Interior furniture by what the chamber is for: a cache wants stores and a
# way in, a key decision wants the mechanism it turns on, a boss arena wants
# the machinery the fight happens around.
INTERIOR_PROPS = {
    "entrance": ("relay_terminal", "magline_anchor", "occluder_plate",
                 "supply_chest", "beacon_inactive", "heavy_push_block",
                 "vault_cache"),
    "junction": ("magline_anchor", "relay_terminal", "occluder_plate",
                 "beacon_active", "beacon_inactive", "pressure_switch",
                 "supply_chest"),
    "combat-chamber": ("relay_terminal", "timed_heat_vent", "supply_chest",
                       "magline_anchor", "heavy_push_block",
                       "beacon_inactive", "occluder_plate"),
    "cache": ("vault_cache", "supply_chest", "brittle_wall_plug",
              "occluder_plate", "magline_anchor", "heavy_push_block",
              "relay_terminal"),
    "key-decision": ("pressure_switch", "relay_terminal", "magline_anchor",
                     "heavy_push_block", "occluder_plate", "vault_cache",
                     "beacon_inactive"),
    "tool-room": ("vault_cache", "workshop_bench", "relay_terminal",
                  "pressure_switch", "supply_chest", "magline_anchor",
                  "beacon_active"),
    "vault-route": ("occluder_plate", "magline_anchor", "relay_terminal",
                    "heavy_push_block", "supply_chest", "beacon_active",
                    "vault_cache"),
    "midpoint": ("heavy_push_block", "occluder_plate", "relay_terminal",
                 "supply_chest", "magline_anchor", "pressure_switch",
                 "brittle_wall_plug"),
    "boss-threshold": ("beacon_inactive", "relay_terminal", "magline_anchor",
                       "occluder_plate", "pressure_switch",
                       "heavy_push_block", "vault_cache"),
    "boss-arena": ("relay_terminal", "magline_anchor", "beacon_active",
                   "occluder_plate", "pressure_switch", "timed_heat_vent",
                   "heavy_push_block"),
    "aftermath": ("beacon_active", "medal_cabinet", "map_table",
                  "market_counter", "workshop_bench", "supply_chest",
                  "relay_terminal"),
    "den": ("brittle_wall_plug", "supply_chest", "sootbloom_mushrooms",
            "blackfrost_cluster", "heavy_push_block", "occluder_plate",
            "vault_cache"),
    "interior-service": ("market_counter", "shop_sign", "workshop_bench",
                         "map_table", "forge_anvil", "supply_chest",
                         "kiln_furnace"),
}

# What each named site keeps in its halls; a cave answers to its region's
# natural group instead, because a cave is a hole in that region's ground.
SITE_PROPS = {
    "cold-spark": ("circuit_console", "relay_terminal", "pressure_switch"),
    "rootglass-foundry": ("kiln_furnace", "glass_thicket_shrub",
                          "brittle_wall_plug"),
    "tidecoil-pumpworks": ("ceramic_pump", "canal_bollard",
                           "magline_anchor"),
    "bellows-engine": ("timed_heat_vent", "heavy_push_block",
                       "ceramic_pump"),
    "furnace-cathedral": ("kiln_furnace", "relay_ember_pedestal",
                          "timed_heat_vent"),
    "aurora-array": ("frost_antenna_ruin", "beacon_active",
                     "occluder_plate"),
    "null-hearth": ("beacon_inactive", "blackfrost_cluster", "vault_cache"),
}

# Stores that any interior may fall back on once its own two groups run out.
INTERIOR_TAIL = (
    "supply_chest", "relay_terminal", "magline_anchor", "heavy_push_block",
    "occluder_plate", "vault_cache",
)


def _check_prop_vocabularies() -> None:
    """Every vocabulary names a real prop with a declared role and geometry.

    The vocabularies are the whole point of the prop pass, so a typo in one
    of them must fail the build here rather than at the room that reaches
    that group first.  The length floor is what guarantees the placement loop
    can always find a fresh entry instead of repeating one: a settlement asks
    for up to ten supporting props, and the landmark and a gate lock may each
    strike one name out of the list before the loop starts.
    """
    groups: list[tuple[str, tuple[str, ...]]] = [
        ("SETTLEMENT_PROPS", SETTLEMENT_PROPS),
        ("VENUE_PROPS", VENUE_PROPS),
        ("INTERIOR_TAIL", INTERIOR_TAIL),
    ]
    groups += [(f"MINIGAME_PROPS[{key}]", value)
               for key, value in MINIGAME_PROPS.items()]
    groups += [(f"INTERIOR_PROPS[{key}]", value)
               for key, value in INTERIOR_PROPS.items()]
    groups += [(f"SITE_PROPS[{key}]", value)
               for key, value in SITE_PROPS.items()]
    for region, kit in REGION_KITS.items():
        for field in ("landmarks", "natural", "route", "works"):
            groups.append((f"{region}.{field}", getattr(kit, field)))
    for label, names in groups:
        if len(set(names)) != len(names):
            raise ValueError(f"{label} repeats a prop name")
        for name in names:
            if name not in PROPS or name not in PROP_ROLE:
                raise ValueError(
                    f"{label} names {name!r}, which the prop atlas and role "
                    "table do not both carry")
    for name in PROPS:
        if name not in PROP_ROLE:
            raise ValueError(f"prop {name!r} declares no role or footprint")
    for name in MINIGAME_LANDMARKS.values():
        if name not in PROPS:
            raise ValueError(f"minigame landmark {name!r} is not a prop")
    for region, kit in REGION_KITS.items():
        vocabulary = set(kit.natural) | set(kit.route) | set(kit.works)
        if len(vocabulary) < 10:
            raise ValueError(
                f"{region} offers only {len(vocabulary)} distinct props; a "
                "room must be able to furnish itself without repeating one")
    for label, names in (("SETTLEMENT_PROPS", SETTLEMENT_PROPS),
                         ("VENUE_PROPS", VENUE_PROPS)):
        if len(names) < 8:
            raise ValueError(f"{label} is too short to furnish a street")


_check_prop_vocabularies()

SITE_HAZARDS = {
    "cold-spark": "signal",
    "rootglass-foundry": "spike",
    "tidecoil-pumpworks": "current",
    "bellows-engine": "vent",
    "furnace-cathedral": "rail",
    "aurora-array": "ice",
    "null-hearth": "signal",
}

# Walkable bands from the composition contract, as fractions of 176 cells.
DENSITY_BANDS = {
    "overworld": (0.45, 0.70, 0.58),
    "settlement": (0.35, 0.60, 0.47),
    "cave": (0.35, 0.65, 0.50),
    "lair": (0.30, 0.65, 0.48),
    "boss": (0.55, 0.80, 0.68),
}


def _seed(*parts: str) -> int:
    key = "|".join(parts).encode("utf-8")
    return int.from_bytes(hashlib.sha256(key).digest()[:8], "big")


def _rng(*parts: str) -> random.Random:
    return random.Random(_seed(*parts))


# The shallowest row a guardian's feet should stand on (see _place_actors).
BOSS_MIN_ROW = 5


def _clamp(value: int, low: int, high: int) -> int:
    return low if value < low else high if value > high else value


def _in_bounds(row: int, column: int) -> bool:
    return 0 <= row < ROWS and 0 <= column < COLUMNS


class Canvas:
    """Mutable material grid plus the overrides an authored figure needs."""

    def __init__(self, fill: int) -> None:
        self.mat = [[fill] * COLUMNS for _ in range(ROWS)]
        self.ground_over: dict[tuple[int, int], int] = {}
        self.struct_over: dict[tuple[int, int], int] = {}
        self.deco_low: dict[tuple[int, int], int] = {}
        self.deco_high: dict[tuple[int, int], int] = {}
        self.protect: set[tuple[int, int]] = set()
        self.reserved: set[tuple[int, int]] = set()

    def set(self, row: int, column: int, material: int) -> None:
        if _in_bounds(row, column):
            self.mat[row][column] = material

    def walkable(self, row: int, column: int) -> bool:
        return self.mat[row][column] in WALKABLE_MATERIALS

    def cells(self) -> Iterable[tuple[int, int]]:
        for row in range(ROWS):
            for column in range(COLUMNS):
                yield row, column

    def walkable_count(self) -> int:
        return sum(1 for row, column in self.cells()
                   if self.walkable(row, column))


def _neighbours(row: int, column: int) -> list[tuple[int, int]]:
    return [(row - 1, column), (row + 1, column),
            (row, column - 1), (row, column + 1)]


def _flood(canvas: Canvas, sources: Iterable[tuple[int, int]],
           blocked: set[tuple[int, int]] | None = None
           ) -> set[tuple[int, int]]:
    blocked = blocked or set()
    seen: set[tuple[int, int]] = set()
    stack = []
    for cell in sources:
        if canvas.walkable(*cell) and cell not in blocked:
            seen.add(cell)
            stack.append(cell)
    while stack:
        row, column = stack.pop()
        for cell in _neighbours(row, column):
            if not _in_bounds(*cell) or cell in seen or cell in blocked:
                continue
            if canvas.walkable(*cell):
                seen.add(cell)
                stack.append(cell)
    return seen


def _distance_field(canvas: Canvas, sources: Iterable[tuple[int, int]]
                    ) -> dict[tuple[int, int], int]:
    field: dict[tuple[int, int], int] = {}
    frontier = [cell for cell in sources if canvas.walkable(*cell)]
    for cell in frontier:
        field[cell] = 0
    while frontier:
        nxt = []
        for row, column in frontier:
            for cell in _neighbours(row, column):
                if not _in_bounds(*cell) or cell in field:
                    continue
                if canvas.walkable(*cell):
                    field[cell] = field[(row, column)] + 1
                    nxt.append(cell)
        frontier = nxt
    return field


class RoomPlan:
    """Everything the composer decided about one room."""

    def __init__(self, room: dict, world: dict, ctx: "WorldContext") -> None:
        self.room = room
        self.ctx = ctx
        self.room_id = room["id"]
        self.kind = room["kind"]
        self.layer = room["layer"]
        self.region = room["region"]
        self.site = room.get("site")
        self.boss = bool(room.get("boss"))
        self.shop = bool(room.get("shop"))
        self.minigame = room.get("minigame")
        self.exits = list(room.get("exits") or [])
        self.directions = sorted({e["direction"] for e in self.exits})
        self.interior = self.kind in ("cave", "lair")
        if self.interior:
            self.page = PAGE_INTERIORS
            self.band = ctx.theme_index(room)
        else:
            self.page = PAGE_ECHO if self.layer == "echo" else PAGE_HEARTHSIDE
            self.band = REGION_IDS.index(self.region)
        self.kit = REGION_KITS[self.region]
        self.purpose = ctx.purpose(room)
        self.low, self.high, self.target = \
            DENSITY_BANDS[self._density_key()]

    def _density_key(self) -> str:
        if self.boss:
            return "boss"
        if self.kind == "lair":
            return "lair"
        if self.kind == "cave":
            return "cave"
        if self.kind == "settlement":
            return "settlement"
        return "overworld"

    def hazard_slot(self) -> int:
        if self.interior:
            name = SITE_HAZARDS.get(self.site or "", "signal")
            return I_HAZARD.get(name, I_HAZARD["signal"])
        return S_HAZARD[self.kit.hazard]


class WorldContext:
    """Indexes the campaign graph so a room can see its neighbours."""

    def __init__(self, world: dict) -> None:
        self.world = world
        self.rooms = world["rooms"]
        self.by_id = {room["id"]: room for room in self.rooms}
        self.order = {room["id"]: index
                      for index, room in enumerate(self.rooms)}
        self.start_room = world.get("start", {}).get("room")
        self.start_spawn = tuple(
            world.get("start", {}).get("spawn", (96, 176)))
        self._canvases: dict[str, Canvas] = {}
        self._plans: dict[str, RoomPlan] = {}
        self._layers: dict[str, dict] = {}

    def canvas_for(self, room_id: str) -> Canvas:
        canvas = self._canvases.get(room_id)
        if canvas is not None:
            return canvas
        room = self.by_id[room_id]
        plan = self.plan_for(room_id)
        canvas = _build_canvas(room, self, plan)
        self._canvases[room_id] = canvas
        return canvas

    def plan_for(self, room_id: str) -> "RoomPlan":
        plan = self._plans.get(room_id)
        if plan is None:
            plan = RoomPlan(self.by_id[room_id], self.world, self)
            self._plans[room_id] = plan
        return plan

    def layers_for(self, room_id: str) -> dict:
        layers = self._layers.get(room_id)
        if layers is None:
            layers = _author_with_context(self.by_id[room_id], self)
            self._layers[room_id] = layers
        return layers

    def twin_id(self, room: dict) -> str | None:
        if room["layer"] != "echo":
            return None
        room_id = room["id"]
        if not room_id.startswith("echo-"):
            return None
        candidate = room_id[len("echo-"):]
        if candidate in self.by_id and \
                self.by_id[candidate]["layer"] == "hearthside":
            return candidate
        return None

    def theme_index(self, room: dict) -> int:
        site = room.get("site")
        if site in SITE_THEMES:
            return SITE_THEMES[site]
        room_id = room["id"]
        natural = ("-cave", "-hollow", "-grotto", "-den", "-cache")
        if any(room_id.endswith(suffix) for suffix in natural):
            return 1
        return 0

    def purpose(self, room: dict) -> str:
        kind = room["kind"]
        room_id = room["id"]
        if kind == "lair":
            return self._lair_purpose(room)
        if kind == "cave":
            if room.get("minigame"):
                return "venue"
            if room.get("npcs"):
                return "interior-service"
            if room.get("enemies"):
                return "den"
            return "cache"
        if kind == "settlement":
            return "principal-street"
        return self._surface_purpose(room, room_id)

    def _lair_purpose(self, room: dict) -> str:
        room_id = room["id"]
        if room.get("boss"):
            return "boss-arena"
        table = (
            ("-entry", "entrance"),
            ("-conduit", "junction"),
            ("-relay-hall", "junction"),
            ("-schematic-cache", "cache"),
            ("-emitter-cache", "cache"),
            ("-memory-vault", "cache"),
            ("-keyworks", "key-decision"),
            ("-tool-vault", "tool-room"),
            ("-scanner-vault", "tool-room"),
            ("-sealed-crossing", "vault-route"),
            ("-sealed-gallery", "vault-route"),
            ("-sealed-bridge", "vault-route"),
            ("-heartworks", "boss-threshold"),
            ("-counterweight", "midpoint"),
            ("-archive-hearth", "midpoint"),
            ("-archive-echo", "midpoint"),
        )
        for suffix, purpose in table:
            if room_id.endswith(suffix):
                return purpose
        if room_id == "common-hearth":
            return "aftermath"
        return "combat-chamber"

    def _surface_purpose(self, room: dict, room_id: str) -> str:
        exits = room.get("exits") or []
        gated = any(e.get("requires") or e.get("requires_key")
                    for e in exits)
        if room.get("minigame"):
            return "venue"
        if room.get("shop") or len(room.get("npcs") or []) >= 2:
            return "principal-street"
        if room.get("npcs"):
            return "arrival"
        if room.get("phase_gate"):
            return "landmark"
        if gated:
            return "gate"
        if len(exits) <= 1:
            return "quiet-edge"
        if room.get("pickups"):
            return "secret"
        if len(room.get("enemies") or []) >= 2:
            return "encounter"
        if len(exits) >= 3:
            return "route-decision"
        rotation = ("landmark", "vista", "encounter", "route-decision",
                    "recovery")
        pick = _rng("purpose", room_id).randrange(len(rotation))
        return rotation[pick]


# ---------------------------------------------------------------------------
# Composition


def _closing_material(plan: RoomPlan) -> int:
    if plan.interior:
        return MAT_WALL
    if plan.kind == "settlement" or plan.purpose in (
            "principal-street", "arrival", "venue"):
        return MAT_BLOCK
    return MAT_BLOCK


def _close_border(canvas: Canvas, plan: RoomPlan) -> None:
    closing = _closing_material(plan)
    for column in range(COLUMNS):
        canvas.set(0, column, closing)
        canvas.set(ROWS - 1, column, closing)
    for row in range(ROWS):
        canvas.set(row, 0, closing)
        canvas.set(row, COLUMNS - 1, closing)
    rng = _rng("border", plan.room_id)
    # Thicken two edges into an irregular silhouette so the closed room does
    # not read as a picture frame.
    for edge in rng.sample(["north", "south", "west", "east"], 2):
        span = rng.randint(3, 6)
        if edge in ("north", "south"):
            start = rng.randint(1, COLUMNS - 1 - span)
            row = 1 if edge == "north" else ROWS - 2
            for column in range(start, start + span):
                canvas.set(row, column, closing)
        else:
            start = rng.randint(1, ROWS - 1 - span)
            column = 1 if edge == "west" else COLUMNS - 2
            for row in range(start, start + span):
                canvas.set(row, column, closing)


def _opening_cells(direction: str) -> list[tuple[int, int]]:
    top, bottom, left, right = OPENING_RECT[direction]
    return [(row, column)
            for row in range(top, bottom + 1)
            for column in range(left, right + 1)]


def _carve_openings(canvas: Canvas, plan: RoomPlan) -> None:
    lane = MAT_PATH
    for direction in plan.directions:
        for cell in _opening_cells(direction):
            canvas.mat[cell[0]][cell[1]] = lane
            canvas.protect.add(cell)
        if plan.interior or plan.kind == "settlement":
            _frame_doorway(canvas, plan, direction)


def _frame_doorway(canvas: Canvas, plan: RoomPlan, direction: str) -> None:
    """Put a real door in the wall line instead of a hole."""
    door = MAT_DOOR
    if direction == "west":
        cells = [(row, 0) for row in (4, 5, 6)]
    elif direction == "east":
        cells = [(row, COLUMNS - 1) for row in (4, 5, 6)]
    elif direction == "north":
        cells = [(0, column) for column in (7, 8)]
    else:
        cells = [(ROWS - 1, column) for column in (7, 8)]
    for cell in cells:
        canvas.mat[cell[0]][cell[1]] = door
        if plan.interior:
            slot = I_DOOR_OPEN
        else:
            # A settlement closes its edge with a gate, not a house door.
            slot = S_GATE_OPEN
        canvas.struct_over[cell] = slot


def _hub_cell(plan: RoomPlan) -> tuple[int, int]:
    rng = _rng("hub", plan.room_id)
    row = rng.randint(3, ROWS - 4)
    column = rng.randint(4, COLUMNS - 5)
    return row, column


def _draw_line(canvas: Canvas, start: tuple[int, int],
               end: tuple[int, int], material: int, width: int,
               horizontal_first: bool) -> list[tuple[int, int]]:
    cells: list[tuple[int, int]] = []
    row, column = start
    target_row, target_column = end

    def stamp(cell_row: int, cell_column: int) -> None:
        for d_row in range(width):
            for d_column in range(width):
                cell = (cell_row + d_row, cell_column + d_column)
                if not _in_bounds(*cell):
                    continue
                if cell[0] in (0, ROWS - 1) or cell[1] in (0, COLUMNS - 1):
                    continue
                if canvas.mat[cell[0]][cell[1]] != material:
                    canvas.mat[cell[0]][cell[1]] = material
                cells.append(cell)

    if horizontal_first:
        step = 1 if target_column >= column else -1
        for value in range(column, target_column + step, step):
            stamp(row, value)
        column = target_column
        step = 1 if target_row >= row else -1
        for value in range(row, target_row + step, step):
            stamp(value, column)
    else:
        step = 1 if target_row >= row else -1
        for value in range(row, target_row + step, step):
            stamp(value, column)
        row = target_row
        step = 1 if target_column >= column else -1
        for value in range(column, target_column + step, step):
            stamp(row, value)
    return cells


def _route_spine(canvas: Canvas, plan: RoomPlan) -> list[tuple[int, int]]:
    """Connect every opening to a hub with a readable traversal line."""
    hub = _hub_cell(plan)
    width = 1 if plan.kit.road_width == 1 else 2
    if plan.interior:
        width = 2 if plan.purpose in (
            "entrance", "junction", "boss-threshold", "aftermath") else 1
    rng = _rng("spine", plan.room_id)
    spine: list[tuple[int, int]] = []
    for direction in plan.directions:
        anchor = OPENING_ANCHOR[direction]
        spine.extend(_draw_line(
            canvas, anchor, hub, MAT_PATH, width,
            rng.random() < 0.5))
    if not plan.directions:
        spine.extend(_draw_line(canvas, hub, hub, MAT_PATH, width, True))
    canvas.mat[hub[0]][hub[1]] = MAT_PATH
    spine.append(hub)
    plan_hub = hub
    canvas.reserved.update(spine)
    plan.hub = plan_hub  # type: ignore[attr-defined]
    return spine


def _grow_mass(canvas: Canvas, plan: RoomPlan, anchor: tuple[int, int],
               size: int, material: int, rng: random.Random) -> int:
    """Grow one obstacle mass outward from an edge anchor."""
    placed = 0
    frontier = [anchor]
    seen = {anchor}
    while frontier and placed < size:
        index = rng.randrange(len(frontier))
        row, column = frontier.pop(index)
        if not _in_bounds(row, column):
            continue
        cell = (row, column)
        if cell in canvas.protect or cell in canvas.reserved:
            continue
        if cell in canvas.struct_over:
            continue
        canvas.mat[row][column] = material
        placed += 1
        for neighbour in _neighbours(row, column):
            if not _in_bounds(*neighbour) or neighbour in seen:
                continue
            seen.add(neighbour)
            if neighbour in canvas.protect or neighbour in canvas.reserved:
                continue
            frontier.append(neighbour)
    return placed


def _edge_anchors(plan: RoomPlan, rng: random.Random,
                  count: int) -> list[tuple[int, int]]:
    candidates: list[tuple[int, int]] = []
    for column in range(2, COLUMNS - 2):
        candidates.append((1, column))
        candidates.append((ROWS - 2, column))
    for row in range(2, ROWS - 2):
        candidates.append((row, 1))
        candidates.append((row, COLUMNS - 2))
    blocked = set()
    for direction in plan.directions:
        blocked.update(_opening_cells(direction))
    usable = [cell for cell in candidates if cell not in blocked]
    rng.shuffle(usable)
    chosen: list[tuple[int, int]] = []
    for cell in usable:
        if all(abs(cell[0] - other[0]) + abs(cell[1] - other[1]) >= 5
               for other in chosen):
            chosen.append(cell)
        if len(chosen) == count:
            break
    return chosen or usable[:count]


def _barrier_figure(canvas: Canvas, plan: RoomPlan) -> None:
    """One region-signature barrier that splits the room into two halves."""
    kit = plan.kit
    rng = _rng("barrier", plan.room_id)
    vertical = rng.random() < 0.5
    if vertical:
        column = rng.randint(5, COLUMNS - 6)
        span = range(1, ROWS - 1)
        cells = [(row, column) for row in span]
        if kit.barrier in ("channel", "terrace", "drift"):
            cells += [(row, column + 1) for row in span]
    else:
        row = rng.randint(3, ROWS - 4)
        span = range(1, COLUMNS - 1)
        cells = [(row, column) for column in span]
        if kit.barrier in ("channel", "terrace", "drift"):
            cells += [(row + 1, column) for column in span]
    material = {
        "ridge": MAT_BLOCK,
        "grove": MAT_BLOCK,
        "channel": MAT_WATER,
        "terrace": MAT_BLOCK,
        "railcut": MAT_WALL,
        "drift": MAT_BLOCK,
    }[kit.barrier]
    for cell in cells:
        if cell in canvas.protect or cell in canvas.reserved:
            continue
        if not _in_bounds(*cell):
            continue
        canvas.mat[cell[0]][cell[1]] = material
        if kit.barrier == "railcut":
            canvas.struct_over[cell] = S_RAIL_V if vertical else S_RAIL_H
    # The spine already crosses the barrier; mark those cells as a crossing.
    for cell in sorted(canvas.reserved):
        if cell in cells and _in_bounds(*cell):
            canvas.mat[cell[0]][cell[1]] = MAT_PATH
    _mark_crossings(canvas, plan, cells, vertical)


def _mark_crossings(canvas: Canvas, plan: RoomPlan,
                    barrier: list[tuple[int, int]], vertical: bool) -> None:
    # A north-south barrier is crossed east-west, so it takes the deck whose
    # rails run along the north and south edges.
    slot = S_BRIDGE_H if vertical else S_BRIDGE_V
    along = (1, 0) if vertical else (0, 1)
    standing = {cell for cell in barrier
                if _in_bounds(*cell)
                and canvas.mat[cell[0]][cell[1]] not in WALKABLE_MATERIALS}
    for cell in barrier:
        if not _in_bounds(*cell):
            continue
        # Only a gap in a barrier that still stands is a crossing.  Where the
        # spine has dissolved the whole line there is nothing to cross, and
        # marking every cell would chop one road into a row of decks.
        if not any((cell[0] + along[0] * step, cell[1] + along[1] * step)
                   in standing for step in (-1, 1)):
            continue
        if canvas.mat[cell[0]][cell[1]] == MAT_PATH:
            if plan.kit.barrier in ("channel", "terrace"):
                canvas.ground_over[cell] = slot
            elif plan.kit.barrier == "railcut":
                canvas.ground_over[cell] = S_THRESHOLD
            else:
                canvas.ground_over[cell] = S_STAIR


def _compose_wilderness(canvas: Canvas, plan: RoomPlan) -> None:
    kit = plan.kit
    rng = _rng("wild", plan.room_id)
    if plan.purpose in ("route-decision", "landmark", "vista", "gate",
                        "encounter", "secret", "recovery", "quiet-edge"):
        if rng.random() < 0.55:
            _barrier_figure(canvas, plan)
    low, high = kit.mass_count
    count = rng.randint(low, high)
    if plan.purpose in ("encounter", "vista"):
        count = max(2, count - 1)
    if plan.purpose in ("quiet-edge", "secret"):
        count += 1
    anchors = _edge_anchors(plan, rng, count)
    for index, anchor in enumerate(anchors):
        size = rng.randint(*kit.mass_span)
        material = MAT_BLOCK
        if kit.barrier == "channel" and index == 0:
            material = MAT_WATER
        _grow_mass(canvas, plan, anchor, size, material, rng)
    # A few free-standing blockers give the field texture and cover.
    for _ in range(rng.randint(2, 4)):
        row = rng.randint(2, ROWS - 3)
        column = rng.randint(2, COLUMNS - 3)
        cell = (row, column)
        if cell in canvas.protect or cell in canvas.reserved:
            continue
        canvas.mat[row][column] = MAT_BLOCK
    _pinch_travel_lane(canvas, plan)
    _hazard_patch(canvas, plan, rng)


def _pinch_travel_lane(canvas: Canvas, plan: RoomPlan) -> None:
    """Keep the fixed east-west spawn lane from becoming a bare corridor.

    Every west/east exit spawns on the same row, so without deliberate
    intrusion every surface room would show one open three-row band across
    its whole width.  Spurs from the top and bottom edges turn that band into
    a chicane the player has to read.
    """
    rng = _rng("pinch", plan.room_id)
    columns = [column for column in range(3, COLUMNS - 3)]
    rng.shuffle(columns)
    spurs = rng.randint(2, 3)
    used: list[int] = []
    for column in columns:
        if spurs <= 0:
            break
        if any(abs(column - other) < 3 for other in used):
            continue
        from_north = rng.random() < 0.5
        depth = rng.randint(3, 5)
        rows = range(1, 1 + depth) if from_north else \
            range(ROWS - 2, ROWS - 2 - depth, -1)
        drawn = 0
        for row in rows:
            cell = (row, column)
            if cell in canvas.protect or cell in canvas.reserved:
                break
            if cell in canvas.struct_over:
                break
            canvas.mat[row][column] = MAT_BLOCK
            drawn += 1
        if drawn:
            used.append(column)
            spurs -= 1


def _hazard_patch(canvas: Canvas, plan: RoomPlan,
                  rng: random.Random) -> None:
    if plan.purpose in ("arrival", "principal-street", "venue"):
        return
    if rng.random() > 0.45:
        return
    row = rng.randint(2, ROWS - 4)
    column = rng.randint(2, COLUMNS - 5)
    for d_row in range(rng.randint(1, 2)):
        for d_column in range(rng.randint(2, 3)):
            cell = (row + d_row, column + d_column)
            if not _in_bounds(*cell):
                continue
            if cell in canvas.protect or cell in canvas.reserved:
                continue
            if canvas.mat[cell[0]][cell[1]] != MAT_GROUND:
                continue
            canvas.mat[cell[0]][cell[1]] = MAT_HAZARD


def _place_building(canvas: Canvas, top: int, left: int, width: int,
                    height: int, door_column: int) -> bool:
    if top < 1 or left < 1:
        return False
    if top + height > ROWS - 1 or left + width > COLUMNS - 1:
        return False
    cells = [(row, column)
             for row in range(top, top + height)
             for column in range(left, left + width)]
    for cell in cells:
        if cell in canvas.protect or cell in canvas.reserved:
            return False
    for row, column in cells:
        canvas.mat[row][column] = MAT_WALL
        if row == top + height - 1:
            canvas.struct_over[(row, column)] = S_BUILDING_WALL
        elif row == top:
            canvas.struct_over[(row, column)] = S_ROOF
        else:
            canvas.struct_over[(row, column)] = S_ROOF
    canvas.struct_over[(top, left)] = S_ROOF_W
    canvas.struct_over[(top, left + width - 1)] = S_ROOF_E
    door = (top + height - 1, _clamp(door_column, left, left + width - 1))
    canvas.mat[door[0]][door[1]] = MAT_DOOR
    canvas.struct_over[door] = S_DOOR_OPEN
    canvas.reserved.add(door)
    if door[0] + 1 < ROWS - 1:
        porch = (door[0] + 1, door[1])
        if porch not in canvas.protect:
            canvas.mat[porch[0]][porch[1]] = MAT_PATH
            canvas.ground_over[porch] = S_PORCH
            canvas.reserved.add(porch)
    return True


def _compose_settlement(canvas: Canvas, plan: RoomPlan) -> None:
    rng = _rng("town", plan.room_id)
    placed = 0
    wanted = 4 if plan.kind == "settlement" else 3
    attempts = 0
    slots = [(1, 1), (1, 5), (1, 10), (6, 1), (6, 6), (6, 11),
             (4, 2), (4, 11), (7, 4)]
    rng.shuffle(slots)
    while placed < wanted and attempts < 40 and slots:
        attempts += 1
        top, left = slots.pop(0) if slots else (1, 1)
        width = rng.randint(3, 5)
        height = rng.randint(2, 3)
        door = left + rng.randrange(width)
        if _place_building(canvas, top, left, width, height, door):
            placed += 1
    # Service structures shape the remaining street space.
    for _ in range(rng.randint(2, 4)):
        row = rng.randint(2, ROWS - 3)
        column = rng.randint(2, COLUMNS - 4)
        length = rng.randint(2, 4)
        horizontal = rng.random() < 0.5
        for step in range(length):
            cell = (row, column + step) if horizontal else \
                (row + step, column)
            if not _in_bounds(*cell):
                continue
            if cell in canvas.protect or cell in canvas.reserved:
                continue
            if cell in canvas.struct_over:
                continue
            canvas.mat[cell[0]][cell[1]] = MAT_WALL
            canvas.struct_over[cell] = \
                S_FENCE_H if horizontal else S_FENCE_V
    plan.building_count = placed  # type: ignore[attr-defined]


def _carve_chamber(canvas: Canvas, top: int, left: int, height: int,
                   width: int, material: int) -> list[tuple[int, int]]:
    cells: list[tuple[int, int]] = []
    for row in range(max(1, top), min(ROWS - 2, top + height - 1) + 1):
        for column in range(max(1, left),
                            min(COLUMNS - 2, left + width - 1) + 1):
            canvas.mat[row][column] = material
            cells.append((row, column))
    return cells


def _compose_cave(canvas: Canvas, plan: RoomPlan) -> None:
    rng = _rng("cave", plan.room_id)
    chambers = rng.randint(2, 3)
    if plan.purpose in ("interior-service", "venue"):
        chambers = 2
    centres: list[tuple[int, int]] = []
    for index in range(chambers):
        height = rng.randint(3, 5)
        width = rng.randint(4, 7)
        top = rng.randint(1, ROWS - 1 - height)
        left = rng.randint(1, COLUMNS - 1 - width)
        _carve_chamber(canvas, top, left, height, width, MAT_PATH)
        centres.append((top + height // 2, left + width // 2))
    for first, second in zip(centres, centres[1:]):
        _draw_line(canvas, first, second, MAT_PATH, 1, rng.random() < 0.5)
    for direction in plan.directions:
        anchor = OPENING_ANCHOR[direction]
        _draw_line(canvas, anchor, centres[0], MAT_PATH, 1,
                   rng.random() < 0.5)
    # An alcove gives the reward or the shopkeeper a pocket of their own.
    row = rng.randint(2, ROWS - 4)
    column = rng.randint(2, COLUMNS - 4)
    _carve_chamber(canvas, row, column, 2, 2, MAT_PATH)
    plan.alcove = (row, column)  # type: ignore[attr-defined]
    if plan.purpose in ("interior-service", "venue"):
        _interior_fittings(canvas, plan, rng)


def _interior_fittings(canvas: Canvas, plan: RoomPlan,
                       rng: random.Random) -> None:
    """Counters and benches make an interior read as a business."""
    row = rng.randint(2, ROWS - 4)
    column = rng.randint(3, COLUMNS - 6)
    length = rng.randint(3, 4)
    for step in range(length):
        cell = (row, column + step)
        if cell in canvas.protect or cell in canvas.reserved:
            continue
        if not _in_bounds(*cell):
            continue
        canvas.mat[cell[0]][cell[1]] = MAT_MECH
        canvas.struct_over[cell] = I_MECH[step % len(I_MECH)]


def _lair_figure(canvas: Canvas, plan: RoomPlan) -> None:
    """Wall and hazard figures that give each lair room its own grammar."""
    rng = _rng("lair", plan.room_id)
    purpose = plan.purpose
    hazard = plan.hazard_slot()

    def block(top: int, left: int, height: int, width: int,
              material: int = MAT_WALL) -> None:
        for row in range(top, top + height):
            for column in range(left, left + width):
                cell = (row, column)
                if not _in_bounds(*cell):
                    continue
                if cell in canvas.protect or cell in canvas.reserved:
                    continue
                canvas.mat[row][column] = material

    if purpose == "entrance":
        block(2, 2, 3, 2)
        block(2, COLUMNS - 4, 3, 2)
        block(ROWS - 4, 6, 2, 4)
        for column in range(5, 11):
            cell = (5, column)
            if cell not in canvas.reserved and cell not in canvas.protect:
                canvas.mat[5][column] = MAT_MECH
                canvas.struct_over[cell] = I_SIGNATURE[column % 4]
    elif purpose == "junction":
        column = rng.randint(5, 7)
        block(1, column, 4, 1)
        block(ROWS - 5, column + 4, 4, 1)
        block(4, 2, 1, 3)
        block(6, COLUMNS - 5, 1, 3)
    elif purpose == "combat-chamber":
        for row in (3, 6):
            for column in (4, 7, 10):
                block(row, column + (0 if row == 3 else 1), 2, 2)
    elif purpose == "tool-room":
        block(2, 3, 2, 3)
        block(ROWS - 4, COLUMNS - 6, 2, 3)
        for column in range(4, 12):
            cell = (5, column)
            if cell in canvas.reserved or cell in canvas.protect:
                continue
            canvas.mat[5][column] = MAT_HAZARD
            canvas.ground_over[cell] = hazard
        plinth = (7, rng.randint(5, 10))
        canvas.mat[plinth[0]][plinth[1]] = MAT_MECH
        canvas.struct_over[plinth] = I_MECH[2]
    elif purpose == "key-decision":
        block(2, 2, 3, 3)
        block(ROWS - 5, COLUMNS - 5, 3, 3)
        block(4, 7, 3, 2)
        for row in (3, ROWS - 4):
            cell = (row, 8)
            if cell not in canvas.protect:
                canvas.mat[row][8] = MAT_MECH
                canvas.struct_over[cell] = I_MECH[3]
    elif purpose == "vault-route":
        column = rng.randint(6, 9)
        for row in range(1, ROWS - 1):
            cell = (row, column)
            if cell in canvas.reserved or cell in canvas.protect:
                continue
            canvas.mat[row][column] = MAT_WALL
        gap = rng.choice([3, 7])
        for row in (gap, gap + 1):
            if _in_bounds(row, column):
                canvas.mat[row][column] = MAT_DOOR
                canvas.struct_over[(row, column)] = I_DOOR_OPEN
        block(2, column - 4, 2, 3)
        block(ROWS - 4, column + 2, 2, 3)
    elif purpose == "boss-threshold":
        block(2, 2, 2, 4)
        block(2, COLUMNS - 6, 2, 4)
        block(ROWS - 4, 2, 2, 4)
        block(ROWS - 4, COLUMNS - 6, 2, 4)
        for column in range(6, 10):
            cell = (2, column)
            if cell in canvas.protect or cell in canvas.reserved:
                continue
            canvas.mat[2][column] = MAT_MECH
            canvas.struct_over[cell] = I_SIGNATURE[column % 4]
    elif purpose == "cache":
        top = rng.randint(2, 4)
        left = rng.randint(3, 9)
        block(top, left, 4, 5)
        _carve_chamber(canvas, top + 1, left + 1, 2, 3, MAT_PATH)
        door = (top + 3, left + 2)
        if _in_bounds(*door):
            canvas.mat[door[0]][door[1]] = MAT_DOOR
            canvas.struct_over[door] = I_DOOR_OPEN
        plan.vault = (top + 1, left + 1)  # type: ignore[attr-defined]
    elif purpose == "midpoint":
        block(2, 8, 5, 5, MAT_MECH)
        for row in range(2, 7):
            for column in range(8, 13):
                cell = (row, column)
                if canvas.mat[row][column] == MAT_MECH:
                    canvas.struct_over[cell] = \
                        I_SIGNATURE[(row + column) % 4]
        for column in range(2, 7):
            cell = (ROWS - 3, column)
            if cell in canvas.reserved or cell in canvas.protect:
                continue
            canvas.mat[ROWS - 3][column] = MAT_HAZARD
            canvas.ground_over[cell] = hazard
    elif purpose == "aftermath":
        block(3, 6, 3, 4, MAT_MECH)
        for row in range(3, 6):
            for column in range(6, 10):
                if canvas.mat[row][column] == MAT_MECH:
                    canvas.struct_over[(row, column)] = I_MECH[5]
        _carve_chamber(canvas, 4, 7, 1, 2, MAT_PATH)
    else:
        block(3, 4, 2, 3)
        block(6, 9, 2, 3)


def _compose_boss(canvas: Canvas, plan: RoomPlan) -> None:
    """An arena authored around its boss: offset core, limited cover."""
    rng = _rng("arena", plan.room_id)
    for column in range(1, COLUMNS - 1):
        canvas.set(1, column, MAT_WALL)
    core_left = rng.choice([3, 9])
    core_top = rng.choice([3, 6])
    for row in range(core_top, core_top + 2):
        for column in range(core_left, core_left + 3):
            cell = (row, column)
            if not _in_bounds(*cell) or cell in canvas.protect:
                continue
            canvas.mat[row][column] = MAT_MECH
            canvas.struct_over[cell] = I_SIGNATURE[(row + column) % 4]
    plan.boss_core = (core_top, core_left)  # type: ignore[attr-defined]
    cover = rng.randint(3, 5)
    used: list[tuple[int, int]] = []
    for _ in range(cover):
        for _attempt in range(12):
            row = rng.randint(3, ROWS - 3)
            column = rng.randint(2, COLUMNS - 3)
            cell = (row, column)
            if cell in canvas.protect or cell in canvas.reserved:
                continue
            if any(abs(row - r) + abs(column - c) < 3 for r, c in used):
                continue
            canvas.mat[row][column] = MAT_WALL
            used.append(cell)
            break
    # A shallow hazard arc gives the arena its pattern without a full ring.
    hazard = plan.hazard_slot()
    arc_row = rng.choice([2, ROWS - 3])
    for column in range(4, COLUMNS - 4):
        cell = (arc_row, column)
        if cell in canvas.protect or cell in canvas.reserved:
            continue
        if canvas.mat[arc_row][column] != MAT_PATH:
            continue
        if (column + arc_row) % 3 == 0:
            canvas.mat[arc_row][column] = MAT_HAZARD
            canvas.ground_over[cell] = hazard


# ---------------------------------------------------------------------------
# Repair, density, and quality passes


def _entry_cells(plan: RoomPlan, ctx: WorldContext) -> list[tuple[int, int]]:
    cells = [OPENING_ANCHOR[direction] for direction in plan.directions]
    if plan.room_id == ctx.start_room:
        start = ctx.start_spawn
        cells.append((int(start[1]) // TILE, int(start[0]) // TILE))
    if not cells:
        cells.append((ROWS // 2, COLUMNS // 2))
    return cells


def _repair_connectivity(canvas: Canvas, plan: RoomPlan,
                         sources: list[tuple[int, int]]) -> None:
    """Carve or close until every walkable cell is reachable."""
    for _ in range(24):
        reachable = _flood(canvas, sources)
        stranded = [cell for cell in canvas.cells()
                    if canvas.walkable(*cell) and cell not in reachable]
        if not stranded:
            return
        pockets = _pockets(canvas, stranded)
        pockets.sort(key=lambda group: (-len(group), sorted(group)[0]))
        pocket = pockets[0]
        if len(pocket) >= 3:
            _carve_to(canvas, pocket, reachable)
        else:
            closing = MAT_WALL if plan.interior else MAT_BLOCK
            for cell in pocket:
                if cell in canvas.protect:
                    continue
                canvas.mat[cell[0]][cell[1]] = closing
    # Last resort: open a straight lane from the hub to every stranded cell.
    reachable = _flood(canvas, sources)
    for cell in list(canvas.cells()):
        if canvas.walkable(*cell) and cell not in reachable:
            _draw_line(canvas, sources[0], cell, MAT_PATH, 1, True)


def _pockets(canvas: Canvas, cells: list[tuple[int, int]]
             ) -> list[list[tuple[int, int]]]:
    remaining = set(cells)
    groups: list[list[tuple[int, int]]] = []
    while remaining:
        seed = sorted(remaining)[0]
        stack = [seed]
        remaining.discard(seed)
        group = [seed]
        while stack:
            row, column = stack.pop()
            for cell in _neighbours(row, column):
                if cell in remaining:
                    remaining.discard(cell)
                    group.append(cell)
                    stack.append(cell)
        groups.append(group)
    return groups


def _carve_to(canvas: Canvas, pocket: list[tuple[int, int]],
              reachable: set[tuple[int, int]]) -> None:
    """Dig the cheapest corridor from a stranded pocket to the main space."""
    start = sorted(pocket)[0]
    came: dict[tuple[int, int], tuple[int, int] | None] = {start: None}
    frontier = [start]
    goal: tuple[int, int] | None = None
    while frontier and goal is None:
        nxt: list[tuple[int, int]] = []
        for cell in frontier:
            for neighbour in _neighbours(*cell):
                if not _in_bounds(*neighbour) or neighbour in came:
                    continue
                if neighbour[0] in (0, ROWS - 1) or \
                        neighbour[1] in (0, COLUMNS - 1):
                    continue
                came[neighbour] = cell
                if neighbour in reachable:
                    goal = neighbour
                    break
                nxt.append(neighbour)
            if goal is not None:
                break
        frontier = nxt
    if goal is None:
        return
    cursor: tuple[int, int] | None = goal
    while cursor is not None:
        if canvas.mat[cursor[0]][cursor[1]] not in WALKABLE_MATERIALS:
            canvas.mat[cursor[0]][cursor[1]] = MAT_PATH
        cursor = came[cursor]


def _prefix_walkable(canvas: Canvas) -> list[list[int]]:
    table = [[0] * (COLUMNS + 1) for _ in range(ROWS + 1)]
    for row in range(ROWS):
        for column in range(COLUMNS):
            value = 1 if canvas.walkable(row, column) else 0
            table[row + 1][column + 1] = (
                value + table[row][column + 1] + table[row + 1][column]
                - table[row][column])
    return table


def _rect_sum(table: list[list[int]], top: int, left: int, height: int,
              width: int) -> int:
    return (table[top + height][left + width] - table[top][left + width]
            - table[top + height][left] + table[top][left])


FORBIDDEN_RECTS = ((6, 8), (5, 9), (8, 6), (9, 5))


def _break_open_rects(canvas: Canvas, plan: RoomPlan,
                      sources: list[tuple[int, int]]) -> None:
    """No purposeless open rectangle larger than 8x5 cells."""
    if plan.boss:
        return
    shapes = FORBIDDEN_RECTS
    if plan.kind in ("cave", "lair"):
        shapes = ((7, 10), (10, 7))
    closing = MAT_WALL if plan.interior else MAT_BLOCK
    for _ in range(24):
        table = _prefix_walkable(canvas)
        found = None
        for height, width in shapes:
            if height > ROWS or width > COLUMNS:
                continue
            for top in range(ROWS - height + 1):
                for left in range(COLUMNS - width + 1):
                    if _rect_sum(table, top, left, height, width) == \
                            height * width:
                        found = (top, left, height, width)
                        break
                if found:
                    break
            if found:
                break
        if not found:
            return
        top, left, height, width = found
        rng = _rng("openrect", plan.room_id, str(top), str(left))
        placed = False
        for _attempt in range(20):
            row = top + rng.randrange(1, height - 1)
            column = left + rng.randrange(1, width - 1)
            cell = (row, column)
            if cell in canvas.protect or cell in canvas.reserved:
                continue
            previous = canvas.mat[row][column]
            canvas.mat[row][column] = closing
            if _flood(canvas, sources) >= {
                    c for c in canvas.cells() if canvas.walkable(*c)}:
                placed = True
                break
            canvas.mat[row][column] = previous
        if not placed:
            return


def _adjust_density(canvas: Canvas, plan: RoomPlan,
                    sources: list[tuple[int, int]]) -> None:
    # The low bound carries headroom because prop footprints later claim a
    # handful of otherwise walkable cells.
    low = int(plan.low * CELL_COUNT) + 8
    high = int(plan.high * CELL_COUNT) - 2
    closing = MAT_WALL if plan.interior else MAT_BLOCK
    opening = MAT_PATH if plan.interior else MAT_GROUND
    rng = _rng("density", plan.room_id)
    for _ in range(240):
        count = canvas.walkable_count()
        if low <= count <= high:
            break
        if count > high:
            candidates = _open_field_cells(canvas)
            candidates = [cell for cell in candidates
                          if cell not in canvas.protect
                          and cell not in canvas.reserved]
            if not candidates:
                break
            done = False
            for cell in candidates[:32]:
                previous = canvas.mat[cell[0]][cell[1]]
                canvas.mat[cell[0]][cell[1]] = closing
                walkables = {c for c in canvas.cells()
                             if canvas.walkable(*c)}
                if _flood(canvas, sources) == walkables:
                    done = True
                    break
                canvas.mat[cell[0]][cell[1]] = previous
            if not done:
                break
        else:
            candidates = [cell for cell in canvas.cells()
                          if not canvas.walkable(*cell)
                          and 1 <= cell[0] < ROWS - 1
                          and 1 <= cell[1] < COLUMNS - 1
                          and any(canvas.walkable(*n)
                                  for n in _neighbours(*cell)
                                  if _in_bounds(*n))]
            free_form = [cell for cell in candidates
                         if cell not in canvas.struct_over]
            candidates = free_form or candidates
            if not candidates:
                break
            rng.shuffle(candidates)
            cell = candidates[0]
            canvas.struct_over.pop(cell, None)
            canvas.mat[cell[0]][cell[1]] = opening


def _open_field_cells(canvas: Canvas) -> list[tuple[int, int]]:
    """Walkable cells furthest from any blocker, i.e. the emptiest space."""
    blockers = [cell for cell in canvas.cells()
                if not canvas.walkable(*cell)]
    scores: list[tuple[int, tuple[int, int]]] = []
    for cell in canvas.cells():
        if not canvas.walkable(*cell):
            continue
        if cell[0] in (0, ROWS - 1) or cell[1] in (0, COLUMNS - 1):
            continue
        best = min((abs(cell[0] - b[0]) + abs(cell[1] - b[1])
                    for b in blockers), default=99)
        scores.append((-best, cell))
    scores.sort()
    return [cell for _, cell in scores]


# ---------------------------------------------------------------------------
# Slot resolution


def _material_at(canvas: Canvas, row: int, column: int,
                 outside: int) -> int:
    if not _in_bounds(row, column):
        return outside
    return canvas.mat[row][column]


def _mask_key(north: bool, south: bool, west: bool, east: bool,
              north_west: bool, north_east: bool, south_west: bool,
              south_east: bool) -> str:
    """Classify a cell from which of its neighbours share its material.

    The booleans are True when the neighbour is *not* part of the region, so
    every key names the side or corner that faces open space, which is the
    convention the published kit layout records for every directional slot.
    """
    open_count = sum((north, south, west, east))
    if open_count == 4:
        return "solitary"
    if open_count == 3:
        # A tip with one connection.  Three of the four sides are open and no
        # piece covers three, but three open sides always contain a full
        # opposite pair, so the ridge piece covers two of them.  A face piece
        # would only cover one and let the mass bleed into two open cells.
        return "ridge_H" if north and south else "ridge_V"
    if open_count == 2:
        if north and south:
            return "ridge_H"
        if west and east:
            return "ridge_V"
        vertical = "N" if north else "S"
        horizontal = "W" if west else "E"
        return "outer_" + vertical + horizontal
    if open_count == 1:
        side = "north" if north else "south" if south else \
            "west" if west else "east"
        return "face_" + side
    for name, flag in (("NW", north_west), ("NE", north_east),
                       ("SW", south_west), ("SE", south_east)):
        if flag:
            return "inner_" + name
    return "fill"


def _region_key(canvas: Canvas, row: int, column: int,
                members: frozenset[int], outside: int) -> str:
    def opened(d_row: int, d_column: int) -> bool:
        return _material_at(canvas, row + d_row, column + d_column,
                            outside) not in members

    return _mask_key(
        opened(-1, 0), opened(1, 0), opened(0, -1), opened(0, 1),
        opened(-1, -1), opened(-1, 1), opened(1, -1), opened(1, 1))


def _path_key(canvas: Canvas, plan: RoomPlan, row: int,
              column: int) -> str:
    """Classify one path cell against its eight neighbours.

    48-59 are area pieces and follow the same rule as every other directional
    slot in the kit: the key names the side or corner where the OTHER
    material lies.  60-71 are lane pieces and name their arms instead, because
    a one-cell-wide lane has no area to take a boundary from.
    """
    members = frozenset({MAT_PATH, MAT_DOOR})

    def is_path(d_row: int, d_column: int) -> bool:
        target_row, target_column = row + d_row, column + d_column
        if not _in_bounds(target_row, target_column):
            return _off_map_is_lane(plan, target_row, target_column)
        return canvas.mat[target_row][target_column] in members

    north, south = is_path(-1, 0), is_path(1, 0)
    west, east = is_path(0, -1), is_path(0, 1)
    count = sum((north, south, west, east))
    if count == 4:
        missing = [name for name, flag in (
            ("NW", is_path(-1, -1)), ("NE", is_path(-1, 1)),
            ("SW", is_path(1, -1)), ("SE", is_path(1, 1))) if not flag]
        if not missing:
            return "fill"
        if len(missing) == 4:
            return "junction"
        return "inner_" + missing[0]
    if count == 3:
        absent = "north" if not north else "south" if not south else \
            "west" if not west else "east"
        body = {
            "north": (is_path(1, -1), is_path(1, 1)),
            "south": (is_path(-1, -1), is_path(-1, 1)),
            "west": (is_path(-1, 1), is_path(1, 1)),
            "east": (is_path(-1, -1), is_path(1, -1)),
        }[absent]
        if all(body):
            return "edge_" + absent
        return "tee_" + {"north": "south", "south": "north",
                         "west": "east", "east": "west"}[absent]
    if count == 2:
        if west and east:
            return "straight_H"
        if north and south:
            return "straight_V"
        # A convex corner of the path area.  The two sides that carry the
        # path are closed, so the piece is named for the two that are open.
        vertical = "S" if north else "N"
        horizontal = "E" if west else "W"
        return "outer_" + vertical + horizontal
    if count == 1:
        side = "north" if north else "south" if south else \
            "west" if west else "east"
        return "end_" + side
    return "boundary"


def _off_map_is_lane(plan: RoomPlan, row: int, column: int) -> bool:
    """Roads leave the room only through an authored opening."""
    if row < 0:
        return "north" in plan.directions and column in (7, 8)
    if row >= ROWS:
        return "south" in plan.directions and column in (7, 8)
    if column < 0:
        return "west" in plan.directions and row in (4, 5, 6)
    if column >= COLUMNS:
        return "east" in plan.directions and row in (4, 5, 6)
    return False


def _ground_variant(plan: RoomPlan, row: int, column: int,
                    palette: tuple[int, ...]) -> int:
    value = _seed("ground", plan.room_id, str(row), str(column))
    # Three cells in four came back as the base slot, which is why floors
    # read as one flat colour with detail only around the edges: an outdoor
    # hollow and a built interior were dominated by their base cell at 50%
    # and 60% of the visible playfield.  The kit carries eight ground slots
    # and every one of them is walkable, so spending them costs nothing in
    # collision terms.  The base stays the single most common cell - this is
    # ground texture, not noise - but no longer swamps the rest.
    if value % 100 < 42:
        return palette[0]
    return palette[1 + (value >> 8) % (len(palette) - 1)]


def _resolve_layers(canvas: Canvas, plan: RoomPlan) -> dict[str, Any]:
    ground = [[0] * COLUMNS for _ in range(ROWS)]
    structure: list[list[int | None]] = [
        [None] * COLUMNS for _ in range(ROWS)]
    deco_low: list[list[int | None]] = [[None] * COLUMNS
                                        for _ in range(ROWS)]
    deco_high: list[list[int | None]] = [[None] * COLUMNS
                                         for _ in range(ROWS)]
    collision = [["."] * COLUMNS for _ in range(ROWS)]
    interior = plan.interior
    base_palette = I_FLOOR if interior else tuple(range(8))
    lane_palette = I_LANE if interior else S_ROAD_FILL

    for row, column in canvas.cells():
        material = canvas.mat[row][column]
        cell = (row, column)
        if material == MAT_GROUND:
            ground[row][column] = _ground_variant(plan, row, column,
                                                  base_palette)
        elif material == MAT_PATH:
            key = _path_key(canvas, plan, row, column)
            if interior:
                ground[row][column] = _ground_variant(
                    plan, row, column, lane_palette)
            elif key == "fill":
                ground[row][column] = _ground_variant(
                    plan, row, column, lane_palette)
            else:
                ground[row][column] = S_TRANSITION[key]
        elif material == MAT_DOOR:
            # A doorstep is laid, not worn: interiors keep the service floor,
            # surfaces get the paved fill.
            ground[row][column] = _ground_variant(
                plan, row, column, lane_palette if interior else S_PLAZA_FILL)
            structure[row][column] = canvas.struct_over.get(
                cell, I_DOOR_OPEN if interior else S_DOOR_OPEN)
        elif material == MAT_BLOCK:
            ground[row][column] = _ground_variant(plan, row, column,
                                                  base_palette)
            key = _region_key(canvas, row, column,
                              frozenset({MAT_BLOCK}), MAT_BLOCK)
            structure[row][column] = S_MASS[key]
            collision[row][column] = "#"
        elif material == MAT_WALL:
            ground[row][column] = _ground_variant(plan, row, column,
                                                  base_palette)
            if cell in canvas.struct_over:
                structure[row][column] = canvas.struct_over[cell]
            elif interior:
                structure[row][column] = _interior_wall_slot(canvas, row,
                                                             column)
            else:
                key = _region_key(canvas, row, column,
                                  frozenset({MAT_WALL}), MAT_WALL)
                structure[row][column] = S_MASS[key]
            collision[row][column] = "#"
        elif material == MAT_WATER:
            key = _region_key(canvas, row, column,
                              frozenset({MAT_WATER}), MAT_WATER)
            ground[row][column] = S_WATER_BODY if key == "fill" \
                else S_WATER_EDGE
            collision[row][column] = "#"
        elif material == MAT_PIT:
            if interior:
                ground[row][column] = I_PIT
            else:
                key = _region_key(canvas, row, column,
                                  frozenset({MAT_PIT}), MAT_PIT)
                ground[row][column] = S_PIT_BODY if key == "fill" \
                    else S_PIT_EDGE
            collision[row][column] = "#"
        elif material == MAT_HAZARD:
            ground[row][column] = canvas.ground_over.get(
                cell, plan.hazard_slot())
            collision[row][column] = "~"
        elif material == MAT_MECH:
            ground[row][column] = _ground_variant(plan, row, column,
                                                  base_palette)
            structure[row][column] = canvas.struct_over.get(
                cell, I_MECH[0] if interior else S_BUILDING_WALL)
            collision[row][column] = "#"
        if cell in canvas.ground_over and material in (
                MAT_PATH, MAT_HAZARD, MAT_DOOR):
            ground[row][column] = canvas.ground_over[cell]

    for cell, slot in canvas.deco_low.items():
        deco_low[cell[0]][cell[1]] = slot
    for cell, slot in canvas.deco_high.items():
        deco_high[cell[0]][cell[1]] = slot
    return {
        "ground": ground,
        "structure": structure,
        "decoration_low": deco_low,
        "decoration_high": deco_high,
        "collision": collision,
    }


def _interior_wall_slot(canvas: Canvas, row: int, column: int) -> int:
    """A wall autotiles against walls, fittings and pits alike.

    Those three are all solid built material, so a console set into a wall
    line continues the wall rather than punching a hole in it.
    """
    members = frozenset({MAT_WALL, MAT_MECH, MAT_PIT})
    return I_WALL[_region_key(canvas, row, column, members, MAT_WALL)]


# ---------------------------------------------------------------------------
# Decoration, props, actors


def _scatter_decoration(canvas: Canvas, plan: RoomPlan) -> None:
    rng = _rng("deco", plan.room_id)
    interior = plan.interior
    # Ten to eighteen cells out of a hundred and seventy-six left rooms
    # decorated around their edges and hollow through the middle.  Decoration
    # is a presentation layer - collision is authored separately - so this is
    # free to raise.
    budget = rng.randint(16, 26)
    cells = [cell for cell in canvas.cells()
             if cell not in canvas.protect]
    rng.shuffle(cells)
    for cell in cells:
        if budget <= 0:
            break
        row, column = cell
        material = canvas.mat[row][column]
        if material in (MAT_WATER, MAT_HAZARD, MAT_PIT, MAT_MECH):
            continue
        if material == MAT_DOOR:
            continue
        near_mass = any(
            _material_at(canvas, row + d_row, column + d_column,
                         MAT_GROUND) in (MAT_BLOCK, MAT_WALL)
            for d_row, d_column in ((-1, 0), (1, 0), (0, -1), (0, 1)))
        if interior:
            slot = I_DECO[(row * 3 + column) % len(I_DECO)]
        elif material == MAT_PATH:
            slot = S_DECO_SCUFF if (row + column) % 2 else S_DECO_PEBBLE
        elif near_mass:
            slot = plan.kit.deco[0]
        else:
            slot = plan.kit.deco[(row + column) % len(plan.kit.deco)]
        # Open ground away from any wall was skipped half the time, which is
        # the middle of the room specifically: measured across the world,
        # decoration reached 10.2% of perimeter cells but only 6.3% of
        # interior ones.  Thin it still, so detail continues to gather near
        # structure, but not to the point of an empty floor.
        if material == MAT_GROUND and not near_mass and rng.random() < 0.28:
            continue
        canvas.deco_low[cell] = slot
        budget -= 1
    _overhead_decoration(canvas, plan, rng)


def _overhead_decoration(canvas: Canvas, plan: RoomPlan,
                         rng: random.Random) -> None:
    """Canopy and roof edge that Kilix can walk behind."""
    overhead = I_OVERHEAD if plan.interior else (S_DECO_CANOPY,
                                                 S_DECO_OVERHEAD)
    placed = 0
    limit = 6 if (plan.interior or plan.kit.canopy) else 3
    for row, column in canvas.cells():
        if placed >= limit:
            break
        cell = (row, column)
        if cell in canvas.protect or row == 0:
            continue
        above = canvas.mat[row - 1][column]
        if above not in (MAT_BLOCK, MAT_WALL):
            continue
        if not canvas.walkable(row, column):
            continue
        if rng.random() > 0.5:
            continue
        canvas.deco_high[cell] = overhead[(row + column) % len(overhead)]
        placed += 1
    for row, column in canvas.cells():
        if canvas.mat[row][column] in (MAT_BLOCK, MAT_WALL) and \
                (row + column) % 7 == 0:
            canvas.deco_high[(row, column)] = \
                overhead[(row * 2 + column) % len(overhead)]


def _clear_overhead_over_objects(deco_high: list[list[Any]], room: dict,
                                 plan: RoomPlan) -> None:
    """Never hide something the player has to find under overhead art.

    Actors are placed after the tile layers are resolved, so a canopy or roof
    edge can legitimately land on a cell that later receives a pickup or an
    NPC.  Clearing the overhead cell is the right repair: the object is the
    reason the room exists, the decoration is not.
    """
    for item in list(room.get("pickups") or []) + list(room.get("npcs") or []):
        x, y = item["position"]
        row = int(y) // TILE
        column = int(x) // TILE
        if 0 <= row < ROWS and 0 <= column < COLUMNS:
            deco_high[row][column] = None
    # Enemies too, across the whole sprite: a roof edge drawn through a
    # guardian's chest hides its tells and reads as a rendering fault.
    for enemy in room.get("enemies") or []:
        x, y = enemy["position"]
        row = int(y) // TILE
        column = int(x) // TILE
        rows_up, half = (5, 3) if enemy.get("boss") else (1, 1)
        for r in range(row - rows_up, row + 1):
            for c in range(column - half, column + half):
                if 0 <= r < ROWS and 0 <= c < COLUMNS:
                    deco_high[r][c] = None
    for direction in plan.directions:
        for cell in _opening_cells(direction):
            if _in_bounds(*cell):
                deco_high[cell[0]][cell[1]] = None


def _cell_centre(row: int, column: int) -> tuple[float, float]:
    return (column * TILE + TILE / 2.0, row * TILE + TILE / 2.0)


def _foot_anchor(row: int, column: int) -> tuple[float, float]:
    return (column * TILE + TILE / 2.0, row * TILE + TILE - 6.0)


def _entry_volumes(plan: RoomPlan) -> list[dict[str, Any]]:
    volumes = []
    for direction in plan.directions:
        point = ENTRY_POINT[direction]
        volumes.append({
            "direction": direction,
            "position": [point[0], point[1]],
            "radius": ENTRY_RADIUS,
        })
    return volumes


def _blocked_for_actors(canvas: Canvas, plan: RoomPlan
                        ) -> set[tuple[int, int]]:
    """Openings plus a one-cell margin stay clear of props and actors."""
    blocked = set(canvas.protect)
    for direction in plan.directions:
        for cell in _opening_cells(direction):
            blocked.add(cell)
            for neighbour in _neighbours(*cell):
                if _in_bounds(*neighbour):
                    blocked.add(neighbour)
        blocked.add(OPENING_ANCHOR[direction])
    return blocked


def _landmark_choice(plan: RoomPlan) -> str:
    if plan.purpose == "venue":
        # The apparatus the minigame is played on is the landmark, so the
        # three venues cannot read as one room under three labels.
        return MINIGAME_LANDMARKS.get(plan.minigame or "", "range_target")
    if plan.interior:
        table = {
            "boss-arena": "relay_terminal",
            "boss-threshold": "echo_gate",
            "cache": "vault_cache",
            "key-decision": "circuit_door_closed",
            "tool-room": "pressure_switch",
            "vault-route": "circuit_door_open",
            "midpoint": "heavy_push_block",
            "aftermath": "beacon_active",
            "entrance": "relay_terminal",
            "junction": "map_table",
            "interior-service": "market_counter",
            "den": "brittle_wall_plug",
        }
        return table.get(plan.purpose, "supply_chest")
    if plan.purpose in ("principal-street", "arrival"):
        return "shop_sign" if plan.shop else "town_sign"
    if plan.layer == "echo":
        return "echo_gate"
    index = _seed("landmark", plan.room_id) % len(plan.kit.landmarks)
    return plan.kit.landmarks[index]


def _place_props(canvas: Canvas, plan: RoomPlan,
                 free_cells: list[tuple[int, int]],
                 anchor_cell: tuple[int, int] | None,
                 anchor_prop: int | None) -> list[dict[str, Any]]:
    rng = _rng("props", plan.room_id)
    props: list[dict[str, Any]] = []
    used: set[tuple[int, int]] = set()

    def emit(cell: tuple[int, int], atlas: int, kind: str,
             footprint: tuple[float, float]) -> None:
        used.add(cell)
        x, y = _foot_anchor(*cell)
        props.append({
            "atlas_index": atlas,
            "position": [x, y],
            "footprint": [footprint[0], footprint[1]],
            "kind": kind,
        })

    candidates = [cell for cell in free_cells if cell not in used]
    if not candidates:
        return props
    # An Echo room keeps its Hearthside twin's landmark: that anchor is the
    # spatial memory the player navigates by once the route has changed.
    landmark = anchor_prop if anchor_prop is not None \
        else PROPS[_landmark_choice(plan)]
    cell = anchor_cell if anchor_cell is not None \
        else _landmark_cell(canvas, plan, candidates)
    emit(cell, landmark, "landmark", (13.0, 7.0))

    # The lock beside a gated doorway is authored before the furniture, so no
    # supporting prop can take the cell the lock has to be read in.
    _gate_markers(canvas, plan, props, used)

    supporting = rng.randint(3, 7)
    if plan.kind == "settlement":
        supporting += 3
    # Every supporting prop is a different entry of this room's vocabulary.
    # Whatever already stands here - the landmark, a gate lock - is struck
    # out of the vocabulary first, so nothing can appear a third time.
    standing = {prop["atlas_index"] for prop in props}
    vocabulary = [name for name in _prop_vocabulary(plan, rng)
                  if PROPS[name] not in standing]
    rng.shuffle(candidates)
    open_cells = set(candidates)
    index = 0
    # At most one arrangement in a room is allowed to state itself twice.
    # More than that and "everything comes in pairs" becomes the new
    # sameness, which is the failure this cap exists to end.
    paired = False
    for cell in candidates:
        if supporting <= 0 or index >= len(vocabulary):
            break
        if not _prop_cell_free(cell, used):
            continue
        name = vocabulary[index]
        index += 1
        kind, footprint = PROP_ROLE[name]
        emit(cell, PROPS[name], kind, footprint)
        supporting -= 1
        if paired or supporting <= 0 or name not in PROP_PAIRED:
            continue
        mate = _mate_cell(cell, open_cells, used)
        if mate is not None:
            emit(mate, PROPS[name], kind, footprint)
            supporting -= 1
            paired = True
    if not plan.interior:
        _animated_props(plan, props, candidates, used, rng)
    _check_repeat_cap(plan, props)
    return props


def _check_repeat_cap(plan: RoomPlan, props: list[dict[str, Any]]) -> None:
    """No prop stands in one room more often than the cap allows."""
    counts: dict[int, int] = {}
    for prop in props:
        atlas = prop["atlas_index"]
        counts[atlas] = counts.get(atlas, 0) + 1
    for atlas in sorted(counts):
        if counts[atlas] > PROP_REPEAT_LIMIT:
            raise ValueError(
                f"{plan.room_id}: prop atlas index {atlas} stands "
                f"{counts[atlas]} times; a room may repeat one prop at most "
                f"{PROP_REPEAT_LIMIT} times, and only as a matched pair")


def _prop_cell_free(cell: tuple[int, int],
                    used: set[tuple[int, int]]) -> bool:
    """A prop needs its cell, and a cell of air before the next one."""
    if cell in used:
        return False
    return not any(abs(cell[0] - other[0]) + abs(cell[1] - other[1]) < 2
                   for other in used)


def _mate_cell(cell: tuple[int, int], open_cells: set[tuple[int, int]],
               used: set[tuple[int, int]]) -> tuple[int, int] | None:
    """Where the second copy of a pairable prop may stand.

    A repeated atlas index only reads as authorship when the two copies are
    obviously one arrangement - two mooring posts on the same quay, the two
    anchors a magline runs between, a rank of two cinder carts.  So a twin
    is placed on the same row or column, one clear cell away, or not at all;
    a scattered second copy is exactly the sameness this cap exists to end.
    """
    row, column = cell
    for mate in ((row, column + 2), (row, column - 2),
                 (row + 2, column), (row - 2, column)):
        if mate in open_cells and _prop_cell_free(mate, used):
            return mate
    return None


def _prop_vocabulary(plan: RoomPlan, rng: random.Random) -> list[str]:
    """The prop names this room may furnish itself from, aptest group first.

    Three groups are shuffled independently and then concatenated in the
    order the room's purpose asks for, so the props a room reaches for first
    are the ones that explain what it is for, and the later groups only come
    out in a room busy enough to need them.  Names are deduplicated across
    groups, which is what caps any one atlas index at a single draw.
    """
    groups: list[tuple[str, ...]]
    if plan.purpose == "venue":
        groups = [MINIGAME_PROPS.get(plan.minigame or "", VENUE_PROPS),
                  VENUE_PROPS, plan.kit.natural]
    elif plan.interior:
        groups = [INTERIOR_PROPS.get(plan.purpose, INTERIOR_PROPS["cache"]),
                  SITE_PROPS.get(plan.site or "", plan.kit.natural),
                  INTERIOR_TAIL]
    elif plan.kind == "settlement" or plan.purpose in (
            "principal-street", "arrival"):
        groups = [SETTLEMENT_PROPS, plan.kit.route, plan.kit.natural]
    else:
        order = SURFACE_GROUP_ORDER.get(plan.purpose,
                                        ("natural", "route", "works"))
        groups = [getattr(plan.kit, name) for name in order]
    ordered: list[str] = []
    seen: set[str] = set()
    for group in groups:
        names = list(group)
        rng.shuffle(names)
        for name in names:
            if name in seen:
                continue
            seen.add(name)
            ordered.append(name)
    return ordered


def _landmark_cell(canvas: Canvas, plan: RoomPlan,
                   candidates: list[tuple[int, int]]) -> tuple[int, int]:
    hub = getattr(plan, "hub", (ROWS // 2, COLUMNS // 2))
    ranked = sorted(
        candidates,
        key=lambda cell: (abs(cell[0] - hub[0]) + abs(cell[1] - hub[1]),
                          cell))
    for cell in ranked:
        neighbours = sum(1 for n in _neighbours(*cell)
                         if _in_bounds(*n) and not canvas.walkable(*n))
        if neighbours >= 1:
            return cell
    return ranked[0]


def _gate_markers(canvas: Canvas, plan: RoomPlan,
                  props: list[dict[str, Any]],
                  used: set[tuple[int, int]]) -> None:
    """A locked exit shows its lock beside the doorway, not on the lane."""
    for exit_data in plan.exits:
        if not (exit_data.get("requires") or exit_data.get("requires_key")):
            continue
        direction = exit_data["direction"]
        if direction == "west":
            cell = (3, 2)
        elif direction == "east":
            cell = (7, COLUMNS - 3)
        elif direction == "north":
            cell = (2, 6)
        else:
            cell = (ROWS - 3, 9)
        if not _in_bounds(*cell) or cell in used:
            continue
        if not canvas.walkable(*cell) or cell in canvas.protect:
            continue
        atlas = PROPS["circuit_door_closed"] if \
            exit_data.get("requires_key") else PROPS["echo_gate"]
        used.add(cell)
        x, y = _foot_anchor(*cell)
        props.append({
            "atlas_index": atlas,
            "position": [x, y],
            "footprint": [0.0, 0.0],
            "kind": "door",
        })


def _animated_props(plan: RoomPlan, props: list[dict[str, Any]],
                    candidates: list[tuple[int, int]],
                    used: set[tuple[int, int]],
                    rng: random.Random) -> None:
    """Animated cells live as props so the baked background stays static."""
    names = ["relay"]
    if plan.kit.barrier == "channel":
        names.append("water")
    if plan.kit.hazard == "ember":
        names.append("flame")
    if plan.region in ("glasswind-mesa", "bellows-engine"):
        names.append("vent")
    count = min(len(names), rng.randint(1, 2))
    for index in range(count):
        for cell in candidates:
            if cell in used:
                continue
            used.add(cell)
            local = S_ANIMATED[names[index]]
            x, y = _foot_anchor(*cell)
            props.append({
                "atlas_index": plan.band * 96 + local,
                "position": [x, y],
                "footprint": [0.0, 0.0],
                "kind": "animated",
            })
            break


def _mark_prop_cells(collision: list[list[str]],
                     props: list[dict[str, Any]],
                     keep_clear: set[tuple[int, int]]) -> None:
    for prop in props:
        half_width, half_height = prop["footprint"]
        if half_width <= 0.0 and half_height <= 0.0:
            continue
        x, y = prop["position"]
        left = int((x - half_width) // TILE)
        right = int((x + half_width) // TILE)
        top = int((y - half_height) // TILE)
        bottom = int((y + half_height) // TILE)
        for row in range(max(0, top), min(ROWS - 1, bottom) + 1):
            for column in range(max(0, left), min(COLUMNS - 1, right) + 1):
                if (row, column) in keep_clear:
                    continue
                if collision[row][column] == ".":
                    collision[row][column] = "o"


def _actor_cells(canvas: Canvas, plan: RoomPlan,
                 blocked: set[tuple[int, int]]) -> list[tuple[int, int]]:
    cells = [cell for cell in canvas.cells()
             if canvas.walkable(*cell) and cell not in blocked
             and 1 <= cell[0] <= ROWS - 2 and 1 <= cell[1] <= COLUMNS - 2]
    return cells


def _place_actors(room: dict, canvas: Canvas, plan: RoomPlan,
                  ctx: WorldContext,
                  blocked: set[tuple[int, int]]) -> list[tuple[int, int]]:
    entries = _entry_cells(plan, ctx)
    field = _distance_field(canvas, entries)
    free = _actor_cells(canvas, plan, blocked)
    used: set[tuple[int, int]] = set()

    def openness(cell: tuple[int, int]) -> int:
        return sum(1 for n in _neighbours(*cell)
                   if _in_bounds(*n) and canvas.walkable(*n))

    def take(order: list[tuple[int, int]]) -> tuple[int, int] | None:
        for cell in order:
            if cell in used:
                continue
            if any(abs(cell[0] - u[0]) + abs(cell[1] - u[1]) < 2
                   for u in used):
                continue
            used.add(cell)
            return cell
        for cell in order:
            if cell not in used:
                used.add(cell)
                return cell
        return None

    hub = getattr(plan, "hub", (ROWS // 2, COLUMNS // 2))

    def from_hub(cell: tuple[int, int]) -> int:
        return abs(cell[0] - hub[0]) + abs(cell[1] - hub[1])

    npc_order = sorted(free, key=lambda c: (from_hub(c), c))
    enemy_order = sorted(free, key=lambda c: (
        -min(field.get(c, 0), 12), -openness(c), c))
    enemy_rank = {cell: index for index, cell in enumerate(enemy_order)}
    # A reward belongs off the route but on floor with a way through it.  A
    # one-cell dead end is the one place it must not go: the pocket is only
    # as wide as Kilix, so it reads as wall from the route and the room gets
    # no benefit from the detour.
    pickup_order = sorted(free, key=lambda c: (
        openness(c) < 2, openness(c), -field.get(c, 0), c))
    vault = getattr(plan, "vault", None)
    if vault is not None:
        pickup_order = [cell for cell in free
                        if abs(cell[0] - vault[0]) <= 1
                        and abs(cell[1] - vault[1]) <= 2] + pickup_order

    # Townsfolk are drawn twice a tile wide, so two of them on diagonal
    # neighbours read as one tangled sprite.  Keep every pair of them at
    # least two cells apart on some axis and three apart by walking.
    placed_npcs: list[tuple[int, int]] = []

    def take_npc() -> tuple[int, int] | None:
        for cell in npc_order:
            if cell in used:
                continue
            if any(abs(cell[0] - u[0]) + abs(cell[1] - u[1]) < 2
                   for u in used):
                continue
            if any(max(abs(cell[0] - n[0]), abs(cell[1] - n[1])) < 2 or
                   abs(cell[0] - n[0]) + abs(cell[1] - n[1]) < 3
                   for n in placed_npcs):
                continue
            used.add(cell)
            return cell
        return take(npc_order)

    for npc in room.get("npcs") or []:
        cell = take_npc()
        if cell:
            placed_npcs.append(cell)
            npc["position"] = list(_cell_centre(*cell))
    pickups = room.get("pickups") or []
    if pickups and plan.room_id == ctx.start_room:
        # The prologue beat is that Kilix recovers his rifle where he lands.
        # A pickup is not solid, so it may share the arrival cell; the entry
        # clearance rules only exclude solid cells, props, NPCs and enemies.
        start_cell = (int(ctx.start_spawn[1]) // TILE,
                      int(ctx.start_spawn[0]) // TILE)
        if canvas.walkable(*start_cell):
            used.add(start_cell)
            pickups[0]["position"] = list(ctx.start_spawn)
            pickups = pickups[1:]
    for pickup in pickups:
        cell = take(pickup_order)
        if cell:
            pickup["position"] = list(_cell_centre(*cell))
    boss_core = getattr(plan, "boss_core", None)

    def boss_anchor_fits(cell: tuple[int, int]) -> bool:
        """A boss needs its whole 3x3 footprint open and reachable.

        The arena has to hold the body, not just the anchor cell, so an
        otherwise attractive spot hard against a wall is not a legal anchor.
        """
        for offset_row in (-1, 0, 1):
            for offset_column in (-1, 0, 1):
                neighbour = (cell[0] + offset_row, cell[1] + offset_column)
                if not _in_bounds(*neighbour):
                    return False
                if not canvas.walkable(*neighbour):
                    return False
                if neighbour not in field:
                    return False
        return True

    # A room's enemies are one encounter, not one hermit per pocket.  The
    # first takes the strongest standoff the room offers; every later one
    # takes the most open floor still going, because a second body has to
    # have room to show its own tell.  Ranking every enemy by standoff alone
    # sent both halves of a pair into the two remotest pockets, where the
    # player meets each of them alone and the ground he actually crosses
    # reads as an empty arena.
    staged: list[tuple[int, int]] = []

    def companion_order() -> list[tuple[int, int]]:
        if not staged:
            return enemy_order
        return sorted(enemy_order,
                      key=lambda c: (-openness(c), enemy_rank[c]))

    for enemy in room.get("enemies") or []:
        if enemy.get("boss"):
            boss_order = [cell for cell in enemy_order
                          if boss_anchor_fits(cell)]
            if boss_core is not None:
                preferred = (min(ROWS - 2, boss_core[0] + 2),
                             min(COLUMNS - 2, boss_core[1] + 1))
                if boss_anchor_fits(preferred):
                    boss_order = [preferred] + [
                        cell for cell in boss_order if cell != preferred]
            # A guardian is drawn about five and a half cells tall above
            # its feet.  Anchored any higher, its head leaves the room and
            # its body sits on the back wall, so prefer a deep anchor.
            boss_order = (
                [cell for cell in boss_order if cell[0] >= BOSS_MIN_ROW] +
                [cell for cell in boss_order if cell[0] < BOSS_MIN_ROW])
            cell = take(boss_order) if boss_order else None
            if cell is None:
                raise ValueError(
                    f"{plan.room_id}: no 3x3 boss footprint fits in the "
                    "arena; widen the composition")
            enemy["position"] = list(_cell_centre(*cell))
            staged.append(cell)
            continue
        cell = take(companion_order())
        if cell:
            enemy["position"] = list(_cell_centre(*cell))
            staged.append(cell)
    return sorted(used)


# ---------------------------------------------------------------------------
# Echo transformation


def _echo_transform(canvas: Canvas, plan: RoomPlan,
                    twin: Canvas) -> tuple[int, int] | None:
    """Rebuild an Echo room from its Hearthside twin's authored layout.

    The spatial memory anchor survives; the route does not.
    """
    rng = _rng("echo", plan.room_id)
    for row, column in canvas.cells():
        canvas.mat[row][column] = twin.mat[row][column]
    canvas.ground_over = dict(twin.ground_over)
    canvas.struct_over = dict(twin.struct_over)
    anchor = _twin_anchor(twin, rng)
    # Deform hard enough that the traversal changes, not just the material:
    # displace two masses, grow one new one, drown a lane, and cut a new one.
    _echo_displace_mass(canvas, rng, anchor)
    _echo_displace_mass(canvas, rng, anchor)
    for cell in _edge_anchors(plan, rng, 2):
        _grow_mass(canvas, plan, cell, rng.randint(6, 11), MAT_BLOCK, rng)
    _echo_flood_lane(canvas, plan, rng, anchor)
    _echo_open_lane(canvas, plan, rng)
    _echo_open_lane(canvas, plan, rng)
    if anchor is not None:
        # Restore the anchor mass last.  The route through the room is meant to
        # change, but the landmark the player remembers has to survive every
        # deformation pass or the Echo room is just a different room.
        openings = {cell for direction in plan.directions
                    for cell in _opening_cells(direction)}
        for cell in _twin_solid_block(twin, anchor):
            if cell in openings or cell in canvas.reserved:
                continue
            canvas.mat[cell[0]][cell[1]] = twin.mat[cell[0]][cell[1]]
            if cell in twin.struct_over:
                canvas.struct_over[cell] = twin.struct_over[cell]
            if cell in twin.ground_over:
                canvas.ground_over[cell] = twin.ground_over[cell]
    return anchor


_ECHO_SOLID = (MAT_BLOCK, MAT_WALL, MAT_MECH)


def _twin_solid_block(twin: Canvas,
                      anchor: tuple[int, int]) -> list[tuple[int, int]]:
    """The solid cells of the twin's 3x3 block around an anchor."""
    return [
        (anchor[0] + offset_row, anchor[1] + offset_column)
        for offset_row in (-1, 0, 1)
        for offset_column in (-1, 0, 1)
        if _in_bounds(anchor[0] + offset_row, anchor[1] + offset_column)
        and twin.mat[anchor[0] + offset_row][
            anchor[1] + offset_column] in _ECHO_SOLID
    ]


def _twin_anchor(twin: Canvas, rng: random.Random) -> tuple[int, int] | None:
    solids = [cell for cell in twin.cells()
              if twin.mat[cell[0]][cell[1]] in _ECHO_SOLID
              and 2 <= cell[0] <= ROWS - 3 and 2 <= cell[1] <= COLUMNS - 3]
    if not solids:
        return None
    # A single stray cell is not a spatial memory: prefer an anchor that sits
    # inside a mass, so the block restored after deformation is recognisable.
    massive = [cell for cell in solids
               if len(_twin_solid_block(twin, cell)) >= 4]
    pool = massive or solids
    return pool[rng.randrange(len(pool))]


def _echo_displace_mass(canvas: Canvas, rng: random.Random,
                        anchor: tuple[int, int] | None) -> None:
    solids = [cell for cell in canvas.cells()
              if canvas.mat[cell[0]][cell[1]] == MAT_BLOCK
              and 1 <= cell[0] <= ROWS - 2 and 1 <= cell[1] <= COLUMNS - 2]
    if not solids:
        return
    seed = solids[rng.randrange(len(solids))]
    group = []
    stack = [seed]
    seen = {seed}
    while stack and len(group) < 14:
        cell = stack.pop()
        if canvas.mat[cell[0]][cell[1]] != MAT_BLOCK:
            continue
        group.append(cell)
        for neighbour in _neighbours(*cell):
            if _in_bounds(*neighbour) and neighbour not in seen:
                seen.add(neighbour)
                stack.append(neighbour)
    shift_row = rng.choice([-3, -2, 2, 3])
    shift_column = rng.choice([-4, -3, 3, 4])
    for cell in group:
        if anchor is not None and cell == anchor:
            continue
        canvas.mat[cell[0]][cell[1]] = MAT_GROUND
    for cell in group:
        target = (_clamp(cell[0] + shift_row, 1, ROWS - 2),
                  _clamp(cell[1] + shift_column, 1, COLUMNS - 2))
        if target in canvas.protect:
            continue
        canvas.mat[target[0]][target[1]] = MAT_BLOCK


def _echo_flood_lane(canvas: Canvas, plan: RoomPlan, rng: random.Random,
                     anchor: tuple[int, int] | None) -> None:
    hazard = plan.hazard_slot()
    row = rng.randint(2, ROWS - 3)
    length = rng.randint(4, 8)
    start = rng.randint(1, max(1, COLUMNS - 1 - length))
    for column in range(start, start + length):
        cell = (row, column)
        if cell in canvas.protect or cell == anchor:
            continue
        if canvas.mat[row][column] not in WALKABLE_MATERIALS:
            continue
        canvas.mat[row][column] = MAT_HAZARD
        canvas.ground_over[cell] = hazard


def _echo_open_lane(canvas: Canvas, plan: RoomPlan,
                    rng: random.Random) -> None:
    row = rng.choice([2, ROWS - 3])
    for column in range(1, COLUMNS - 1):
        cell = (row, column)
        if cell in canvas.protect:
            continue
        if canvas.mat[row][column] in (MAT_BLOCK, MAT_WATER):
            canvas.mat[row][column] = MAT_PATH


# ---------------------------------------------------------------------------
# Room authoring


def _music_scene(plan: RoomPlan, room: dict) -> str:
    if plan.boss:
        return "boss"
    if plan.minigame:
        return "minigame"
    if plan.kind == "lair":
        return "lair"
    if plan.kind == "settlement" or plan.shop or (
            plan.kind == "cave" and room.get("npcs")):
        return "settlement"
    if plan.kind == "cave":
        return "lair"
    if plan.layer == "echo":
        return "echo"
    return "overworld"


def _ambient_scene(plan: RoomPlan) -> str:
    if plan.kind == "lair":
        suffix = "arena" if plan.boss else "hall"
        return f"{plan.site or 'null-hearth'}-{suffix}"
    if plan.kind == "cave":
        return f"{THEME_IDS[plan.band]}-interior"
    if plan.layer == "echo":
        return f"{plan.region}-echo"
    if plan.kind == "settlement" or plan.shop:
        return f"{plan.region}-town"
    return f"{plan.region}-day"


def _build_canvas(room: dict, ctx: WorldContext,
                  plan: RoomPlan) -> Canvas:
    interior = plan.interior
    canvas = Canvas(MAT_WALL if plan.kind == "cave" else
                    (MAT_PATH if interior else MAT_GROUND))
    _close_border(canvas, plan)
    _carve_openings(canvas, plan)
    _route_spine(canvas, plan)
    twin_id = ctx.twin_id(room)
    anchor: tuple[int, int] | None = None
    if twin_id is not None:
        twin_canvas = ctx.canvas_for(twin_id)
        anchor = _echo_transform(canvas, plan, twin_canvas)
        _close_border(canvas, plan)
        _carve_openings(canvas, plan)
        _route_spine(canvas, plan)
    elif plan.boss:
        _compose_boss(canvas, plan)
    elif plan.kind == "lair":
        _lair_figure(canvas, plan)
    elif plan.kind == "cave":
        _compose_cave(canvas, plan)
    elif plan.kind == "settlement" or plan.purpose in (
            "principal-street", "arrival", "venue"):
        _compose_settlement(canvas, plan)
        _compose_wilderness_light(canvas, plan)
    else:
        _compose_wilderness(canvas, plan)
    plan.echo_anchor = anchor  # type: ignore[attr-defined]

    sources = _entry_cells(plan, ctx)
    if plan.room_id == ctx.start_room:
        start = ctx.start_spawn
        cell = (int(start[1]) // TILE, int(start[0]) // TILE)
        canvas.mat[cell[0]][cell[1]] = MAT_PATH
        canvas.protect.add(cell)
        _draw_line(canvas, cell, getattr(plan, "hub", cell), MAT_PATH, 1,
                   True)
    _repair_connectivity(canvas, plan, sources)
    _adjust_density(canvas, plan, sources)
    _break_open_rects(canvas, plan, sources)
    _repair_connectivity(canvas, plan, sources)
    if not plan.interior and plan.kind != "settlement":
        _ensure_obstacle_masses(canvas, plan, sources)
    _repair_connectivity(canvas, plan, sources)
    # Density is settled last so no later pass can push a room out of band.
    _adjust_density(canvas, plan, sources)
    if not plan.interior and plan.kind != "settlement" and \
            _qualifying_masses(canvas) < 2:
        _split_mass(canvas, plan, sources)
        _repair_connectivity(canvas, plan, sources)
    _tidy_paths(canvas, plan)
    _purge_stale_overrides(canvas, plan)
    _scatter_decoration(canvas, plan)
    return canvas


def _purge_stale_overrides(canvas: Canvas, plan: RoomPlan) -> None:
    """Drop authored tile overrides whose cell has since changed material.

    Repair and density passes reopen cells that a figure had claimed.  An
    override left behind would draw, say, a coolant surface under walkable
    collision, and the collision grid must agree with what is drawn.
    """
    interior = plan.interior
    lane_ok = I_FLOOR_SLOTS if interior else (S_ROAD_SLOTS
                                              | S_THRESHOLD_SLOTS)
    ground_ok = {
        MAT_PATH: lane_ok,
        MAT_DOOR: lane_ok,
        MAT_HAZARD: I_HAZARD_SLOTS if interior else S_HAZARD_SLOTS,
    }
    if interior:
        wall_ok = I_SOLID_BUILT_SLOTS
        door_ok = {I_DOOR_OPEN, I_THRESHOLD}
        mech_ok = I_MECH_SLOTS
    else:
        wall_ok = S_SOLID_BUILT_SLOTS
        door_ok = S_THRESHOLD_SLOTS
        mech_ok = {S_BUILDING_WALL}
    struct_ok = {MAT_WALL: wall_ok, MAT_DOOR: door_ok, MAT_MECH: mech_ok}
    for cell in sorted(canvas.ground_over):
        material = canvas.mat[cell[0]][cell[1]]
        if canvas.ground_over[cell] not in ground_ok.get(material, set()):
            del canvas.ground_over[cell]
    for cell in sorted(canvas.struct_over):
        material = canvas.mat[cell[0]][cell[1]]
        if canvas.struct_over[cell] not in struct_ok.get(material, set()):
            del canvas.struct_over[cell]


def _tidy_paths(canvas: Canvas, plan: RoomPlan) -> None:
    """Dissolve stranded single road cells.

    Repair and density passes can leave one path cell adrift in a field.
    Its autotile would be a boundary transition standing in for ordinary
    ground, which the adjacency rules forbid, and it is walkable either
    way, so it simply becomes ground.
    """
    if plan.interior:
        return
    members = {cell for cell in canvas.cells()
               if canvas.mat[cell[0]][cell[1]] in (MAT_PATH, MAT_DOOR)}
    remaining = set(members)
    while remaining:
        seed = sorted(remaining)[0]
        stack = [seed]
        remaining.discard(seed)
        group = [seed]
        leaves = False
        while stack:
            cell = stack.pop()
            for neighbour in _neighbours(*cell):
                if not _in_bounds(*neighbour):
                    if _off_map_is_lane(plan, *neighbour):
                        leaves = True
                    continue
                if neighbour in remaining:
                    remaining.discard(neighbour)
                    group.append(neighbour)
                    stack.append(neighbour)
        if leaves or len(group) > 2:
            continue
        if any(cell in canvas.protect or
               canvas.mat[cell[0]][cell[1]] == MAT_DOOR for cell in group):
            continue
        for cell in group:
            canvas.mat[cell[0]][cell[1]] = MAT_GROUND
            canvas.ground_over.pop(cell, None)


def _interior_masses(canvas: Canvas) -> list[list[tuple[int, int]]]:
    """Solid groups inside the border ring, i.e. the authored obstacles."""
    seen: set[tuple[int, int]] = set()
    groups: list[list[tuple[int, int]]] = []
    for row in range(1, ROWS - 1):
        for column in range(1, COLUMNS - 1):
            cell = (row, column)
            if cell in seen or canvas.walkable(row, column):
                continue
            stack = [cell]
            seen.add(cell)
            group = []
            while stack:
                current = stack.pop()
                group.append(current)
                for neighbour in _neighbours(*current):
                    if not (1 <= neighbour[0] < ROWS - 1 and
                            1 <= neighbour[1] < COLUMNS - 1):
                        continue
                    if neighbour in seen or canvas.walkable(*neighbour):
                        continue
                    seen.add(neighbour)
                    stack.append(neighbour)
            groups.append(group)
    return groups


def _ensure_obstacle_masses(canvas: Canvas, plan: RoomPlan,
                            sources: list[tuple[int, int]]) -> None:
    """Wilderness needs two or more masses reaching the room edges.

    The closed border ring is not itself an obstacle mass, so masses are
    counted inside the ring and must run back out to it.
    """
    rng = _rng("masses", plan.room_id)
    for attempt in range(8):
        groups = [group for group in _interior_masses(canvas)
                  if len(group) >= 4 and any(
                      cell[0] in (1, ROWS - 2) or cell[1] in (1, COLUMNS - 2)
                      for cell in group)]
        if len(groups) >= 2:
            return
        occupied = {cell for group in groups for cell in group}
        anchors = [cell for cell in _edge_anchors(plan, rng, 6)
                   if cell not in occupied
                   and all(abs(cell[0] - other[0]) +
                           abs(cell[1] - other[1]) >= 3
                           for other in occupied)]
        if not anchors:
            if _split_mass(canvas, plan, sources):
                continue
            return
        _grow_mass(canvas, plan, anchors[attempt % len(anchors)],
                   rng.randint(5, 9), MAT_BLOCK, rng)
        _repair_connectivity(canvas, plan, sources)
        if _qualifying_masses(canvas) < 2:
            _split_mass(canvas, plan, sources)


def _qualifying_masses(canvas: Canvas) -> int:
    return sum(1 for group in _interior_masses(canvas)
               if len(group) >= 4 and any(
                   cell[0] in (1, ROWS - 2) or cell[1] in (1, COLUMNS - 2)
                   for cell in group))


def _split_mass(canvas: Canvas, plan: RoomPlan,
                sources: list[tuple[int, int]]) -> bool:
    """Cut one sprawling obstacle in two so the room reads as two masses."""
    opening = MAT_PATH if plan.interior else MAT_GROUND
    groups = _interior_masses(canvas)
    if not groups:
        return False
    group = set(max(groups, key=len))
    cuts: list[list[tuple[int, int]]] = []
    for column in range(1, COLUMNS - 1):
        cuts.append([cell for cell in group if cell[1] == column])
    for row in range(1, ROWS - 1):
        cuts.append([cell for cell in group if cell[0] == row])
    cuts = [cut for cut in cuts
            if cut and not any(cell in canvas.protect or
                               cell in canvas.reserved for cell in cut)]
    cuts.sort(key=lambda cut: (len(cut), sorted(cut)[0]))
    for cut in cuts:
        saved = {cell: canvas.mat[cell[0]][cell[1]] for cell in cut}
        for cell in cut:
            canvas.mat[cell[0]][cell[1]] = opening
        if _qualifying_masses(canvas) >= 2:
            canvas.reserved.update(cut)
            return True
        for cell, value in saved.items():
            canvas.mat[cell[0]][cell[1]] = value
    return False


def _compose_wilderness_light(canvas: Canvas, plan: RoomPlan) -> None:
    """Settlements still need terrain shaping their edges."""
    rng = _rng("townedge", plan.room_id)
    for anchor in _edge_anchors(plan, rng, 2):
        _grow_mass(canvas, plan, anchor, rng.randint(4, 8), MAT_BLOCK, rng)
    _pinch_travel_lane(canvas, plan)


def author_room_layers(room: dict, world: dict) -> dict:
    """Return the authored `layers` block for one room.

    Authoring an Echo room also authors its Hearthside twin, because the
    Echo layout is a deformation of it.  Use `author_all` for the whole
    campaign; this entry point exists for inspecting a single room.
    """
    return _author_with_context(room, WorldContext(world))


def _author_with_context(room: dict, ctx: WorldContext) -> dict:
    canvas = ctx.canvas_for(room["id"])
    plan = ctx.plan_for(room["id"])
    layers = _resolve_layers(canvas, plan)
    blocked = _blocked_for_actors(canvas, plan)
    free = [cell for cell in canvas.cells()
            if canvas.walkable(*cell) and cell not in blocked
            and 1 <= cell[0] <= ROWS - 2 and 1 <= cell[1] <= COLUMNS - 2]
    anchor_cell = None
    anchor_prop = None
    twin_id = ctx.twin_id(room)
    if twin_id is not None:
        twin_layers = ctx.layers_for(twin_id)
        for prop in twin_layers["props"]:
            if prop["kind"] == "landmark":
                anchor_prop = prop["atlas_index"]
                x, y = prop["position"]
                cell = (int(y) // TILE, int(x) // TILE)
                if cell in free:
                    anchor_cell = cell
                break
    props = _place_props(canvas, plan, free, anchor_cell, anchor_prop)
    collision = layers["collision"]
    _mark_prop_cells(collision, props, blocked)
    _demote_blocking_props(collision, props, canvas, plan, ctx, blocked)
    _respect_density(collision, props, plan, blocked)
    occupied = {(row, column) for row in range(ROWS)
                for column in range(COLUMNS)
                if collision[row][column] != "."}
    occupied.update((int(prop["position"][1]) // TILE,
                     int(prop["position"][0]) // TILE) for prop in props)
    _place_actors(room, canvas, plan, ctx, set(blocked) | occupied)
    _clear_overhead_over_objects(layers["decoration_high"], room, plan)

    grids = {
        "ground": _encode_grid(layers["ground"], allow_empty=False),
        "structure": _encode_grid(layers["structure"]),
        "decoration_low": _encode_grid(layers["decoration_low"]),
        "decoration_high": _encode_grid(layers["decoration_high"]),
        "collision": ["".join(row) for row in collision],
    }
    signature = hashlib.sha256(
        "\n".join("".join(grids[name]) for name in (
            "ground", "structure", "decoration_low", "decoration_high",
            "collision")).encode("utf-8")).hexdigest()[:8]
    return {
        "page": plan.page,
        "band": plan.band,
        "ground": grids["ground"],
        "structure": grids["structure"],
        "decoration_low": grids["decoration_low"],
        "decoration_high": grids["decoration_high"],
        "collision": grids["collision"],
        "props": props,
        "entry_safety": _entry_volumes(plan),
        "music_scene": _music_scene(plan, room),
        "ambient_scene": _ambient_scene(plan),
        "signature": signature,
        "duplicate_of": None,
    }


def _demote_blocking_props(collision: list[list[str]],
                           props: list[dict[str, Any]], canvas: Canvas,
                           plan: RoomPlan, ctx: WorldContext,
                           keep_clear: set[tuple[int, int]]) -> None:
    """A prop may decorate a route but never sever it.

    Only the prop that actually severs the route may go.  Sweeping the list
    last-first instead also stripped innocent props standing nowhere near
    the cut, which left whole rooms furnished with nothing solid at all.

    The guilty prop is withdrawn from the room rather than merely losing its
    declared footprint.  The runtime gives every prop instance a collider at
    least as large as Kilix himself, so a prop left standing with a zero
    footprint still blocks the cell it stands on: zeroing hides the cut from
    this proof without opening the route the player has to walk.  The one
    exception is the room's landmark, which is the room's identity and stays
    - it is chosen near the hub against a wall, not on a lane.
    """
    sources = _entry_cells(plan, ctx)

    def withdraw(victim: dict[str, Any]) -> None:
        if victim["kind"] == "landmark":
            victim["footprint"] = [0.0, 0.0]
            return
        for position, prop in enumerate(props):
            if prop is victim:
                del props[position]
                return

    def remark() -> None:
        for row in range(ROWS):
            for column in range(COLUMNS):
                if collision[row][column] == "o":
                    collision[row][column] = "."
        _mark_prop_cells(collision, props, keep_clear)

    def route() -> tuple[int, bool]:
        blocked = {(row, column) for row in range(ROWS)
                   for column in range(COLUMNS)
                   if collision[row][column] == "o"}
        walkables = {cell for cell in canvas.cells()
                     if canvas.walkable(*cell) and cell not in blocked}
        reached = _flood(canvas, sources, blocked)
        return len(reached), reached >= walkables

    for _ in range(len(props) + 1):
        if route()[1]:
            return
        solid = [prop for prop in props
                 if prop["footprint"][0] > 0.0 or prop["footprint"][1] > 0.0]
        if not solid:
            return
        victim = solid[-1]
        victim_reach = -1
        for prop in reversed(solid):
            footprint = prop["footprint"]
            prop["footprint"] = [0.0, 0.0]
            remark()
            reach, whole = route()
            prop["footprint"] = footprint
            remark()
            if whole:
                victim = prop
                break
            if reach > victim_reach:
                victim = prop
                victim_reach = reach
        withdraw(victim)
        remark()


def _respect_density(collision: list[list[str]],
                     props: list[dict[str, Any]], plan: RoomPlan,
                     keep_clear: set[tuple[int, int]]) -> None:
    """Prop bases may not push a room out of its walkable band.

    The prop is withdrawn, not merely flattened, for the same reason as in
    `_demote_blocking_props`: a flattened prop still holds its cell at
    runtime, so the room would not actually regain the floor.
    """
    low = int(plan.low * CELL_COUNT) + 1
    for _ in range(len(props) + 1):
        walkable = sum(row.count(".") for row in collision)
        if walkable >= low:
            return
        solid = [prop for prop in props
                 if prop["footprint"][0] > 0.0 or prop["footprint"][1] > 0.0]
        if not solid:
            return
        victim = solid[-1]
        if victim["kind"] == "landmark":
            victim["footprint"] = [0.0, 0.0]
        else:
            for position, prop in enumerate(props):
                if prop is victim:
                    del props[position]
                    break
        for row in range(ROWS):
            for column in range(COLUMNS):
                if collision[row][column] == "o":
                    collision[row][column] = "."
        _mark_prop_cells(collision, props, keep_clear)


def _encode_grid(grid: list[list[Any]], allow_empty: bool = True
                 ) -> list[str]:
    rows: list[str] = []
    for row in grid:
        chars = []
        for value in row:
            if value is None:
                if not allow_empty:
                    raise ValueError("ground layer must cover every cell")
                chars.append(GRID_EMPTY)
            else:
                chars.append(GRID_ALPHABET[value])
        rows.append("".join(chars))
    return rows


def author_all(world: dict) -> None:
    """Author and attach the `layers` block for every room in `world`."""
    ctx = WorldContext(world)
    order = sorted(
        ctx.rooms,
        key=lambda room: (1 if ctx.twin_id(room) else 0,
                          ctx.order[room["id"]]))
    for room in order:
        room["layers"] = ctx.layers_for(room["id"])
    signatures: dict[str, str] = {}
    for room in ctx.rooms:
        signature = room["layers"]["signature"]
        if signature in signatures:
            raise ValueError(
                f"signature collision: {room['id']} and "
                f"{signatures[signature]}")
        signatures[signature] = room["id"]


# ---------------------------------------------------------------------------
# Standalone entry point


def _ascii_room(room: dict) -> str:
    layers = room["layers"]
    lines = [f"{room['id']}  [{room['kind']}/{room['layer']}] "
             f"page={layers['page']} band={layers['band']} "
             f"sig={layers['signature']}"]
    for index in range(ROWS):
        lines.append(
            f"  {layers['collision'][index]}   "
            f"{layers['structure'][index]}   {layers['ground'][index]}")
    walkable = sum(row.count(".") for row in layers["collision"])
    lines.append(f"  walkable={walkable}/{CELL_COUNT} "
                 f"({walkable * 100.0 / CELL_COUNT:.1f}%) "
                 f"props={len(layers['props'])}")
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("source", nargs="?", default="content/world.json")
    parser.add_argument("output", nargs="?", default=None)
    parser.add_argument("--dump", default=None,
                        help="write an ASCII art dump of sample rooms")
    args = parser.parse_args()
    source = Path(args.source)
    world = json.loads(source.read_text(encoding="utf-8"))
    author_all(world)
    if args.output:
        rendered = json.dumps(world, indent=2, ensure_ascii=True) + "\n"
        Path(args.output).write_text(rendered, encoding="utf-8")
    if args.dump:
        samples = _dump_samples(world)
        Path(args.dump).write_text(
            "\n\n".join(_ascii_room(room) for room in samples),
            encoding="utf-8")
    print(f"authored {len(world['rooms'])} room layer blocks")
    return 0


def _dump_samples(world: dict) -> list[dict]:
    by_id = {room["id"]: room for room in world["rooms"]}
    wanted = ["embercross-aqueduct", "mosswire-square", "blackfrost-den",
              "cold-spark-relay-hall", "rootglass-foundry-boss",
              "echo-beacon-terrace", "beacon-terrace", "skiff-ridge",
              "charcoal-orchard", "kilnward-road", "coilport-quay",
              "parallax-station", "null-sovereign-chamber",
              "tidecoil-pumpworks-keyworks", "aurora-array-tool-vault",
              "cinderrail-outpost", "reedwire-bank", "lowwater-crossing"]
    return [by_id[name] for name in wanted if name in by_id]


if __name__ == "__main__":
    raise SystemExit(main())
