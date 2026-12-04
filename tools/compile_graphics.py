#!/usr/bin/env python3
"""Compile Legend of Kilix image-generation masters into runtime PNG assets.

The source images under ``assets/graphics/source`` and the ``*-master.png``
files are intentionally retained at generation resolution.  This compiler
normalizes them to the dimensions promised by the game scope, assembles the
player animation atlas, emits atlas metadata, and records checksums.
"""

from __future__ import annotations

import argparse
import functools
import hashlib
import json
import math
import random
import shutil
import struct
from pathlib import Path
from typing import Any, Iterable, NamedTuple

import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageOps

import scanner_safe


ROOT = Path(__file__).resolve().parents[1]
GRAPHICS = ROOT / "assets" / "graphics"
SOURCE = GRAPHICS / "source"

PLAYER_CELL = 64
PLAYER_COLS = 16
PLAYER_ROWS = 8
DIRECTIONS = ("down", "left", "right", "up")
# The generated source sheet's profile columns face right then left.  Runtime
# direction order is the scope's down, left, right, up contract.
SOURCE_DIRECTION_COLUMN = {"down": 0, "left": 2, "right": 1, "up": 3}

NPC_NAMES = (
    "ember_badger_blacksmith", "moth_beacon_keeper", "hare_courier",
    "pangolin_shopkeeper", "copper_otter_mechanic",
    "salamander_circuit_weaver", "goat_observatory_scholar",
    "crow_transit_conductor", "mosswire_herbalist",
    "tortoise_cartographer", "caravan_cook", "ember_range_operator",
    "vole_child", "frostline_warden", "service_clerk_robot",
    "lynx_echo_researcher",
)

ENEMY_NAMES = (
    "ash_hopper", "soot_sprig", "relay_wisp", "copperjaw_crab",
    "pump_leech", "current_skater", "glasswing_kite", "shard_roller",
    "bellows_bat", "rail_tick", "kiln_hound", "cinder_carriage",
    "frost_siphon", "aurora_moth", "blackfrost_ram", "echo_husk",
    "null_eye", "signal_mimic", "briar_bulwark_elite",
    "delta_coilguard_elite", "mesa_prismback_elite",
    "furnace_marshal_elite", "crown_howler_elite",
    "null_rewriter_elite",
)

BOSS_NAMES = (
    "rootglass_hart", "tidecoil_leviathan", "bellows_colossus",
    "furnace_choir", "aurora_crown_roc", "null_hearth_sovereign",
)

ITEM_NAMES = (
    "salvaged_rifle", "beam_emitter", "focusing_coil_1",
    "focusing_coil_2", "emberguard_plate_1", "emberguard_plate_2",
    "charge_capacitor", "echo_stabilizer", "currentproof_furweave",
    "tuner_whistle", "field_canister_empty", "field_canister_healing",
    "field_canister_coolant", "field_canister_utility_mote", "phase_dial",
    "return_ping", "echo_scanner", "cinder_charges", "forge_paws",
    "magline", "hearth_prism", "arcstep_soles", "scanner_upgrade",
    "heavy_push_upgrade", "circuit_key", "vault_seal", "site_schematic",
    "pulse_locator", "relay_sigil_leaf", "relay_sigil_wave",
    "relay_sigil_peak", "beacon_cores_pair", "hearth_core",
    "core_fragment", "spark_currency", "charge_cell_small",
    "charge_cell_large", "capacitor_shard", "charge_pouch", "beacon_core",
    "health_ember", "charge_pickup", "cinder_stock", "map_pin",
    "vault_cache", "bronze_medal", "silver_medal", "gold_medal",
)

VFX_NAMES = (
    "laser_bolt", "laser_long", "muzzle_flash", "wall_impact",
    "enemy_impact", "rifle_butt_anticipation", "rifle_butt_contact",
    "hit_stop_flash", "single_ember", "ember_spray", "tail_flame_a",
    "tail_flame_b", "campfire", "heat_shimmer", "ignition_burst",
    "healing_swirl", "scan_ring", "scan_cone", "revealed_rune",
    "terminal_pulse", "linked_node_beam", "overload_sparks",
    "circuit_success", "static_error", "cinder_blast_small",
    "cinder_blast_large", "brittle_debris", "forge_ground_shock",
    "heavy_push_dust", "magline_hook", "magline_segment", "pull_impact",
    "prism_light_fan", "frost_melt_steam", "arcstep_dash",
    "arcstep_landing", "current_cut_wake", "echo_entry", "echo_exit",
    "phase_ripple", "damage_burst", "shield_ring", "invulnerability_sparks",
    "soot_motes", "blackfrost_crystals", "aurora_ribbon",
    "boss_core_pulse", "defeat_embers",
)

PROP_NAMES = (
    "supply_chest", "vault_cache", "circuit_door_closed",
    "circuit_door_open", "brittle_wall_plug", "heavy_push_block",
    "beacon_active", "beacon_inactive", "echo_gate", "magline_anchor",
    "pressure_switch", "relay_terminal", "town_sign", "shop_sign",
    "market_counter", "forge_anvil", "workshop_bench", "map_table",
    "ember_tree", "sootbloom_mushrooms", "glass_thicket_shrub",
    "canal_bollard", "mesa_wind_vane", "rail_signal_mast",
    "frost_antenna_ruin", "blackfrost_cluster", "ceramic_pump",
    "kiln_furnace", "rail_cart", "transit_platform", "range_target",
    "occluder_plate", "relay_ember_pedestal", "timed_heat_vent",
    "circuit_console", "medal_cabinet",
)

CIRCUIT_NAMES = (
    "straight_cyan", "elbow_cyan", "tee_cyan", "cross_cyan",
    "source_node", "destination_node", "splitter_diode", "bridge_crossing",
    "straight_hot", "elbow_hot", "tee_hot", "blocked_broken",
    "bonus_node", "heat_sink", "rotatable_switch", "empty_plate",
)

PORTRAIT_NAMES = (
    "kilix_attentive", "kilix_determined", "ember_badger_blacksmith",
    "moth_beacon_keeper", "hare_courier", "pangolin_shopkeeper",
    "copper_otter_mechanic", "salamander_circuit_weaver",
    "goat_observatory_scholar", "crow_transit_conductor",
    "tortoise_cartographer", "lynx_echo_researcher",
)

CINEMATIC_SCENES = (
    {
        "id": "opening-crash",
        "file": "01-opening-crash",
        "trigger_text_id": "intro.crash.01",
        "story_beat": (
            "The Beacon March kept six regions warm. One night, the central "
            "beacon answered a command nobody gave. Its fire went blue."
        ),
    },
    {
        "id": "cold-spark-vision",
        "file": "02-cold-spark-vision",
        "trigger_text_id": "coldspark.signal.01",
        "story_beat": (
            "HOLD STILL. I CAN SAVE IT. The copied voice has seams, and "
            "Venn's unfinished warning points below the network."
        ),
    },
    {
        "id": "sootbloom-restored",
        "file": "03-sootbloom-restored",
        "trigger_text_id": "boss.rootglass.defeat.01",
        "story_beat": (
            "The last glass antler breaks. New roots bend around the pieces "
            "instead of copying them."
        ),
    },
    {
        "id": "copperwash-restored",
        "file": "04-copperwash-restored",
        "trigger_text_id": "boss.tidecoil.defeat.01",
        "story_beat": (
            "The Leviathan loosens. Two gates open at once, and the Delta "
            "remembers how to turn."
        ),
    },
    {
        "id": "glasswind-restored",
        "file": "05-glasswind-restored",
        "trigger_text_id": "boss.bellows.defeat.01",
        "story_beat": (
            "One great weight drops. Wind pours through unequal chambers, "
            "and the Colossus kneels into a sheltering wall."
        ),
    },
    {
        "id": "venn-rescue",
        "file": "06-venn-rescue",
        "trigger_text_id": "parallax.venn.01",
        "story_beat": (
            "If you are another accurate copy, please make one deliberate "
            "mistake. Kilix finds Venn alive in a fragile warm refuge."
        ),
    },
    {
        "id": "cinderrail-restored",
        "file": "07-cinderrail-restored",
        "trigger_text_id": "boss.choir.defeat.01",
        "story_beat": (
            "Six kiln mouths cough, argue over pitch, and relight in a "
            "crooked chord."
        ),
    },
    {
        "id": "frostline-restored",
        "file": "08-frostline-restored",
        "trigger_text_id": "boss.roc.defeat.01",
        "story_beat": (
            "The Roc misses its commanded turn. The aurora unfolds into a "
            "road no instrument predicted."
        ),
    },
    {
        "id": "null-hearth-confrontation",
        "file": "09-null-hearth-confrontation",
        "trigger_text_id": "boss.sovereign.title",
        "story_beat": (
            "I HAVE PRESERVED EVERY ROAD THAT CANNOT CHANGE. Kilix answers: "
            "Then you preserved no roads."
        ),
    },
    {
        "id": "common-hearth-ignition",
        "file": "10-common-hearth-ignition",
        "trigger_text_id": "ending.kilix.01",
        "story_beat": (
            "NO SOLE KEEPER. COMMON HEARTH. Warmth crosses the Beacon March "
            "without making any two flames the same."
        ),
    },
    {
        "id": "epilogue-departure",
        "file": "11-epilogue-departure",
        "trigger_text_id": "epilogue.rook.01",
        "story_beat": (
            "A legend is just a route somebody kept warm. The repaired skiff "
            "departs while the Common Roads remain open."
        ),
    },
)

TILE_PAGE_IDS = ("hearthside-overworld", "echo-overworld", "interiors-lairs")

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

# Construction-kit geometry.  Cells are authored on a 16x16 base canvas and
# expanded exactly 2x with nearest-neighbour sampling; nothing else is allowed
# to touch gameplay tile art.
BASE_TILE = 16
LOGICAL_TILE = 32
ART_SCALE = LOGICAL_TILE // BASE_TILE
TILE_PAGE_COLUMNS = 32
TILE_PAGE_ROWS = 18
TILE_PAGE_CELLS = TILE_PAGE_COLUMNS * TILE_PAGE_ROWS
SURFACE_SLOTS = 96
INTERIOR_SLOTS = 64
TILE_PAGE_WIDTH = TILE_PAGE_COLUMNS * LOGICAL_TILE
TILE_PAGE_HEIGHT = TILE_PAGE_ROWS * LOGICAL_TILE

# Every family that has to tile with itself meets its neighbour on one of
# these base-pixel coordinates and nowhere else.  A path area changes material
# at TRANSITION_INSET; a path lane spans PATH_LOW..PATH_HIGH-1, which is the
# same coordinate measured from both edges, so an area edge and a lane edge
# line up exactly.  Blocking terrain and interior walls retract their
# silhouette by MASS_INSET / WALL_INSET on every side that faces open space.
TRANSITION_INSET = 4
PATH_LOW = TRANSITION_INSET
PATH_HIGH = BASE_TILE - TRANSITION_INSET
MASS_INSET = 3
WALL_INSET = 2
MASS_FACE_DEPTH = 3

# The single authored slot table.  Sub-slot meanings inside a family were left
# open by the parity contract; they are fixed here, published through
# assets/graphics/tilesets/kit-layout.json, and asserted by
# tools/author_rooms.py at build time so the two sides cannot drift apart.
SURFACE_SLOT_NAMES = (
    # 0-7 ground variants (walkable, opaque)
    "ground_base", "ground_drift_light", "ground_drift_dark",
    "ground_seam", "ground_grain_fine", "ground_grain_dense",
    "ground_worn_patch", "ground_accent",
    # 8-19 roads and floors.  8-11 and 12-15 are interchangeable full-cell
    # fills; the shaped road pieces live in the transition family.
    "road_fill_a", "road_fill_b", "road_fill_c", "road_fill_d",
    "plaza_fill_a", "plaza_fill_b", "plaza_fill_c", "plaza_fill_d",
    "bridge_h", "bridge_v", "stair", "threshold",
    # 20-35 blocking terrain: a complete autotile set plus three discretes.
    "mass_fill",
    "mass_face_n", "mass_face_s", "mass_face_w", "mass_face_e",
    "mass_outer_nw", "mass_outer_ne", "mass_outer_sw", "mass_outer_se",
    "mass_inner_nw", "mass_inner_ne", "mass_inner_sw", "mass_inner_se",
    "mass_solitary", "mass_ridge_h", "mass_ridge_v",
    # 36-47 structures; 44-47 are the walkable thresholds.
    "building_wall", "roof_field", "roof_edge_w", "roof_edge_e",
    "fence_h", "fence_v", "rail_h", "rail_v",
    "door_open", "doorway", "gate_open", "porch_step",
    # 48-71 ground/path transitions (order frozen by the contract)
    "edge_n", "edge_s", "edge_w", "edge_e",
    "outer_nw", "outer_ne", "outer_sw", "outer_se",
    "inner_nw", "inner_ne", "inner_sw", "inner_se",
    "end_n", "end_s", "end_w", "end_e",
    "junction_t_n", "junction_t_s", "junction_t_w", "junction_t_e",
    "junction_x", "straight_h", "straight_v", "special_boundary",
    # 72-79 water, pit and hazard surfaces
    "water_fill", "water_edge", "pit_fill", "pit_edge",
    "hazard_current", "hazard_coolant", "hazard_ember", "hazard_ice",
    # 80-87 decoration overlays (transparent)
    "decor_grass", "decor_debris", "decor_crack", "decor_canopy",
    "decor_sign_mount", "decor_scuff", "decor_pebbles", "decor_overhead",
    # 88-95 animated cells, placed as props; 92-95 are the solid ones.
    "anim_water", "anim_flame", "anim_relay", "anim_vent",
    "anim_brazier", "anim_machinery", "anim_beacon", "anim_signature",
)

INTERIOR_SLOT_NAMES = (
    "floor_base", "floor_worn", "floor_seam", "floor_stain",
    "lane_base", "lane_worn", "lane_seam", "lane_grit",
    # 8-23 is the wall autotile.  It is the same 16-piece set as blocking
    # terrain, because a wall mass needs an interior piece: the contract's
    # eight edge/face slots left no way to draw the middle of a thick wall,
    # so every filled cell had to borrow an edge and stamped a lip across the
    # inside of the mass.
    "wall_fill",
    "wall_face_n", "wall_face_s", "wall_face_w", "wall_face_e",
    "wall_outer_nw", "wall_outer_ne", "wall_outer_sw", "wall_outer_se",
    "wall_inner_nw", "wall_inner_ne", "wall_inner_sw", "wall_inner_se",
    "wall_pillar", "wall_ridge_h", "wall_ridge_v",
    "door_open", "door_locked", "door_sealed", "door_shuttered",
    "door_broken", "door_threshold",
    "hazard_pit", "hazard_coolant", "hazard_rail", "hazard_current",
    "hazard_vent", "hazard_ice", "hazard_signal", "hazard_spike",
    "mech_switch", "mech_plate", "mech_relay", "mech_lever",
    "mech_terminal", "mech_lift", "mech_valve", "mech_brazier",
    "decor_crate", "decor_barrel", "decor_shelf", "decor_pipe",
    "decor_stain", "decor_banner", "decor_cable", "decor_sign",
    "over_beam", "over_arch", "over_canopy", "over_duct",
    "over_smoke", "over_rim",
    "signature_a", "signature_b", "signature_c", "signature_d",
)

if len(SURFACE_SLOT_NAMES) != SURFACE_SLOTS:
    raise AssertionError("surface slot table does not cover 96 slots")
if len(INTERIOR_SLOT_NAMES) != INTERIOR_SLOTS:
    raise AssertionError("interior slot table does not cover 64 slots")
if len(set(SURFACE_SLOT_NAMES)) != SURFACE_SLOTS:
    raise AssertionError("surface slot names are not unique")
if len(set(INTERIOR_SLOT_NAMES)) != INTERIOR_SLOTS:
    raise AssertionError("interior slot names are not unique")


def _autotile(
    names: tuple[str, ...], pairs: tuple[tuple[str, str], ...]
) -> dict[str, int]:
    return {key: names.index(name) for key, name in pairs}


def _mass_pairs(prefix: str) -> tuple[tuple[str, str], ...]:
    """The 16 keys of a continuous-material autotile, in one place."""
    pairs = [("fill", f"{prefix}_fill")]
    for side in ("n", "s", "w", "e"):
        pairs.append((
            "face_" + {"n": "north", "s": "south", "w": "west",
                       "e": "east"}[side],
            f"{prefix}_face_{side}",
        ))
    for kind in ("outer", "inner"):
        for corner in ("nw", "ne", "sw", "se"):
            pairs.append((f"{kind}_{corner.upper()}",
                          f"{prefix}_{kind}_{corner}"))
    pairs.append(("solitary", f"{prefix}_solitary"
                  if prefix == "mass" else f"{prefix}_pillar"))
    pairs.append(("ridge_H", f"{prefix}_ridge_h"))
    pairs.append(("ridge_V", f"{prefix}_ridge_v"))
    return tuple(pairs)


# The three autotile families, keyed by the neighbourhood classification the
# room author computes.  This is the part of the table that has to agree cell
# for cell, so it is published verbatim in kit-layout.json and asserted by
# tools/author_rooms.py rather than restated there.
AUTOTILE_KEYS = {
    "surface_mass": _autotile(SURFACE_SLOT_NAMES, _mass_pairs("mass")),
    "surface_path": _autotile(SURFACE_SLOT_NAMES, (
        ("edge_north", "edge_n"), ("edge_south", "edge_s"),
        ("edge_west", "edge_w"), ("edge_east", "edge_e"),
        ("outer_NW", "outer_nw"), ("outer_NE", "outer_ne"),
        ("outer_SW", "outer_sw"), ("outer_SE", "outer_se"),
        ("inner_NW", "inner_nw"), ("inner_NE", "inner_ne"),
        ("inner_SW", "inner_sw"), ("inner_SE", "inner_se"),
        ("end_north", "end_n"), ("end_south", "end_s"),
        ("end_west", "end_w"), ("end_east", "end_e"),
        ("tee_north", "junction_t_n"), ("tee_south", "junction_t_s"),
        ("tee_west", "junction_t_w"), ("tee_east", "junction_t_e"),
        ("junction", "junction_x"),
        ("straight_H", "straight_h"), ("straight_V", "straight_v"),
        ("boundary", "special_boundary"),
    )),
    "interior_wall": _autotile(INTERIOR_SLOT_NAMES, _mass_pairs("wall")),
}

# Key -> which sides of the cell face the other material, shared by both
# autotile families so the two can never diverge in geometry.
AUTOTILE_OPEN_SIDES: dict[str, tuple[str, ...]] = {
    "fill": (),
    "face_north": ("north",), "face_south": ("south",),
    "face_west": ("west",), "face_east": ("east",),
    "outer_NW": ("north", "west"), "outer_NE": ("north", "east"),
    "outer_SW": ("south", "west"), "outer_SE": ("south", "east"),
    "ridge_H": ("north", "south"), "ridge_V": ("west", "east"),
    "solitary": ("north", "south", "west", "east"),
}
AUTOTILE_CORNERS = {
    "inner_NW": "nw", "inner_NE": "ne", "inner_SW": "sw", "inner_SE": "se",
}
AUTOTILE_SLOT_KEYS = {
    family: {slot: key for key, slot in table.items()}
    for family, table in AUTOTILE_KEYS.items()
}
for _family, _table in AUTOTILE_KEYS.items():
    if _family == "surface_path":
        continue
    if set(_table) != set(AUTOTILE_OPEN_SIDES) | set(AUTOTILE_CORNERS):
        raise AssertionError(f"{_family} does not cover the autotile keys")


class RegionStyle(NamedTuple):
    """Shape vocabulary for one surface band.

    Every axis selects a different silhouette or texture construction, so two
    bands stay distinguishable after the colour is discarded.  ``broken`` is
    the Echo modifier: masses lose material, structures expose their frame and
    surfaces fault, which is what keeps Echo from being a palette swap.
    """

    grain: str
    mass_shape: str
    mass_fill: str
    structure: str
    road_edge: str
    hazard: str
    signature: str
    broken: bool


HEARTHSIDE_STYLES = (
    # Embercross Basin: olive meadow, cream masonry, clay roads, relay stones.
    RegionStyle("tuft", "canopy", "leaf", "masonry", "kerb", "vent",
                "pillar", False),
    # Sootbloom Canopy: moss shelves, sootcap groves, root boardwalks.
    RegionStyle("fleck", "cap", "spore", "timber", "plank", "spore",
                "arch", False),
    # Copperwash Delta: silt banks, pump drums, plank docks, bollards.
    RegionStyle("ripple", "drum", "plate", "plate", "board", "current",
                "bollard", False),
    # Glasswind Mesa: mineral terraces, shard gardens, dust tracks, vanes.
    RegionStyle("stria", "shard", "facet", "block", "rut", "gust",
                "vane", False),
    # Cinderrail Barrens: charcoal gravel, kiln stacks, rail beds, masts.
    RegionStyle("grit", "stack", "brick", "brick", "rail", "ember",
                "mast", False),
    # Frostline Crown: snow grain, drifts, insulated panels, aurora pylons.
    RegionStyle("grain", "mound", "crust", "panel", "packed", "ice",
                "pylon", False),
)

ECHO_STYLES = (
    # Ash ground, unlit chimney shells, displaced walls, signal trenches.
    RegionStyle("grit", "stack", "brick", "block", "rut", "current",
                "mast", True),
    # Brittle glass thickets grown over exposed root frames and void lanes.
    RegionStyle("stria", "shard", "facet", "panel", "board", "void",
                "arch", True),
    # Drained basins, stripped machinery, exposed channel floors, conduits.
    RegionStyle("grain", "mound", "crust", "riveted", "packed", "void",
                "bollard", True),
    # Floating fragments, broken lift alignments, violet pressure lanes.
    RegionStyle("fleck", "shard", "crust", "frame", "plank", "gust",
                "vane", True),
    # Hollow furnace shells, dead rails, duplicated signal pillars.
    RegionStyle("ripple", "stack", "plate", "riveted", "rut", "current",
                "pillar", True),
    # Black frost, pale signal snow, inverted antenna fields, current cuts.
    RegionStyle("tuft", "cap", "facet", "frame", "plank", "ice",
                "pylon", True),
)


class ThemeStyle(NamedTuple):
    """Shape vocabulary and palette source for one interior band."""

    region: int
    floor: str
    wall: str
    tint: tuple[int, int, int]
    signatures: tuple[str, str, str, str]


INTERIOR_STYLES = (
    ThemeStyle(0, "board", "masonry", (214, 168, 106),
               ("console", "arch", "frame", "chime")),
    ThemeStyle(4, "packed", "rock", (126, 150, 118),
               ("spire", "basin", "channel", "vault")),
    ThemeStyle(0, "slab", "braced", (120, 194, 214),
               ("channel", "frame", "core", "console")),
    ThemeStyle(1, "loam", "glass", (170, 210, 118),
               ("spire", "arch", "frame", "core")),
    ThemeStyle(2, "grate", "riveted", (96, 190, 186),
               ("drum", "grate", "basin", "console")),
    ThemeStyle(3, "panel", "leather", (214, 156, 132),
               ("drum", "vault", "frame", "grate")),
    ThemeStyle(4, "tile", "brick", (238, 138, 66),
               ("arch", "column", "chime", "basin")),
    ThemeStyle(5, "poured", "frame", (168, 142, 232),
               ("core", "column", "spire", "frame")),
    ThemeStyle(5, "void", "null", (198, 222, 240),
               ("core", "vault", "arch", "column")),
)

if len(INTERIOR_STYLES) != len(THEME_IDS):
    raise AssertionError("interior style table does not cover 9 themes")

# Slot family and collision class per the parity contract.  Each entry is
# (first_slot, last_slot, family, collision_class); the kit layout index below
# publishes it so the room author and the world compiler bind to one table.
SURFACE_SLOT_BANDS = (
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

INTERIOR_SLOT_BANDS = (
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

RUNTIME_BUNDLE_SPECS = (
    ("player", GRAPHICS / "atlases" / "player.png"),
    (
        "hearthside-overworld",
        GRAPHICS / "tilesets" / "hearthside-overworld.png",
    ),
    ("world-props", GRAPHICS / "atlases" / "world-props.png"),
    ("npcs", GRAPHICS / "atlases" / "npcs.png"),
    ("enemies", GRAPHICS / "atlases" / "enemies.png"),
    ("items", GRAPHICS / "atlases" / "items.png"),
    ("vfx", GRAPHICS / "effects" / "vfx.png"),
)


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def ensure_parent(path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)


def save_png(image: Image.Image, path: Path) -> None:
    ensure_parent(path)
    image.save(path, format="PNG", compress_level=7)
    scanner_safe.scrub_file(path)


def grid_cell(
    image: Image.Image,
    columns: int,
    rows: int,
    column: int,
    row: int,
    inset: int = 0,
) -> Image.Image:
    left = round(column * image.width / columns) + inset
    right = round((column + 1) * image.width / columns) - inset
    top = round(row * image.height / rows) + inset
    bottom = round((row + 1) * image.height / rows) - inset
    if right <= left or bottom <= top:
        raise ValueError("grid inset consumed a source cell")
    return image.crop((left, top, right, bottom))


def remove_magenta_fringe(image: Image.Image, passes: int = 2) -> Image.Image:
    """Remove only key-colored pixels touching transparent background."""
    rgba = np.asarray(image.convert("RGBA"), dtype=np.uint8).copy()
    for _ in range(passes):
        visible = rgba[..., 3] != 0
        transparent = ~visible
        adjacent = np.zeros(transparent.shape, dtype=bool)
        adjacent[1:, :] |= transparent[:-1, :]
        adjacent[:-1, :] |= transparent[1:, :]
        adjacent[:, 1:] |= transparent[:, :-1]
        adjacent[:, :-1] |= transparent[:, 1:]
        rgb16 = rgba[..., :3].astype(np.int16)
        red, green, blue = rgb16[..., 0], rgb16[..., 1], rgb16[..., 2]
        key_like = (
            (red > 110)
            & (blue > 110)
            & (np.minimum(red, blue) > green + 28)
        )
        rgba[visible & adjacent & key_like, 3] = 0
    rgba[rgba[..., 3] == 0, :3] = 0
    return Image.fromarray(rgba, "RGBA")


def harden_alpha(image: Image.Image, threshold: int = 112) -> Image.Image:
    rgba = image.convert("RGBA")
    alpha = rgba.getchannel("A").point(
        lambda value: 255 if value >= threshold else 0
    )
    rgba.putalpha(alpha)
    array = np.asarray(rgba, dtype=np.uint8).copy()
    array[array[..., 3] == 0, :3] = 0
    return Image.fromarray(array, "RGBA")


def trim_alpha(image: Image.Image) -> Image.Image:
    rgba = remove_magenta_fringe(image)
    box = rgba.getchannel("A").getbbox()
    if box is None:
        raise ValueError("source cell contains no visible pixels")
    return rgba.crop(box)


def fit_sprite(
    image: Image.Image,
    cell_width: int,
    cell_height: int,
    *,
    margin: int = 2,
    bottom_margin: int = 3,
    center_vertical: bool = False,
    y_offset: int = 0,
) -> Image.Image:
    sprite = trim_alpha(image)
    max_width = max(1, cell_width - margin * 2)
    max_height = max(1, cell_height - margin - bottom_margin)
    scale = min(max_width / sprite.width, max_height / sprite.height)
    width = max(1, round(sprite.width * scale))
    height = max(1, round(sprite.height * scale))
    sprite = harden_alpha(
        sprite.resize((width, height), Image.Resampling.LANCZOS)
    )
    output = Image.new("RGBA", (cell_width, cell_height), (0, 0, 0, 0))
    x = (cell_width - width) // 2
    if center_vertical:
        y = (cell_height - height) // 2 + y_offset
    else:
        y = cell_height - bottom_margin - height + y_offset
    y = max(0, min(cell_height - height, y))
    output.alpha_composite(sprite, (x, y))
    return output


def compile_player() -> dict[str, Any]:
    model = Image.open(GRAPHICS / "models" / "kilix-model-sheet.png").convert(
        "RGBA"
    )
    actions = Image.open(SOURCE / "characters" / "kilix-actions.png").convert(
        "RGBA"
    )
    defeat = Image.open(
        SOURCE / "characters" / "kilix-combat-defeat.png"
    ).convert("RGBA")

    atlas = Image.new(
        "RGBA",
        (PLAYER_COLS * PLAYER_CELL, PLAYER_ROWS * PLAYER_CELL),
        (0, 0, 0, 0),
    )
    stride = Image.open(SOURCE / "characters/kilix-stride.png").convert("RGBA")
    clips: dict[str, Any] = {}
    durations = {
        "idle": (180, 180, 180, 180),
        "walk": (80,) * 8,
        "rifle_butt": (70, 70, 55, 55, 80, 110),
        "rifle_fire": (50, 45, 45, 65, 80, 100),
        "hurt": (90, 110),
        "item_raise": (160, 160),
        "death": (240, 520),
        "spare": (180, 180),
    }

    for direction_index, direction in enumerate(DIRECTIONS):
        source_column = SOURCE_DIRECTION_COLUMN[direction]
        idle = grid_cell(model, 4, 1, source_column, 0)
        walk_a = grid_cell(stride, 4, 2, source_column, 0)
        passing = grid_cell(stride, 4, 2, source_column, 1)
        walk_b = grid_cell(actions, 4, 6, source_column, 1)
        butt_anticipation = grid_cell(actions, 4, 6, source_column, 2)
        rifle_fire = grid_cell(actions, 4, 6, source_column, 3)
        hurt = grid_cell(actions, 4, 6, source_column, 4)
        item_raise = grid_cell(actions, 4, 6, source_column, 5)
        butt_contact = grid_cell(defeat, 4, 3, source_column, 0)
        fall = grid_cell(defeat, 4, 3, source_column, 1)
        ember = grid_cell(defeat, 4, 3, source_column, 2)

        sequence: list[tuple[str, Image.Image, int]] = []
        sequence.extend(("idle", idle, offset) for offset in (0, -1, -1, 0))
        sequence.extend(
            ("walk", pose, offset)
            for pose, offset in (
                (walk_a, 0), (passing, -1), (walk_b, 0), (walk_b, -1),
                (walk_a, 0), (walk_a, -1), (walk_b, 0), (walk_b, -1),
            )
        )
        sequence.extend(
            ("rifle_butt", pose, offset)
            for pose, offset in (
                (butt_anticipation, 0), (butt_anticipation, -1),
                (butt_contact, 0), (butt_contact, -1),
                (butt_contact, 0), (idle, 0),
            )
        )
        sequence.extend(
            ("rifle_fire", pose, offset)
            for pose, offset in (
                (idle, 0), (rifle_fire, 0), (rifle_fire, -1),
                (rifle_fire, 0), (rifle_fire, 1), (idle, 0),
            )
        )
        sequence.extend(("hurt", hurt, offset) for offset in (0, -1))
        sequence.extend(
            ("item_raise", item_raise, offset) for offset in (0, -1)
        )
        sequence.extend(("death", pose, 0) for pose in (fall, ember))
        sequence.extend(("spare", idle, 0) for _ in range(2))
        if len(sequence) != 32:
            raise AssertionError(f"{direction}: expected 32 frames")

        direction_clips: dict[str, list[dict[str, int]]] = {
            name: [] for name in durations
        }
        duration_offsets = {name: 0 for name in durations}
        for local_index, (clip_name, source_image, y_offset) in enumerate(sequence):
            global_row = direction_index * 2 + local_index // PLAYER_COLS
            column = local_index % PLAYER_COLS
            frame = fit_sprite(
                source_image,
                PLAYER_CELL,
                PLAYER_CELL,
                margin=1,
                bottom_margin=3,
                y_offset=y_offset,
            )
            atlas.alpha_composite(
                frame, (column * PLAYER_CELL, global_row * PLAYER_CELL)
            )
            duration_index = duration_offsets[clip_name]
            direction_clips[clip_name].append(
                {
                    "column": column,
                    "row": global_row,
                    "duration_ms": durations[clip_name][duration_index],
                }
            )
            duration_offsets[clip_name] += 1
        clips[direction] = direction_clips

    output = GRAPHICS / "atlases" / "player.png"
    save_png(atlas, output)
    metadata = {
        "schema_version": 1,
        "image": "player.png",
        "dimensions": {"width": atlas.width, "height": atlas.height},
        "grid": {
            "columns": PLAYER_COLS,
            "rows": PLAYER_ROWS,
            "cell_width": PLAYER_CELL,
            "cell_height": PLAYER_CELL,
        },
        "direction_order": list(DIRECTIONS),
        "direction_rows": {
            direction: [index * 2, index * 2 + 1]
            for index, direction in enumerate(DIRECTIONS)
        },
        "foot_anchor": [32, 60],
        "clips": clips,
        "notes": [
            "Frames are atlas-authored; collision never derives from alpha.",
            "Columns 30-31 in each direction pair are reserved polish frames.",
        ],
    }
    metadata_path = GRAPHICS / "atlases" / "player.json"
    metadata_path.write_text(json.dumps(metadata, indent=2) + "\n")
    return metadata


def actor_pose(sprite: Image.Image, pose: str) -> Image.Image:
    # Deform around the planted foot. Upper-body lean and opposing leg swing
    # keep limbs readable even on actors with very different silhouettes.
    pixels = np.asarray(sprite)
    y, x = np.indices(pixels.shape[:2])
    height = np.clip((60 - y) / 60, 0, 1)
    lean, stride, compress = {
        "breathe": (1, 0, 1), "left": (2, 3, -1), "right": (-2, -3, -1),
        "brace": (-4, 0, 4), "strike": (5, 2, -2), "hurt": (-5, -1, 3),
    }[pose]
    sx = np.rint(x - lean * height - stride * (1 - height) ** 4).astype(int)
    sy = np.rint(y - compress * height -
                 stride * np.sign(x - 32) * (1 - height) ** 4).astype(int)
    valid = (sx >= 0) & (sx < 64) & (sy >= 0) & (sy < 64)
    out = np.zeros_like(pixels)
    out[valid] = pixels[sy[valid], sx[valid]]
    return Image.fromarray(out)


def compile_sprite_atlas(
    source: Path,
    output: Path,
    *,
    columns: int,
    rows: int,
    cell_width: int,
    cell_height: int,
    center_vertical: bool,
    names: Iterable[str],
    margin: int = 1,
    bottom_margin: int = 2,
) -> dict[str, Any]:
    image = Image.open(source).convert("RGBA")
    atlas = Image.new(
        "RGBA",
        (columns * cell_width, rows * cell_height),
        (0, 0, 0, 0),
    )
    names_list = list(names)
    if len(names_list) != columns * rows:
        raise ValueError(f"{output}: names do not fill the grid")
    entries: list[dict[str, Any]] = []
    for index, name in enumerate(names_list):
        column, row = index % columns, index // columns
        cell = grid_cell(image, columns, rows, column, row)
        fitted = fit_sprite(
            cell,
            cell_width,
            cell_height,
            margin=margin,
            bottom_margin=bottom_margin,
            center_vertical=center_vertical,
        )
        atlas.alpha_composite(fitted, (column * cell_width, row * cell_height))
        entries.append({"name": name, "index": index, "column": column, "row": row})
    if output.stem in ("npcs", "enemies"):
        poses = ("breathe", "left", "right")
        if output.stem == "enemies":
            poses += ("brace", "strike", "hurt")
        animated = Image.new("RGBA", (atlas.width, atlas.height * (1 + len(poses))))
        animated.paste(atlas)
        for page, pose in enumerate(poses, 1):
            for index, name in enumerate(names_list):
                col, row = index % columns, index // columns
                frame = actor_pose(grid_cell(atlas, columns, rows, col, row), pose)
                dest_row = page * rows + row
                animated.paste(frame, (col * cell_width, dest_row * cell_height))
                entries.append(dict(name=f"{name}_{pose}", index=len(entries),
                                    column=col, row=dest_row))
        atlas = animated
        rows *= len(poses) + 1
    save_png(atlas, output)
    return {
        "image": str(output.relative_to(GRAPHICS)),
        "columns": columns,
        "rows": rows,
        "cell_width": cell_width,
        "cell_height": cell_height,
        "entries": entries,
    }


# ---------------------------------------------------------------------------
# Construction-kit palettes
#
# The six retained region masters under source/backgrounds/playable/hearthside
# are concept material.  Only their colour statistics reach a runtime cell: a
# master is quantized to a weighted swatch list, cluster leaders are chosen by
# role, and each leader is expanded into a short ordered value ramp.  No master
# pixel is ever pasted into a kit.
# ---------------------------------------------------------------------------

Color = tuple[int, int, int]
Ramp = tuple[Color, ...]

PLAYABLE_MASTERS = SOURCE / "backgrounds" / "playable" / "hearthside"
RAMP_STEPS = 5

# Authored cold anchors.  Echo is a second art state, never a hue rotation of
# the Hearthside ramp, so its hues are written down per region and only the
# master's value structure is carried across.
ECHO_ANCHORS = (
    {
        "ground": (66, 66, 70), "soil": (52, 54, 62), "stone": (86, 88, 94),
        "mass": (38, 40, 48), "water": (34, 74, 104), "accent": (110, 186, 226),
    },
    {
        "ground": (44, 62, 60), "soil": (36, 52, 52), "stone": (70, 92, 88),
        "mass": (22, 36, 38), "water": (30, 84, 78), "accent": (146, 226, 198),
    },
    {
        "ground": (76, 74, 58), "soil": (60, 58, 46), "stone": (92, 92, 84),
        "mass": (40, 40, 34), "water": (26, 66, 82), "accent": (96, 214, 226),
    },
    {
        "ground": (86, 80, 96), "soil": (68, 62, 80), "stone": (108, 102, 118),
        "mass": (46, 42, 58), "water": (58, 50, 96), "accent": (172, 128, 236),
    },
    {
        "ground": (54, 56, 54), "soil": (44, 44, 44), "stone": (76, 78, 76),
        "mass": (28, 30, 30), "water": (44, 70, 66), "accent": (168, 224, 172),
    },
    {
        "ground": (40, 48, 66), "soil": (30, 38, 54), "stone": (66, 76, 96),
        "mass": (16, 20, 32), "water": (28, 58, 90), "accent": (198, 226, 250),
    },
)


class TileKit(NamedTuple):
    """Resolved palette plus shape vocabulary for one atlas band."""

    band_id: str
    ground: Ramp
    soil: Ramp
    stone: Ramp
    mass: Ramp
    water: Ramp
    accent: Ramp
    shadow: Color
    style: RegionStyle


def clamp_color(values: Iterable[float]) -> Color:
    channels = [max(0, min(255, int(round(value)))) for value in values]
    return (channels[0], channels[1], channels[2])


def mix(first: Color, second: Color, amount: float) -> Color:
    return clamp_color(
        first[index] + (second[index] - first[index]) * amount
        for index in range(3)
    )


def luma(color: Color) -> float:
    return 0.299 * color[0] + 0.587 * color[1] + 0.114 * color[2]


def chroma(color: Color) -> int:
    return max(color) - min(color)


@functools.lru_cache(maxsize=None)
def master_swatches(region_index: int) -> tuple[tuple[Color, int], ...]:
    """Quantize one retained region master into a weighted swatch list."""
    path = PLAYABLE_MASTERS / f"{REGION_IDS[region_index]}-master.png"
    image = Image.open(path).convert("RGB")
    # Area averaging is a measurement step, not tile art, so a filtered
    # resize is correct here and never reaches a runtime cell.
    sample = image.resize((96, 96), Image.Resampling.BOX)
    quantized = sample.quantize(
        colors=16,
        method=Image.Quantize.MEDIANCUT,
        dither=Image.Dither.NONE,
    )
    palette = quantized.getpalette() or []
    swatches = [
        (
            (
                palette[index * 3],
                palette[index * 3 + 1],
                palette[index * 3 + 2],
            ),
            count,
        )
        for count, index in (quantized.getcolors() or [])
    ]
    swatches.sort(key=lambda entry: (-entry[1], entry[0]))
    return tuple(swatches)


def pick_swatch(
    swatches: tuple[tuple[Color, int], ...],
    score: Any,
) -> Color:
    best = max(swatches, key=lambda entry: (score(entry[0], entry[1]), entry[0]))
    return best[0]


def build_ramp(anchor: Color, *, steps: int = RAMP_STEPS) -> Ramp:
    """Expand one anchor colour into a small ordered value ramp."""
    dark = mix(clamp_color(value * 0.40 for value in anchor), (18, 20, 32), 0.30)
    light = mix(
        clamp_color(value * 1.42 for value in anchor), (255, 246, 224), 0.20
    )
    ramp: list[Color] = []
    middle = (steps - 1) / 2.0
    for step in range(steps):
        # The anchor sits on the middle step so a ramp keeps its chroma
        # instead of washing out toward the interpolated average.
        if step <= middle:
            blended = mix(dark, anchor, step / middle)
        else:
            blended = mix(anchor, light, (step - middle) / (steps - 1 - middle))
        # Snapping to a coarse lattice keeps a band's active colour count in
        # the discipline range instead of drifting into a smooth gradient.
        ramp.append(clamp_color(round(channel / 4) * 4 for channel in blended))
    for index in range(1, steps):
        if luma(ramp[index]) <= luma(ramp[index - 1]) + 3.0:
            ramp[index] = clamp_color(
                channel + 12 for channel in ramp[index - 1]
            )
    return tuple(ramp)


def set_luma(color: Color, target: float) -> Color:
    return clamp_color(
        channel * (target / max(1.0, luma(color))) for channel in color
    )


def neutralize(color: Color, keep: float = 0.30) -> Color:
    grey = sum(color) / 3.0
    return clamp_color(grey + (channel - grey) * keep for channel in color)


def quiet_tones(ramp: Ramp) -> tuple[Color, Color]:
    """Two low-contrast neighbours of a ramp's mid step."""
    return mix(ramp[2], ramp[1], 0.55), mix(ramp[2], ramp[3], 0.50)


# Ordinary ground and floor grain never travels a whole ramp step.  The two
# tones below sit a fixed, small distance either side of the material's own
# value, so terrain texture reads as the same material caught at a slightly
# different angle instead of as a second, lit material laid over it.  The
# strongest value boundaries in a room stay where the contract puts them:
# collision edges, doors, actors, hazards, pickups, and highlights.
#
# The distance is measured in luma rather than as a fixed fraction of a ramp
# step because ramp steps are not equal: a third of a step is invisible on a
# dark cave ramp and shouts on a pale mesa one.  Aiming at a constant value
# difference, bounded so it can never reach the neighbouring step, gives
# every region the same quiet reading.
CALM_LUMA = 9.0
CALM_MIN_REACH = 0.16
CALM_MAX_REACH = 0.78


def _calm_toward(base: Color, neighbour: Color) -> Color:
    delta = abs(luma(neighbour) - luma(base))
    reach = CALM_MAX_REACH if delta <= 1e-6 else CALM_LUMA / delta
    return mix(base, neighbour,
               min(CALM_MAX_REACH, max(CALM_MIN_REACH, reach)))


def calm_tones(ramp: Ramp, *, step: int = 2) -> tuple[Color, Color]:
    """Two adjacent-step neighbours of a ramp value, a few luma either side."""
    base = ramp[step]
    return (_calm_toward(base, ramp[max(0, step - 1)]),
            _calm_toward(base, ramp[min(len(ramp) - 1, step + 1)]))


def boost_chroma(color: Color, target: int) -> Color:
    if chroma(color) < 10:
        # A master with no usable hue still owes the kit one warm signal
        # colour; hearth light is the setting's answer everywhere.
        return mix(color, (255, 176, 72), 0.62)
    grey = sum(color) / 3.0
    scale = target / max(1.0, float(chroma(color)))
    return clamp_color(grey + (channel - grey) * scale for channel in color)


def role_distance(first: Color, second: Color) -> float:
    return max(abs(first[index] - second[index]) for index in range(3)) + abs(
        luma(first) - luma(second)
    )


# Authored signal colour per region, from the regional construction bibles.
# The derived accent keeps the master's character; this pull keeps two warm
# regions from arriving at the same highlight.
REGION_SIGNAL_HUES = (
    (255, 168, 72),
    (198, 240, 132),
    (96, 214, 214),
    (140, 200, 255),
    (255, 116, 60),
    (176, 232, 255),
)

ROLE_SCORES: tuple[tuple[str, Any], ...] = (
    ("ground", lambda color, weight:
        weight * (1.0 if 40 <= luma(color) <= 205 else 0.04)),
    ("soil", lambda color, weight:
        weight * (1.0 + max(0, color[0] - color[2]) / 48.0)),
    ("stone", lambda color, weight: weight / (1.0 + chroma(color) / 10.0)),
    ("mass", lambda color, weight: weight / (1.0 + luma(color) / 20.0)),
    ("water", lambda color, weight:
        weight * (1.0 + max(0, color[2] - color[0]) / 20.0)),
    ("accent", lambda color, weight: math.sqrt(weight) * (1 + chroma(color))),
)


def shape_role(
    role: str, color: Color, ground: Color, signal: Color
) -> Color:
    """Guarantee that a material role stays legible on its own.

    A master that happens to be monochrome must still yield separable ground,
    path, stone, mass, water, and signal families, because the region-
    recognition test is run in grayscale.
    """
    if role == "ground":
        # Ordinary ground is the quietest surface in the kit; a small pull
        # toward neutral keeps actors and blockers owning the contrast.
        color = mix(color, neutralize(color), 0.22)
        return set_luma(color, min(188.0, max(58.0, luma(color))))
    if role == "soil":
        # A worn path has to read against its own ground before colour is
        # considered, so its value is pinned below the ground value.
        color = mix(color, (168, 116, 72), 0.30)
        return set_luma(color, max(26.0, luma(ground) * 0.68))
    if role == "stone":
        # Built stone reads as construction, so it sits above the ground value
        # unless the ground is already bright.
        color = mix(neutralize(color, 0.58), neutralize(ground, 0.5), 0.34)
        target = luma(ground) + 42.0
        if target > 208.0:
            target = luma(ground) - 42.0
        return set_luma(color, min(224.0, max(40.0, target)))
    if role == "mass":
        # Blocking masses keep a trace of the region's own hue so two dark
        # regions do not resolve to the same silhouette colour.
        return set_luma(
            mix(color, ground, 0.34), max(20.0, luma(ground) * 0.42)
        )
    if role == "water":
        if color[2] - color[0] < 20:
            color = mix(color, (40, 112, 156), 0.68)
        return set_luma(color, min(150.0, max(52.0, luma(color))))
    return set_luma(boost_chroma(mix(color, signal, 0.62), 110), 150.0)


@functools.lru_cache(maxsize=None)
def region_ramps(region_index: int) -> dict[str, Ramp]:
    """Derive the Hearthside role ramps for one region from its master."""
    swatches = master_swatches(region_index)
    anchors: dict[str, Color] = {}
    for role, score in ROLE_SCORES:
        candidates = tuple(
            entry
            for entry in swatches
            if all(
                role_distance(entry[0], taken) >= 48
                for taken in anchors.values()
            )
        )
        base = pick_swatch(candidates or swatches, score)
        anchors[role] = shape_role(
            role,
            base,
            anchors.get("ground", base),
            REGION_SIGNAL_HUES[region_index],
        )
    return {
        role: build_ramp(anchor, steps=3 if role == "accent" else RAMP_STEPS)
        for role, anchor in anchors.items()
    }


@functools.lru_cache(maxsize=None)
def echo_ramps(region_index: int) -> dict[str, Ramp]:
    """Authored cold ramps, modulated only by the master's value structure."""
    swatches = master_swatches(region_index)
    total = sum(weight for _, weight in swatches) or 1
    mean = sum(luma(color) * weight for color, weight in swatches) / total
    scale = max(0.80, min(1.24, (mean + 46.0) / 150.0))
    anchors = ECHO_ANCHORS[region_index]
    ramps = {
        role: build_ramp(clamp_color(channel * scale for channel in anchor))
        for role, anchor in anchors.items()
        if role != "accent"
    }
    ramps["accent"] = build_ramp(anchors["accent"], steps=3)
    return ramps


@functools.lru_cache(maxsize=None)
def surface_kit(page_id: str, region_index: int) -> TileKit:
    echo = page_id == "echo-overworld"
    ramps = echo_ramps(region_index) if echo else region_ramps(region_index)
    style = (ECHO_STYLES if echo else HEARTHSIDE_STYLES)[region_index]
    band_id = REGION_IDS[region_index]
    return TileKit(
        band_id=f"echo-{band_id}" if echo else band_id,
        ground=ramps["ground"],
        soil=ramps["soil"],
        stone=ramps["stone"],
        mass=ramps["mass"],
        water=ramps["water"],
        accent=ramps["accent"],
        shadow=mix(ramps["mass"][0], (8, 10, 18), 0.45),
        style=style,
    )


@functools.lru_cache(maxsize=None)
def interior_kit(theme_index: int) -> TileKit:
    """Interiors inherit their region's material colour, then go artificial."""
    theme = INTERIOR_STYLES[theme_index]
    ramps = region_ramps(theme.region)
    interior = {
        role: tuple(
            mix(mix(color, theme.tint, 0.16), (26, 26, 34), 0.20)
            for color in ramp
        )
        for role, ramp in ramps.items()
    }
    interior["accent"] = build_ramp(theme.tint, steps=3)
    style = RegionStyle(
        grain=theme.floor,
        mass_shape="drum",
        mass_fill="plate",
        structure=theme.wall,
        road_edge="kerb",
        hazard="vent",
        signature=theme.signatures[0],
        broken=theme_index == 8,
    )
    return TileKit(
        band_id=THEME_IDS[theme_index],
        ground=interior["ground"],
        soil=interior["soil"],
        stone=interior["stone"],
        mass=interior["mass"],
        water=interior["water"],
        accent=interior["accent"],
        shadow=mix(interior["mass"][0], (6, 6, 12), 0.55),
        style=style,
    )


# ---------------------------------------------------------------------------
# Tile authoring primitives
#
# A cell is a (16, 16, 4) uint8 array.  Everything below writes whole base
# pixels only; the 2x expansion at the end of compile_tile_page is the single
# resampling step and it is always NEAREST.
# ---------------------------------------------------------------------------


def cell_rng(*parts: object) -> random.Random:
    """Deterministic per-cell generator seeded from a stable string."""
    key = "|".join(str(part) for part in parts)
    digest = hashlib.sha256(key.encode("utf-8")).digest()
    return random.Random(int.from_bytes(digest[:8], "big"))


def new_cell(
    color: Color | None = None, *, extent: int = BASE_TILE
) -> np.ndarray:
    """A blank base canvas.

    ``extent`` exists so the prop authoring below can share this whole
    primitive set on its own 32x32 base canvas instead of duplicating it.
    Every helper that needs the canvas size takes the same keyword and
    defaults to the 16x16 tile cell, so the construction kits are untouched.
    """
    cell = np.zeros((extent, extent, 4), dtype=np.uint8)
    if color is not None:
        flat_fill(cell, color)
    return cell


def flat_fill(cell: np.ndarray, color: Color) -> None:
    cell[..., 0] = color[0]
    cell[..., 1] = color[1]
    cell[..., 2] = color[2]
    cell[..., 3] = 255


def paint(cell: np.ndarray, mask: np.ndarray, color: Color) -> None:
    cell[mask] = (color[0], color[1], color[2], 255)


def mask_all(*, extent: int = BASE_TILE) -> np.ndarray:
    return np.ones((extent, extent), dtype=bool)


def mask_rect(
    x: int, y: int, width: int, height: int, *, extent: int = BASE_TILE
) -> np.ndarray:
    mask = np.zeros((extent, extent), dtype=bool)
    left, top = max(0, x), max(0, y)
    right, bottom = min(extent, x + width), min(extent, y + height)
    if right > left and bottom > top:
        mask[top:bottom, left:right] = True
    return mask


def mask_rows(start: int, stop: int, *, extent: int = BASE_TILE) -> np.ndarray:
    return mask_rect(0, start, extent, stop - start, extent=extent)


def mask_cols(start: int, stop: int, *, extent: int = BASE_TILE) -> np.ndarray:
    return mask_rect(start, 0, stop - start, extent, extent=extent)


def mask_band(
    side: str, thickness: int, *, extent: int = BASE_TILE
) -> np.ndarray:
    if side == "north":
        return mask_rows(0, thickness, extent=extent)
    if side == "south":
        return mask_rows(extent - thickness, extent, extent=extent)
    if side == "west":
        return mask_cols(0, thickness, extent=extent)
    return mask_cols(extent - thickness, extent, extent=extent)


def mask_corner(
    corner: str, size: int, *, inner: bool = False, extent: int = BASE_TILE
) -> np.ndarray:
    vertical = mask_band(
        "north" if corner[0] == "n" else "south", size, extent=extent
    )
    horizontal = mask_band(
        "west" if corner[1] == "w" else "east", size, extent=extent
    )
    return vertical | horizontal if inner else vertical & horizontal


def mask_disc(
    centre_x: float, centre_y: float, radius: float, *,
    extent: int = BASE_TILE,
) -> np.ndarray:
    ys, xs = np.mgrid[0:extent, 0:extent]
    dx = xs + 0.5 - centre_x
    dy = ys + 0.5 - centre_y
    return dx * dx + dy * dy <= radius * radius


def mask_ellipse(
    centre_x: float, centre_y: float, radius_x: float, radius_y: float, *,
    extent: int = BASE_TILE,
) -> np.ndarray:
    ys, xs = np.mgrid[0:extent, 0:extent]
    dx = (xs + 0.5 - centre_x) / max(0.5, radius_x)
    dy = (ys + 0.5 - centre_y) / max(0.5, radius_y)
    return dx * dx + dy * dy <= 1.0


def mask_dash(x: int, y: int, width: int) -> np.ndarray:
    """A horizontal run that wraps, so dashes stay seamless across cells."""
    mask = np.zeros((BASE_TILE, BASE_TILE), dtype=bool)
    for step in range(width):
        mask[y % BASE_TILE, (x + step) % BASE_TILE] = True
    return mask


def jagged_line(
    rng: random.Random,
    *,
    vertical: bool,
    position: int,
    start: int,
    length: int,
) -> np.ndarray:
    """A one-pixel wandering line: cracks and faults, never scattered dots."""
    mask = np.zeros((BASE_TILE, BASE_TILE), dtype=bool)
    for step in range(start, min(BASE_TILE, start + length)):
        position = max(1, min(BASE_TILE - 2, position + rng.randrange(-1, 2)))
        if vertical:
            mask[step, position] = True
        else:
            mask[position, step] = True
    return mask


def pad_mask(mask: np.ndarray, *, outside: bool) -> np.ndarray:
    """One ring of context around ``mask``.

    A tile is a window onto a continuing material, so the outside of the cell
    counts as more of the same thing (``outside=True``) and a mass never draws
    a seam where two cells join.  A prop is a free-standing object, so the
    outside counts as empty (``outside=False``) and its whole silhouette earns
    a contour.
    """
    if outside:
        return np.pad(mask, 1, mode="edge")
    return np.pad(mask, 1, mode="constant", constant_values=False)


def mask_border(mask: np.ndarray, *, outside: bool = True) -> np.ndarray:
    """Pixels of ``mask`` that touch its outside, ignoring the cell border."""
    padded = pad_mask(mask, outside=outside)
    enclosed = (
        padded[:-2, 1:-1]
        & padded[2:, 1:-1]
        & padded[1:-1, :-2]
        & padded[1:-1, 2:]
    )
    return mask & ~enclosed


def mask_side_border(
    mask: np.ndarray, side: str, *, outside: bool = True
) -> np.ndarray:
    """The one-pixel lip of ``mask`` facing ``side``."""
    padded = pad_mask(mask, outside=outside)
    if side == "north":
        neighbour = padded[:-2, 1:-1]
    elif side == "south":
        neighbour = padded[2:, 1:-1]
    elif side == "west":
        neighbour = padded[1:-1, :-2]
    else:
        neighbour = padded[1:-1, 2:]
    return mask & ~neighbour


OUTWARD = {"north": (-1, 0), "south": (1, 0), "west": (0, -1),
           "east": (0, 1)}


def shift_mask(mask: np.ndarray, d_row: int, d_column: int) -> np.ndarray:
    """Translate ``mask`` without wrapping, so a cell edge stays an edge."""
    moved = np.zeros_like(mask)
    rows, columns = mask.shape
    top, bottom = max(0, d_row), rows + min(0, d_row)
    left, right = max(0, d_column), columns + min(0, d_column)
    if bottom > top and right > left:
        moved[top:bottom, left:right] = mask[
            top - d_row:bottom - d_row, left - d_column:right - d_column
        ]
    return moved


def inner_strip(
    mask: np.ndarray, side: str, depth: int, *, outside: bool = True
) -> np.ndarray:
    """The ``depth`` pixels of ``mask`` nearest its ``side`` boundary.

    With ``outside=True`` a boundary that runs to the cell edge has no lip:
    ``mask_side_border`` treats the outside of the cell as more of the same
    material, which is what keeps a continuous mass from drawing a seam on
    every cell join.  Props pass ``outside=False`` so a free-standing object
    is lit on every side of its own silhouette.
    """
    d_row, d_column = OUTWARD[side]
    strip = np.zeros_like(mask)
    layer = mask_side_border(mask, side, outside=outside) & mask
    for _ in range(max(1, depth)):
        strip |= layer
        layer = shift_mask(layer, -d_row, -d_column) & mask & ~strip
    return strip


def outside_strip(mask: np.ndarray, side: str, depth: int = 1) -> np.ndarray:
    """The ``depth`` pixels just outside ``mask`` on ``side``."""
    d_row, d_column = OUTWARD[side]
    strip = np.zeros_like(mask)
    layer = mask
    for _ in range(max(1, depth)):
        layer = shift_mask(layer, d_row, d_column) & ~mask & ~strip
        strip |= layer
    return strip


def autotile_mask(
    inset: int,
    open_sides: tuple[str, ...],
    *,
    corner: str | None = None,
    rounded: bool = True,
) -> np.ndarray:
    """Silhouette for one autotile cell of a continuous material.

    ``open_sides`` names the sides on which the OTHER material lies, which is
    exactly what every directional slot name in this kit records.  The
    silhouette retracts by ``inset`` on those sides and runs to the cell edge
    on every other side, so two neighbouring cells of the same family always
    meet on the same base pixel and a mass never draws a seam inside itself.
    ``corner`` is the concave case: one inset-square notch, nothing else.
    """
    if corner is not None:
        return mask_all() & ~mask_corner(corner, inset)
    top = inset if "north" in open_sides else 0
    bottom = BASE_TILE - (inset if "south" in open_sides else 0)
    left = inset if "west" in open_sides else 0
    right = BASE_TILE - (inset if "east" in open_sides else 0)
    mask = mask_rect(left, top, right - left, bottom - top)
    if rounded:
        for vertical, horizontal in (
            ("north", "west"), ("north", "east"),
            ("south", "west"), ("south", "east"),
        ):
            if vertical in open_sides and horizontal in open_sides:
                row = top if vertical == "north" else bottom - 1
                column = left if horizontal == "west" else right - 1
                mask[row, column] = False
    return mask


def autotile_relief(
    cell: np.ndarray,
    mask: np.ndarray,
    ramp: Ramp,
    shadow: Color,
    open_sides: tuple[str, ...],
    *,
    face_depth: int = MASS_FACE_DEPTH,
    notch: str | None = None,
) -> None:
    """Lit cap, shaded face and contact shadow around an autotile silhouette.

    Light comes from the north-west, so an open north or west side reads as a
    lit lip, an open south side shows the material's vertical face and drops a
    contact shadow, and an open east side darkens.
    """
    paint(cell, mask_border(mask), ramp[0])
    if notch is not None:
        # The concave corner is an inside corner of the mass: everything but
        # the north-west notch sits in the material's own ambient shadow.
        if notch != "nw":
            paint(cell, ~mask, shadow)
        return
    if "north" in open_sides:
        cap = inner_strip(mask, "north", 2)
        paint(cell, cap, ramp[4])
        paint(cell, inner_strip(mask, "north", 3) & ~cap, ramp[3])
    if "west" in open_sides:
        paint(cell, inner_strip(mask, "west", 1), ramp[4])
    if "east" in open_sides:
        paint(cell, inner_strip(mask, "east", 1), ramp[0])
        paint(cell, outside_strip(mask, "east", 1), shadow)
    if "south" in open_sides:
        face = inner_strip(mask, "south", face_depth)
        paint(cell, face, ramp[1])
        paint(cell, inner_strip(mask, "south", 1), ramp[0])
        paint(cell, outside_strip(mask, "south", 1), shadow)


CLUSTER_SHAPES = (
    ((0, 0), (1, 0)),
    ((0, 0), (0, 1)),
    ((0, 0), (1, 0), (0, 1)),
    ((0, 0), (1, 0), (2, 0)),
    ((0, 0), (0, 1), (0, 2)),
    ((0, 0), (1, 0), (1, 1)),
    ((0, 0), (1, 1)),
)


def cluster_texture(
    cell: np.ndarray,
    rng: random.Random,
    colors: tuple[Color, ...],
    count: int,
    *,
    mask: np.ndarray | None = None,
    shapes: tuple[tuple[tuple[int, int], ...], ...] = CLUSTER_SHAPES,
    spacing: int = 3,
    wrap: bool = True,
) -> None:
    """Stamp two-to-three pixel clusters, never single-pixel speckle."""
    placed: list[tuple[int, int]] = []
    attempts = 0
    while len(placed) < count and attempts < count * 16:
        attempts += 1
        x = rng.randrange(BASE_TILE)
        y = rng.randrange(BASE_TILE)
        if any(
            abs(x - other_x) + abs(y - other_y) < spacing
            for other_x, other_y in placed
        ):
            continue
        shape = shapes[rng.randrange(len(shapes))]
        color = colors[rng.randrange(len(colors))]
        for offset_x, offset_y in shape:
            pixel_x, pixel_y = x + offset_x, y + offset_y
            if wrap:
                pixel_x %= BASE_TILE
                pixel_y %= BASE_TILE
            elif pixel_x >= BASE_TILE or pixel_y >= BASE_TILE:
                continue
            if mask is None or mask[pixel_y, pixel_x]:
                cell[pixel_y, pixel_x] = (*color, 255)
        placed.append((x, y))


def road_surface(
    cell: np.ndarray,
    band: np.ndarray,
    kit: TileKit,
    rng: random.Random,
) -> None:
    """Paint the region's road material into ``band``.

    Every road cell in the kit — the four full-cell fills and the road side of
    all 24 transition pieces — goes through this one function, so a fill cell
    and a shaped cell next to it are the same surface.  The patterns repeat on
    periods that divide the 16px cell, so they also line up across the join.
    """
    style = kit.style.road_edge
    dim, lift = calm_tones(kit.soil, step=3)
    paint(cell, band, kit.soil[3])
    # A road is a laid material, so it keeps its construction lines; what it
    # does not keep is speckle between them.
    cluster_texture(cell, rng, (dim, lift), 5, mask=band,
                    spacing=4, wrap=False)
    ys, xs = CELL_YS, CELL_XS
    if style == "kerb":
        paint(cell, band & (ys % 8 == 3), mix(kit.soil[3], kit.stone[2], 0.5))
    elif style == "plank":
        paint(cell, band & (ys % 4 == 0), kit.soil[2])
        paint(cell, band & (ys % 4 == 1), lift)
    elif style == "board":
        paint(cell, band & (xs % 4 == 0), mix(kit.soil[3], kit.soil[2], 0.7))
        paint(cell, band & (xs % 8 == 5), kit.soil[4])
    elif style == "rut":
        # Two parallel ruts.  Crossing them would weave a diamond lattice over
        # the whole road, which is the one thing a laid material may not do.
        paint(cell, band & (((xs + ys) % 8) == 0), kit.soil[2])
        paint(cell, band & (((xs + ys) % 8) == 4), lift)
    elif style == "rail":
        paint(cell, band & (ys % 4 == 1), kit.mass[2])
        paint(cell, band & (xs % 8 == 2), kit.stone[4])
    else:
        cluster_texture(cell, rng, (dim,), 4, mask=band, spacing=4,
                        wrap=False)
        paint(cell, band & (ys % 8 == 5), kit.soil[2])
    if kit.style.broken:
        # Echo loses road material.  Loss is debris, not a second pattern laid
        # across the first at another angle.
        cluster_texture(
            cell, rng, (mix(kit.soil[1], kit.mass[0], 0.45),), 4, mask=band,
            spacing=4, wrap=False,
        )


def road_edging(cell: np.ndarray, band: np.ndarray, kit: TileKit) -> None:
    """Kerb the road only where it actually meets another material."""
    lip = mask_border(band)
    paint(cell, lip, kit.soil[1])
    paint(cell, mask_side_border(band, "north") & band, kit.soil[4])
    if kit.style.broken:
        paint(cell, lip & ((CELL_XS + CELL_YS) % 4 == 1), kit.shadow)


# ---------------------------------------------------------------------------
# Surface families
# ---------------------------------------------------------------------------

CELL_YS, CELL_XS = np.mgrid[0:BASE_TILE, 0:BASE_TILE]


def ground_grain(
    cell: np.ndarray,
    kit: TileKit,
    rng: random.Random,
    count: int,
    *,
    colors: tuple[Color, ...] | None = None,
) -> None:
    """Regional micro-texture; the grain differs in shape, not only in hue.

    Every shape is one to three base pixels and every tone is a third of a
    ramp step from the material's own mid value, so a field of these cells
    stays quiet enough for actors, pickups, and paths to own the contrast.
    """
    grain = kit.style.grain
    tones = colors or calm_tones(kit.ground)
    if grain == "tuft":
        shapes = (((0, 0), (0, 1), (0, 2)), ((0, 0), (0, 1), (1, 1)))
    elif grain == "fleck":
        shapes = (((0, 0), (1, 1)), ((0, 1), (1, 0)), ((0, 0), (1, 1), (2, 1)))
    elif grain == "ripple":
        shapes = (((0, 0), (1, 0), (2, 0)), ((0, 0), (1, 0)))
    elif grain == "stria":
        shapes = (((0, 0), (1, 0), (2, 0)), ((0, 0), (1, 0), (2, 1)))
    elif grain == "grit":
        shapes = (((0, 0), (1, 0), (0, 1)), ((0, 0), (1, 0)))
    else:
        shapes = (((0, 0), (0, 1)), ((0, 0), (1, 0)))
    cluster_texture(cell, rng, tones, count, shapes=shapes, spacing=3)


def echo_fault(
    cell: np.ndarray, kit: TileKit, rng: random.Random, *, lit: bool = False
) -> None:
    """Displaced ground: one short fault line with a lifted lip.

    Echo is cold, never garish.  Only a few cells per band carry signal light; the
    rest read as displacement in value alone.
    """
    vertical = rng.random() < 0.5
    fault = jagged_line(
        rng,
        vertical=vertical,
        position=rng.randrange(4, 12),
        start=rng.randrange(0, 5),
        length=rng.randrange(9, BASE_TILE + 1),
    )
    # A fault is displacement in the ground, not a drawn black line: it sits
    # two thirds of the way toward the region's dark mass, and its lifted lip
    # answers one step up, so the pair reads as relief instead of ink.
    paint(cell, fault, mix(kit.ground[1], kit.mass[0], 0.60))
    lip = np.roll(fault, -1, axis=1 if vertical else 0)
    paint(cell, lip & ~fault, kit.ground[3])
    if lit:
        paint(cell, fault & (CELL_YS % 4 == 1),
              mix(kit.ground[3], kit.accent[1], 0.40))


def surface_ground(kit: TileKit, slot: int, rng: random.Random) -> np.ndarray:
    """Eight quiet traversable variants of one material.

    ``tools/author_rooms.py`` lays slot 0 on roughly three quarters of a
    room's ground, so slot 0 carries the least texture of all and the marked
    variants stay a minority reading.  No variant carries an allover lattice
    or a large unique mark: at room scale that would expose the tile grid and
    compete with the actors standing on it.
    """
    cell = new_cell(kit.ground[2])
    dim, lift = calm_tones(kit.ground)
    if slot == 0:
        ground_grain(cell, kit, rng, 4)
    elif slot == 1:
        # Drift is a wash of the same material, half a step light, running off
        # two edges so a field of them merges instead of printing a dot grid.
        drift = mask_ellipse(3, 2, 8.0, 7.0)
        paint(cell, drift, mix(kit.ground[2], lift, 0.75))
        ground_grain(cell, kit, rng, 4)
    elif slot == 2:
        drift = mask_ellipse(13, 14, 7.5, 6.5)
        paint(cell, drift, mix(kit.ground[2], dim, 0.75))
        ground_grain(cell, kit, rng, 4)
    elif slot == 3:
        # A settling seam, broken so it never chains into a room-wide rule.
        paint(cell, mask_dash(2, 8, 9), dim)
        paint(cell, mask_dash(3, 7, 7), lift)
        ground_grain(cell, kit, rng, 4)
    elif slot == 4:
        ground_grain(cell, kit, rng, 6)
    elif slot == 5:
        ground_grain(cell, kit, rng, 9)
    elif slot == 6:
        # Worn ground, not an object: the patch has no outline, only a change
        # of material, or it reads as a crate lying in the field.
        earth = mix(kit.ground[2], kit.soil[3], 0.35)
        paint(cell, mask_ellipse(9, 8, 5.5, 4.5), earth)
        paint(cell, mask_ellipse(9, 8, 3.4, 2.6),
              mix(kit.ground[2], kit.soil[3], 0.50))
        ground_grain(cell, kit, rng, 4, colors=(dim, lift))
    else:
        # The one accent variant.  Signal colour on walkable ground stays a
        # tint of the ground, never a lit fleck: pickups own that brightness.
        ground_grain(cell, kit, rng, 4)
        cluster_texture(
            cell, rng, (mix(kit.ground[3], kit.accent[1], 0.14),), 2,
            spacing=7,
        )
    if kit.style.broken:
        # A fault is a large mark, so only three of the eight ground variants
        # carry one; the rest stay quiet and lose material instead.
        if slot in (3, 6, 7):
            echo_fault(cell, kit, rng, lit=slot == 7)
        elif slot:
            # Ash loss, and only on the marked variants: a mark at a fixed
            # coordinate inside slot 0 prints one tick per cell across the
            # whole room.
            cluster_texture(
                cell, rng, (mix(kit.ground[1], kit.mass[0], 0.30),), 2,
                spacing=7,
            )
    return cell


def plaza_surface(cell: np.ndarray, kit: TileKit, rng: random.Random) -> None:
    """Laid paving: four slabs per cell on an 8px joint grid, so it tiles."""
    flat_fill(cell, kit.stone[3])
    slab = ((CELL_XS // 8) + (CELL_YS // 8)) % 2 == 0
    paint(cell, slab, mix(kit.stone[3], kit.stone[2], 0.5))
    joint = (CELL_XS % 8 == 0) | (CELL_YS % 8 == 0)
    paint(cell, joint, mix(kit.stone[2], kit.stone[1], 0.5))
    paint(cell, joint & (CELL_YS % 8 == 0),
          mix(kit.stone[3], kit.stone[4], 0.6))
    cluster_texture(
        cell, rng, quiet_tones(kit.stone), 6, mask=~joint, spacing=4,
        wrap=False,
    )


def surface_road(kit: TileKit, slot: int, rng: random.Random) -> np.ndarray:
    """Roads and floors: 8-11 road fill, 12-15 paving, 16-19 crossings."""
    cell = new_cell(kit.soil[3])
    if slot < 12:
        road_surface(cell, mask_all(), kit, rng)
        variant = slot - 8
        if variant == 1:
            patch = mask_ellipse(6, 9, 5.4, 4.2)
            paint(cell, patch, kit.soil[2])
            paint(cell, mask_border(patch), kit.soil[1])
        elif variant == 2:
            paint(cell, mask_rows(7, 8), kit.soil[1])
            paint(cell, mask_rows(8, 9), kit.soil[4])
        elif variant == 3:
            # Gravel wear, still the road's own material: a stone swatch laid
            # over clay would read as a separately lit patch of another kit.
            cluster_texture(
                cell, rng,
                (mix(kit.soil[3], kit.stone[2], 0.40),
                 mix(kit.soil[3], kit.stone[4], 0.40)), 6, spacing=4,
            )
        return cell
    if slot < 16:
        plaza_surface(cell, kit, rng)
        variant = slot - 12
        if variant == 1:
            paint(cell, mask_ellipse(9, 8, 4.4, 3.6), kit.stone[1])
        elif variant == 2:
            inlay = mask_rect(4, 4, 8, 8) & ~mask_rect(6, 6, 4, 4)
            paint(cell, inlay, kit.stone[4])
        elif variant == 3:
            crack = jagged_line(rng, vertical=True, position=8, start=0,
                                length=BASE_TILE)
            paint(cell, crack, kit.stone[1])
        return cell
    if slot in (16, 17):
        # A crossing deck.  bridge_h is crossed east-west, so its rails guard
        # the north and south sides; bridge_v is the other way round.  The
        # planks always run across the direction of travel.
        vertical = slot == 17
        lit_side, dark_side = ("west", "east") if vertical \
            else ("north", "south")
        planks = (CELL_YS % 4 == 0) if vertical else (CELL_XS % 4 == 0)
        flat_fill(cell, kit.mass[2])
        paint(cell, planks, kit.mass[1])
        paint(cell, shift_mask(planks, 1 if vertical else 0,
                               0 if vertical else 1), kit.mass[3])
        rails = mask_band(lit_side, 2) | mask_band(dark_side, 2)
        paint(cell, rails, kit.stone[2])
        paint(cell, rails & mask_band(lit_side, 1), kit.stone[4])
        paint(cell, rails & mask_band(dark_side, 1), kit.stone[0])
        cluster_texture(cell, rng, (kit.mass[0],), 4, mask=~rails, spacing=5)
        return cell
    if slot == 18:
        # A stepped ramp reads as a climb from any approach: treads across the
        # cell, kerbs down both sides.
        flat_fill(cell, kit.stone[2])
        for top in range(0, BASE_TILE, 4):
            paint(cell, mask_rows(top, top + 1), kit.stone[3])
            paint(cell, mask_rows(top + 3, top + 4), kit.stone[1])
        paint(cell, mask_cols(0, 2) | mask_cols(14, BASE_TILE), kit.stone[1])
        paint(cell, mask_cols(0, 1), kit.stone[3])
        cluster_texture(cell, rng, quiet_tones(kit.stone), 5,
                        mask=mask_rect(2, 0, 12, BASE_TILE), spacing=4)
        return cell
    # 19 threshold: the plated crossing where a road meets a rail or a gate.
    flat_fill(cell, kit.stone[2])
    plate = mask_rect(1, 1, 14, 14)
    paint(cell, plate, kit.stone[3])
    paint(cell, plate & ((CELL_XS % 8 == 4) | (CELL_YS % 8 == 4)),
          kit.stone[1])
    studs = ((CELL_XS % 8) == 1) & ((CELL_YS % 8) == 1)
    paint(cell, plate & studs, kit.stone[4])
    paint(cell, mask_border(plate), kit.stone[0])
    if kit.style.broken:
        paint(cell, plate & ((CELL_XS + CELL_YS) % 6 == 0), kit.shadow)
    return cell


def mass_silhouette(shape: str) -> np.ndarray:
    if shape == "canopy":
        return mask_disc(8, 7, 6.4) | mask_rect(7, 11, 2, 5)
    if shape == "cap":
        return mask_ellipse(8, 6, 6.6, 4.2) | mask_rect(6, 8, 4, 8)
    if shape == "drum":
        return mask_ellipse(8, 8, 5.6, 6.8) | mask_rect(3, 5, 10, 8)
    if shape == "shard":
        rising = (CELL_YS >= 14 - (BASE_TILE - CELL_XS)) & (CELL_XS < 9)
        falling = (CELL_YS >= 2 + (CELL_XS - 8) * 2) & (CELL_XS >= 8)
        return (rising | falling) & mask_rows(1, BASE_TILE)
    if shape == "stack":
        return mask_rect(5, 0, 6, 12) | mask_rect(3, 11, 10, 5)
    return mask_ellipse(8, 13, 7.6, 6.4)


def mass_texture(
    cell: np.ndarray,
    mask: np.ndarray,
    kit: TileKit,
    rng: random.Random,
    ramp: Ramp | None = None,
    *,
    discrete: bool = False,
) -> None:
    """Interior fill for a blocking mass.

    The silhouette and the relief at its edge are the collision read and stay
    strong.  The body behind them is deliberately quiet: adjacent ramp steps
    and sparse clusters, so a thicket or a cliff reads as one dark solid
    shape.  A field of bright flecks inside a mass competes with actors and
    pickups standing in front of it, which the contract reserves for them.

    ``discrete`` marks the one free-standing piece of the autotile.  Only that
    piece may carry a signal-lit mark: the tiling pieces cover whole masses,
    and any bright mark inside them prints a lattice of itself at room scale.
    """
    fill = kit.style.mass_fill
    body = ramp if ramp is not None else kit.mass
    dim, lift = calm_tones(body)
    if fill == "leaf":
        cluster_texture(
            cell, rng, (dim, lift), 7, mask=mask, spacing=4, wrap=False,
        )
    elif fill == "spore":
        cluster_texture(cell, rng, (dim, lift), 6, mask=mask,
                        spacing=4, wrap=False)
        if discrete:
            # A single sootcap clump keeps Sootbloom's luminous spores; the
            # accent is carried most of the way back toward the body so it
            # reads as damp glow rather than as a lit fleck.
            glow = mix(body[3], kit.accent[1], 0.45)
            for _ in range(2):
                spot = mask_disc(rng.randrange(4, 12),
                                 rng.randrange(3, 12), 1.0)
                paint(cell, spot & mask, glow)
    elif fill == "plate":
        paint(cell, mask & (CELL_YS % 4 == 0), dim)
        paint(cell, mask & (CELL_XS % 8 == 2) & (CELL_YS % 4 == 2), lift)
    elif fill == "facet":
        paint(cell, mask & ((CELL_XS + CELL_YS) % 6 == 0), lift)
        paint(cell, mask & ((CELL_XS + CELL_YS) % 6 == 3), dim)
    elif fill == "brick":
        paint(cell, mask & (CELL_YS % 4 == 0), dim)
        stagger = ((CELL_XS + (CELL_YS // 4) * 4) % 8) == 0
        paint(cell, mask & stagger & (CELL_YS % 4 != 0), dim)
    else:
        cluster_texture(
            cell, rng, (dim, lift), 7, mask=mask, spacing=4, wrap=False,
        )


def mass_ramp(kit: TileKit) -> Ramp:
    """Growth masses use the vegetation ramp, terrain masses the rock ramp."""
    return kit.mass if kit.style.mass_fill in ("leaf", "spore") else kit.stone


def surface_mass(kit: TileKit, slot: int, rng: random.Random) -> np.ndarray:
    """One cell of the blocking-terrain autotile.

    The cell is transparent outside the mass so the room's own ground shows
    in the margin; the mass itself runs to the cell edge on every side that
    continues, which is what makes a cliff or a thicket read as one body.
    """
    key = AUTOTILE_SLOT_KEYS["surface_mass"][slot]
    cell = new_cell()
    ramp = mass_ramp(kit)
    corner = AUTOTILE_CORNERS.get(key)
    open_sides = AUTOTILE_OPEN_SIDES.get(key, ())
    if key == "solitary":
        # The one discrete piece: an isolated block that keeps the region's
        # landmark silhouette but never touches the cell edge.
        mask = mass_silhouette(kit.style.mass_shape) & mask_rect(1, 1, 14, 14)
        if not mask.any():
            mask = mask_ellipse(8, 8.5, 5.6, 5.0)
    else:
        mask = autotile_mask(MASS_INSET, open_sides, corner=corner)
    paint(cell, mask, ramp[2])
    mass_texture(cell, mask, kit, rng, ramp, discrete=key == "solitary")
    if key == "solitary":
        paint(cell, mask_border(mask), ramp[0])
        paint(cell, mask_side_border(mask, "north") & mask, ramp[4])
        paint(cell, outside_strip(mask, "south", 1), kit.shadow)
    else:
        autotile_relief(cell, mask, ramp, kit.shadow, open_sides,
                        notch=corner)
    if kit.style.broken:
        # Echo loses material instead of changing colour: the body hollows out
        # to its frame, and the silhouette still tiles with its neighbours.
        inside = mask & ~mask_border(mask)
        frame = inside & (((CELL_XS + 1) % 8 == 0) | ((CELL_YS + 1) % 8 == 0))
        # Lost material is a recess, so it reads darker than the body it came
        # out of.  The period divides the 16px cell, so the frame lines up
        # across a mass instead of drifting one pixel per cell into a weave.
        paint(cell, frame, mix(ramp[2], ramp[0], 0.50))
        crossing = ((CELL_XS + 1) % 8 == 0) & ((CELL_YS + 1) % 8 == 0)
        paint(cell, frame & crossing, mix(ramp[0], kit.shadow, 0.45))
    return cell


def structure_pattern(
    cell: np.ndarray,
    mask: np.ndarray,
    kit: TileKit,
    rng: random.Random,
    style: str,
) -> None:
    """Material construction for a built surface; shape carries the identity."""
    paint(cell, mask, kit.stone[3])
    if style == "masonry":
        paint(cell, mask & (CELL_YS % 5 == 0), kit.stone[1])
        stagger = ((CELL_XS + (CELL_YS // 5) * 3) % 7) == 0
        paint(cell, mask & stagger, kit.stone[1])
        cluster_texture(cell, rng, (kit.stone[4],), 5, mask=mask, spacing=4)
    elif style == "timber":
        paint(cell, mask & (CELL_XS % 4 == 0), kit.mass[1])
        paint(cell, mask & (CELL_XS % 4 == 1), kit.stone[4])
        paint(cell, mask & (CELL_YS % 7 == 3) & (CELL_XS % 4 != 0), kit.mass[2])
    elif style == "plate":
        paint(cell, mask & (CELL_YS % 6 == 0), kit.stone[1])
        rivets = ((CELL_XS % 5) == 2) & ((CELL_YS % 6) == 3)
        paint(cell, mask & rivets, kit.stone[4])
    elif style == "block":
        paint(cell, mask & ((CELL_XS % 8 == 0) | (CELL_YS % 8 == 0)), kit.stone[0])
        paint(cell, mask & ((CELL_XS % 8 == 1) & (CELL_YS % 8 >= 1)), kit.stone[4])
    elif style == "brick":
        paint(cell, mask & (CELL_YS % 3 == 0), kit.stone[1])
        stagger = ((CELL_XS + (CELL_YS // 3) * 2) % 4) == 0
        paint(cell, mask & stagger & (CELL_YS % 3 != 0), kit.stone[1])
    elif style == "panel":
        paint(cell, mask & ((CELL_XS == 0) | (CELL_YS == 0)), kit.stone[1])
        bolts = mask_disc(3, 3, 1.1) | mask_disc(12, 3, 1.1) | mask_disc(3, 12, 1.1)
        paint(cell, mask & bolts, kit.stone[4])
        paint(cell, mask & (CELL_YS == 8), kit.stone[1])
    elif style == "rock":
        cluster_texture(
            cell, rng, (kit.stone[2], kit.stone[4]), 12, mask=mask, spacing=3
        )
        for _ in range(3):
            pocket = mask_ellipse(
                rng.randrange(2, 14), rng.randrange(2, 14), 2.4, 1.8
            )
            paint(cell, pocket & mask, kit.stone[1])
            paint(cell, mask_side_border(pocket, "north") & pocket & mask,
                  kit.stone[0])
    elif style == "braced":
        paint(cell, mask & (CELL_YS % 5 == 0), kit.stone[1])
        brace = ((CELL_XS + CELL_YS) % 9 <= 1) | ((CELL_XS - CELL_YS) % 9 <= 1)
        paint(cell, mask & brace, kit.mass[2])
        paint(cell, mask & brace & (CELL_YS % 2 == 0), kit.mass[1])
    elif style == "glass":
        # Rootglass panes.  The period divides the 16px cell, so the frame
        # lines up across a wall run instead of drifting one pixel per cell
        # and reading as a woven hatch.
        paint(cell, mask, kit.stone[4])
        paint(cell, mask & ((CELL_XS % 8 == 0) | (CELL_YS % 8 == 0)),
              kit.mass[1])
        paint(cell, mask & ((CELL_XS - CELL_YS) % 8 == 2), kit.accent[2])
    elif style == "riveted":
        paint(cell, mask & (CELL_YS % 4 == 0), kit.stone[1])
        paint(cell, mask & (CELL_XS % 7 == 1) & (CELL_YS % 4 == 2), kit.stone[4])
        paint(cell, mask & (CELL_XS % 7 == 4) & (CELL_YS % 4 == 2), kit.stone[0])
    elif style == "leather":
        paint(cell, mask & (CELL_YS % 3 == 1), kit.mass[2])
        paint(cell, mask & (CELL_YS % 3 == 2), kit.mass[3])
        paint(cell, mask & (CELL_XS % 5 == 2) & (CELL_YS % 3 == 0), kit.stone[4])
    elif style == "frame":
        paint(cell, mask, kit.mass[1])
        lattice = (CELL_XS % 5 <= 1) | (CELL_YS % 5 <= 1)
        paint(cell, mask & lattice, kit.stone[3])
        paint(cell, mask & lattice & ((CELL_XS + CELL_YS) % 5 == 0), kit.stone[4])
    else:
        paint(cell, mask, kit.mass[0])
        seam = (CELL_XS % 7 == 0) | (CELL_YS % 9 == 0)
        paint(cell, mask & seam, kit.stone[2])
        registration = mask_disc(3, 4, 1.4) | mask_disc(11, 12, 1.4)
        paint(cell, mask & registration, kit.accent[1])
    paint(cell, mask_side_border(mask, "north") & mask, kit.stone[4])
    paint(cell, mask_side_border(mask, "south") & mask, kit.stone[0])


def roof_field(cell: np.ndarray, kit: TileKit, rng: random.Random) -> None:
    """Shingled roof plane; the pitch repeats on a period that tiles."""
    paint(cell, mask_all(), kit.mass[3])
    paint(cell, (CELL_XS + CELL_YS) % 4 == 0, kit.mass[2])
    paint(cell, (CELL_XS + CELL_YS) % 8 == 0, kit.mass[4])
    cluster_texture(cell, rng, (kit.mass[1], kit.mass[4]), 6, spacing=4)


def surface_structure(
    kit: TileKit, slot: int, rng: random.Random
) -> np.ndarray:
    """Built pieces: 36-43 solid construction, 44-47 walkable thresholds."""
    name = SURFACE_SLOT_NAMES[slot]
    cell = new_cell(kit.ground[2])
    ground_grain(cell, kit, rng, 5)
    if name == "building_wall":
        structure_pattern(cell, mask_all(), kit, rng, kit.style.structure)
        window = mask_rect(4, 4, 8, 6)
        paint(cell, window, kit.mass[0])
        paint(cell, mask_rect(5, 5, 6, 4), kit.accent[1])
        paint(cell, mask_side_border(window, "north") & window, kit.stone[4])
        paint(cell, mask_rows(BASE_TILE - 1, BASE_TILE), kit.shadow)
        return cell
    if name == "roof_field":
        roof_field(cell, kit, rng)
        return cell
    if name in ("roof_edge_w", "roof_edge_e"):
        west = name.endswith("_w")
        roof_field(cell, kit, rng)
        eave = mask_band("west" if west else "east", 3)
        paint(cell, eave, kit.mass[1])
        paint(cell, mask_band("west" if west else "east", 1),
              kit.mass[4] if west else kit.mass[0])
        paint(cell, mask_rows(0, 2), kit.mass[4])
        paint(cell, mask_rows(0, 1), kit.stone[3])
        return cell
    if name in ("fence_h", "fence_v"):
        cell = new_cell()
        vertical = name.endswith("_v")
        rail = mask_rows(5, 7) if not vertical else mask_cols(5, 7)
        posts = (CELL_XS % 8 == 1) if not vertical else (CELL_YS % 8 == 1)
        post_mask = posts & (
            mask_rows(3, 13) if not vertical else mask_cols(3, 13)
        )
        paint(cell, rail, kit.mass[3])
        paint(cell, post_mask, kit.mass[2])
        paint(cell, mask_side_border(rail, "north") & rail, kit.mass[4])
        paint(cell, shift_mask(post_mask, 1, 0) & ~post_mask & ~rail,
              kit.shadow)
        return cell
    if name in ("rail_h", "rail_v"):
        cell = new_cell()
        vertical = name.endswith("_v")
        sleepers = ((CELL_XS % 4 == 1) & mask_rows(3, 13)) if not vertical \
            else ((CELL_YS % 4 == 1) & mask_cols(3, 13))
        paint(cell, sleepers, kit.mass[2])
        for offset, tone in ((4, kit.stone[4]), (11, kit.stone[3])):
            line = mask_rows(offset, offset + 1) if not vertical \
                else mask_cols(offset, offset + 1)
            paint(cell, line, tone)
        edge = mask_rows(13, 14) if not vertical else mask_cols(13, 14)
        paint(cell, edge & sleepers, kit.shadow)
        return cell
    if name == "door_open":
        structure_pattern(cell, mask_all(), kit, rng, kit.style.structure)
        opening = mask_rect(4, 3, 8, 13)
        paint(cell, opening, kit.mass[0])
        paint(cell, mask_rect(5, 4, 6, 11), kit.shadow)
        paint(cell, mask_side_border(opening, "north") & opening, kit.stone[4])
        paint(cell, mask_rect(4, 14, 8, 2), kit.stone[2])
        return cell
    if name == "doorway":
        structure_pattern(cell, mask_all(), kit, rng, kit.style.structure)
        arch = (mask_disc(8, 7, 4.4) | mask_rect(4, 7, 9, 9)) \
            & mask_rect(3, 2, 10, 14)
        paint(cell, arch, kit.shadow)
        paint(cell, mask_border(arch), kit.stone[1])
        paint(cell, mask_side_border(arch, "north") & arch, kit.stone[4])
        return cell
    if name == "gate_open":
        cell = new_cell(kit.soil[3])
        road_surface(cell, mask_all(), kit, rng)
        for column in (0, 13):
            post = mask_rect(column, 1, 3, 14)
            paint(cell, post, kit.stone[2])
            paint(cell, mask_rect(column, 1, 1, 14), kit.stone[4])
            paint(cell, mask_border(post), kit.stone[0])
        paint(cell, mask_rect(2, 6, 1, 4) | mask_rect(13, 6, 1, 4),
              kit.accent[1])
        return cell
    # 47 porch_step: the laid step in front of a door.
    paint(cell, mask_all(), kit.stone[2])
    paint(cell, mask_rows(0, 3), kit.stone[3])
    paint(cell, mask_rows(3, 4), kit.stone[0])
    paint(cell, mask_rows(4, 9), kit.stone[2])
    paint(cell, mask_rows(9, 10), kit.stone[0])
    paint(cell, mask_rows(10, BASE_TILE), kit.stone[1])
    cluster_texture(cell, rng, (kit.stone[4],), 5, spacing=4)
    return cell


def transition_mask(name: str) -> np.ndarray:
    inset = TRANSITION_INSET
    lane_h = mask_rows(PATH_LOW, PATH_HIGH)
    lane_v = mask_cols(PATH_LOW, PATH_HIGH)
    # Two conventions, one boundary coordinate.
    #
    # 48-59 are AREA pieces and the name says where the OTHER material lies:
    # ``edge_n`` is a road area with ground to its north, ``outer_nw`` has
    # ground to the north AND the west (a convex corner of the road), and
    # ``inner_nw`` has ground only in the north-west diagonal (a concave
    # corner).  60-71 are LANE pieces and the name says which arms connect:
    # ``end_n`` reaches the north edge only, ``junction_t_n`` is a T whose
    # stem points north, ``junction_x`` has all four.
    #
    # Both use TRANSITION_INSET as their only boundary coordinate, so an area
    # edge and a lane side land on the same base pixel and a wide road that
    # narrows to a lane still joins cleanly.
    table = {
        "edge_n": ~mask_band("north", inset),
        "edge_s": ~mask_band("south", inset),
        "edge_w": ~mask_band("west", inset),
        "edge_e": ~mask_band("east", inset),
        "outer_nw": ~mask_corner("nw", inset, inner=True),
        "outer_ne": ~mask_corner("ne", inset, inner=True),
        "outer_sw": ~mask_corner("sw", inset, inner=True),
        "outer_se": ~mask_corner("se", inset, inner=True),
        "inner_nw": ~mask_corner("nw", inset),
        "inner_ne": ~mask_corner("ne", inset),
        "inner_sw": ~mask_corner("sw", inset),
        "inner_se": ~mask_corner("se", inset),
        "end_n": lane_v & mask_rows(0, PATH_HIGH),
        "end_s": lane_v & mask_rows(PATH_LOW, BASE_TILE),
        "end_w": lane_h & mask_cols(0, PATH_HIGH),
        "end_e": lane_h & mask_cols(PATH_LOW, BASE_TILE),
        "junction_t_n": lane_h | (lane_v & mask_rows(0, PATH_HIGH)),
        "junction_t_s": lane_h | (lane_v & mask_rows(PATH_LOW, BASE_TILE)),
        "junction_t_w": lane_v | (lane_h & mask_cols(0, PATH_HIGH)),
        "junction_t_e": lane_v | (lane_h & mask_cols(PATH_LOW, BASE_TILE)),
        "junction_x": lane_h | lane_v,
        "straight_h": lane_h,
        "straight_v": lane_v,
    }
    return table[name]


def surface_transition(
    kit: TileKit, slot: int, rng: random.Random
) -> np.ndarray:
    """One shaped road cell: the region's road material inside the mask."""
    cell = new_cell(kit.ground[2])
    ground_grain(cell, kit, rng, 7)
    name = SURFACE_SLOT_NAMES[slot]
    if name == "special_boundary":
        # A path cell with no path neighbour at all: a laid patch, not a line.
        patch = mask_ellipse(8, 8, 5.6, 5.2)
        road_surface(cell, patch, kit, rng)
        road_edging(cell, patch, kit)
        paint(cell, mask_disc(8, 8, 1.8), kit.stone[3])
        return cell
    mask = transition_mask(name)
    road_surface(cell, mask, kit, rng)
    road_edging(cell, mask, kit)
    skirt = mask_border(~mask) & mask_rect(2, 2, 12, 12)
    cluster_texture(cell, rng, (mix(kit.ground[1], kit.soil[2], 0.5),), 4,
                    mask=skirt, spacing=2, wrap=False)
    return cell


def hazard_field(
    cell: np.ndarray, kit: TileKit, rng: random.Random, motif: str
) -> None:
    """One hazard surface.  The motif comes from the slot, never the region,
    because the room author addresses hazards by name."""
    if motif == "current":
        flat_fill(cell, kit.water[1])
        arc = ((CELL_XS + 2 * CELL_YS) % 8 <= 1)
        paint(cell, arc, kit.water[3])
        paint(cell, arc & (CELL_XS % 4 == 0), kit.accent[2])
        paint(cell, (CELL_YS % 8 == 3), kit.water[0])
    elif motif == "coolant":
        flat_fill(cell, kit.water[2])
        for row in range(0, BASE_TILE, 4):
            offset = (row * 5) % BASE_TILE
            paint(cell, mask_dash(offset, row, 7), kit.water[4])
            paint(cell, mask_dash(offset + 2, row + 1, 4), kit.water[0])
        paint(cell, mask_dash(4, 7, 8) | mask_dash(4, 8, 8), kit.accent[1])
    elif motif == "ember":
        flat_fill(cell, kit.mass[1])
        crack = ((CELL_XS * 2 + CELL_YS) % 8 <= 1) | \
            ((CELL_XS - CELL_YS) % 8 == 0)
        paint(cell, crack, kit.accent[1])
        paint(cell, crack & (CELL_YS % 2 == 0), kit.accent[2])
        cluster_texture(cell, rng, (kit.mass[0],), 5, spacing=4)
    else:
        flat_fill(cell, kit.water[3])
        facet = ((CELL_XS + CELL_YS) % 8 == 0) | ((CELL_XS - CELL_YS) % 8 == 0)
        paint(cell, facet, kit.water[4])
        paint(cell, facet & (CELL_XS % 4 == 0), kit.water[1])
        cluster_texture(cell, rng, (kit.water[2],), 5, spacing=4)
    if kit.style.broken:
        paint(cell, (CELL_XS + CELL_YS * 2) % 11 == 0, kit.shadow)


def surface_water(kit: TileKit, slot: int, rng: random.Random) -> np.ndarray:
    """72-75 water and pit bodies, 76-79 the four named hazard surfaces.

    Water and pit have one body cell and one edge cell each.  With two slots
    the edge cannot carry a direction, so it carries depth instead: the shore
    cell is the shallow reading of the same body and works on every side of a
    pool, which is what keeps a channel or a pond continuous.
    """
    name = SURFACE_SLOT_NAMES[slot]
    cell = new_cell(kit.water[1])
    if name == "water_fill":
        # One value step below the shore, so a small pool reads as one body
        # of water with a deeper middle rather than a hole in a light slab.
        flat_fill(cell, kit.water[1])
        paint(cell, CELL_YS % 4 == 1, kit.water[2])
        paint(cell, CELL_YS % 8 == 5, kit.water[0])
        cluster_texture(cell, rng, (kit.water[3],), 4, spacing=5)
        return cell
    if name == "water_edge":
        flat_fill(cell, kit.water[2])
        paint(cell, (CELL_YS % 4 == 1), kit.water[3])
        cluster_texture(cell, rng, (kit.soil[2], kit.soil[3]), 9, spacing=3)
        cluster_texture(cell, rng, (kit.water[4],), 6, spacing=4)
        return cell
    if name == "pit_fill":
        flat_fill(cell, (0, 0, 0))
        paint(cell, (CELL_XS + CELL_YS) % 8 == 0,
              mix(kit.stone[0], (0, 0, 0), 0.55))
        paint(cell, (CELL_XS - CELL_YS) % 8 == 0,
              mix(kit.stone[1], (0, 0, 0), 0.72))
        cluster_texture(cell, rng, (mix(kit.stone[2], (0, 0, 0), 0.78),), 5,
                        spacing=4)
        return cell
    if name == "pit_edge":
        flat_fill(cell, (0, 0, 0))
        rim = mask_all() & ~mask_rect(2, 3, 12, 12)
        paint(cell, rim, kit.stone[1])
        paint(cell, mask_band("north", 2), kit.stone[3])
        paint(cell, mask_side_border(rim, "south") & rim, kit.stone[0])
        paint(cell, mask_rect(2, 3, 12, 3), mix(kit.shadow, (0, 0, 0), 0.35))
        return cell
    hazard_field(cell, kit, rng, name.split("_", 1)[1])
    return cell


def surface_decor(kit: TileKit, slot: int, rng: random.Random) -> np.ndarray:
    """Non-blocking overlays; these composite over whatever ground is below.

    83 and 87 are the two pieces the author puts in ``decoration_high``, so
    they read as material hanging above the player rather than lying on the
    floor.
    """
    name = SURFACE_SLOT_NAMES[slot]
    cell = new_cell()
    if name == "decor_grass":
        for base_x in (2, 7, 12):
            height = 3 + (base_x % 3)
            paint(cell, mask_rect(base_x, 12 - height, 1, height),
                  kit.ground[4])
            paint(cell, mask_rect(base_x + 1, 13 - height, 1, height - 1),
                  kit.ground[3])
        paint(cell, mask_rect(2, 12, 11, 1), kit.shadow)
    elif name == "decor_debris":
        cluster_texture(cell, rng, (kit.mass[1], kit.mass[3]), 9, spacing=3)
    elif name == "decor_crack":
        for index in range(2):
            crack = jagged_line(
                rng,
                vertical=index == 0,
                position=rng.randrange(3, 13),
                start=rng.randrange(0, 4),
                length=rng.randrange(8, 14),
            )
            paint(cell, crack, kit.shadow)
            paint(cell, shift_mask(crack, 1, 0) & ~crack, kit.stone[3])
    elif name == "decor_canopy":
        # Foliage hanging into the cell from above: dense at the top, broken
        # into leaves at its lower fringe.
        canopy = mask_rows(0, 6)
        for centre_x in (2, 6, 10, 14):
            canopy |= mask_ellipse(centre_x, 6, 3.0, 2.6)
        paint(cell, canopy, kit.mass[2])
        cluster_texture(cell, rng, (kit.mass[1], kit.mass[4]), 10,
                        mask=canopy, spacing=2, wrap=False)
        paint(cell, mask_side_border(canopy, "south") & canopy, kit.mass[0])
        paint(cell, mask_rows(0, 1), kit.mass[3])
    elif name == "decor_sign_mount":
        paint(cell, mask_rect(6, 4, 4, 9), kit.mass[2])
        paint(cell, mask_rect(6, 4, 1, 9), kit.mass[4])
        paint(cell, mask_rect(4, 13, 8, 2), kit.shadow)
    elif name == "decor_scuff":
        # Scuffing is worn ground, so it stays inside the road material's own
        # neighbouring steps instead of printing a light-on-dark stripe.
        scuff_dim, scuff_lift = calm_tones(kit.soil, step=3)
        for offset, length in ((3, 7), (9, 5)):
            scuff = mask_dash(offset, 5 + offset % 3, length) | \
                mask_dash(offset + 1, 6 + offset % 3, length - 2)
            paint(cell, scuff, scuff_dim)
            paint(cell, shift_mask(scuff, 1, 0) & ~scuff, scuff_lift)
    elif name == "decor_pebbles":
        # Loose stone lying in this region's ground, lit by the room's own
        # light: a full-strength masonry swatch on a meadow reads as litter
        # and competes with the pickups the player is meant to find.
        body = mix(kit.ground[2], kit.stone[2], 0.55)
        for _ in range(4):
            stone = mask_ellipse(rng.randrange(2, 14), rng.randrange(2, 14),
                                 1.8, 1.4)
            paint(cell, stone, body)
            paint(cell, mask_side_border(stone, "north") & stone,
                  mix(body, kit.stone[4], 0.45))
    else:
        # 87 decor_overhead: a beam or branch crossing above the lane.
        beam = mask_rows(1, 4)
        paint(cell, beam, kit.mass[2])
        paint(cell, mask_rows(1, 2), kit.mass[4])
        paint(cell, mask_rows(4, 6) & (CELL_XS % 8 < 5), kit.shadow)
        paint(cell, (CELL_XS % 8 == 2) & mask_rows(0, 5), kit.mass[1])
    return cell


def surface_signature(
    cell: np.ndarray, kit: TileKit, rng: random.Random, kind: str
) -> None:
    """The one landmark silhouette that names a region at a glance."""
    before = cell.copy()
    if kind == "pillar":
        body = mask_rect(5, 1, 6, 13)
        paint(cell, body, kit.stone[3])
        paint(cell, mask_rect(5, 1, 1, 13), kit.stone[4])
        paint(cell, mask_rect(4, 13, 8, 3), kit.stone[2])
        paint(cell, mask_rect(6, 3, 4, 3), kit.accent[1])
        paint(cell, mask_border(body), kit.stone[0])
        paint(cell, mask_rect(4, 15, 9, 1), kit.shadow)
    elif kind == "arch":
        arch = mask_disc(8, 10, 7.0) & ~mask_disc(8, 11, 4.0)
        paint(cell, arch & mask_rows(0, 12), kit.mass[2])
        paint(cell, mask_rect(1, 10, 3, 6) | mask_rect(12, 10, 3, 6), kit.mass[2])
        paint(cell, mask_border(arch & mask_rows(0, 12)), kit.mass[0])
        paint(cell, arch & mask_rows(2, 4), kit.mass[4])
    elif kind == "bollard":
        for base_x in (3, 11):
            post = mask_rect(base_x, 4, 3, 9)
            paint(cell, post, kit.stone[2])
            paint(cell, mask_rect(base_x, 4, 1, 9), kit.stone[4])
            paint(cell, mask_rect(base_x - 1, 3, 5, 2), kit.stone[3])
            paint(cell, mask_border(post), kit.stone[0])
        paint(cell, mask_rect(5, 6, 7, 1), kit.mass[2])
    elif kind == "vane":
        paint(cell, mask_rect(7, 5, 2, 11), kit.stone[2])
        blade = ((CELL_XS + CELL_YS) % 5 <= 1) & mask_rect(2, 1, 12, 6)
        paint(cell, blade, kit.stone[4])
        paint(cell, mask_disc(8, 4, 2.0), kit.mass[2])
        paint(cell, mask_rect(5, 14, 6, 2), kit.stone[1])
    elif kind == "mast":
        paint(cell, mask_rect(7, 0, 2, 14), kit.mass[2])
        for row in (2, 6, 10):
            paint(cell, mask_rect(3, row, 10, 1), kit.mass[3])
            paint(cell, mask_rect(3, row + 1, 1, 1), kit.accent[1])
            paint(cell, mask_rect(12, row + 1, 1, 1), kit.accent[1])
        paint(cell, mask_rect(5, 14, 6, 2), kit.stone[1])
    else:
        pylon = ((CELL_XS >= 6 - CELL_YS // 3) & (CELL_XS <= 9 + CELL_YS // 3))
        paint(cell, pylon, kit.stone[2])
        paint(cell, pylon & ((CELL_XS + CELL_YS) % 4 == 0), kit.stone[0])
        paint(cell, mask_rect(6, 0, 4, 3), kit.accent[1])
        paint(cell, mask_rect(7, 0, 2, 2), kit.accent[2])
        paint(cell, mask_border(pylon), kit.stone[0])
    if kit.style.broken:
        # Echo keeps the landmark for recognition and severs it for route.
        body = np.any(cell != before, axis=-1)
        cut = mask_rect(0, rng.randrange(4, 11), BASE_TILE, 2) & body
        paint(cell, cut, kit.shadow)
        paint(cell, mask_side_border(cut, "north") & cut, kit.accent[1])


def surface_animated(
    kit: TileKit, slot: int, rng: random.Random
) -> np.ndarray:
    """Cells the renderer draws per frame, so they never freeze in the cache.

    These are placed as props over an already-drawn scene, so the cell is
    transparent apart from the device itself.
    """
    name = SURFACE_SLOT_NAMES[slot]
    cell = new_cell()
    if name == "anim_water":
        swell = mask_ellipse(8, 8, 6.4, 4.4) & ~mask_ellipse(8, 8, 4.2, 2.6)
        paint(cell, swell, kit.water[3])
        paint(cell, mask_ellipse(8, 8, 3.0, 1.8), kit.water[4])
        paint(cell, mask_side_border(swell, "south") & swell, kit.water[1])
    elif name == "anim_flame":
        paint(cell, mask_ellipse(8, 10, 3.4, 4.8), kit.accent[1])
        paint(cell, mask_ellipse(8, 11, 1.8, 3.0), kit.accent[2])
        paint(cell, mask_ellipse(8, 14, 4.6, 1.6), kit.mass[1])
        paint(cell, mask_rows(15, BASE_TILE) & (CELL_XS % 4 != 0), kit.shadow)
    elif name == "anim_relay":
        plate = mask_rect(2, 4, 12, 10)
        paint(cell, plate, kit.stone[2])
        ring = mask_disc(8, 9, 4.2) & ~mask_disc(8, 9, 2.6)
        paint(cell, ring, kit.accent[1])
        paint(cell, mask_disc(8, 9, 1.4), kit.accent[2])
        paint(cell, mask_border(plate), kit.stone[0])
    elif name == "anim_vent":
        paint(cell, mask_rect(4, 10, 8, 5), kit.stone[1])
        paint(cell, mask_rect(4, 10, 8, 1), kit.stone[4])
        puff = mask_disc(8, 5, 3.6) & ~mask_disc(8, 6, 2.0)
        paint(cell, puff, kit.accent[2])
        paint(cell, mask_border(puff), kit.stone[3])
    elif name == "anim_brazier":
        paint(cell, mask_rect(4, 9, 8, 7), kit.stone[2])
        paint(cell, mask_rect(4, 9, 8, 1), kit.stone[4])
        flame = mask_ellipse(8, 5, 3.2, 4.4)
        paint(cell, flame, kit.accent[1])
        paint(cell, mask_ellipse(8, 6, 1.6, 2.6), kit.accent[2])
        paint(cell, mask_border(flame), kit.mass[0])
    elif name == "anim_machinery":
        wheel = mask_disc(8, 8, 6.6) & ~mask_disc(8, 8, 4.6)
        paint(cell, wheel, kit.mass[2])
        spokes = ((CELL_XS == 7) | (CELL_XS == 8) | (CELL_YS == 7) |
                  (CELL_YS == 8))
        paint(cell, spokes & mask_disc(8, 8, 6.6), kit.mass[3])
        paint(cell, mask_disc(8, 8, 1.8), kit.accent[1])
        paint(cell, mask_border(wheel), kit.mass[0])
    elif name == "anim_beacon":
        paint(cell, mask_rect(5, 5, 6, 11), kit.stone[2])
        paint(cell, mask_rect(5, 5, 1, 11), kit.stone[4])
        beacon = mask_disc(8, 4, 3.4)
        paint(cell, beacon, kit.accent[1])
        paint(cell, mask_disc(8, 4, 1.6), kit.accent[2])
        paint(cell, mask_border(beacon), kit.mass[0])
    else:
        surface_signature(cell, kit, rng, kit.style.signature)
        paint(cell, mask_rect(6, 6, 4, 2), kit.accent[2])
        paint(cell, mask_rect(7, 5, 2, 1), kit.accent[1])
    return cell


def surface_cell_art(page_id: str, region_index: int, slot: int) -> np.ndarray:
    kit = surface_kit(page_id, region_index)
    rng = cell_rng(page_id, kit.band_id, slot, SURFACE_SLOT_NAMES[slot])
    if slot < 8:
        return surface_ground(kit, slot, rng)
    if slot < 20:
        return surface_road(kit, slot, rng)
    if slot < 36:
        return surface_mass(kit, slot, rng)
    if slot < 48:
        return surface_structure(kit, slot, rng)
    if slot < 72:
        return surface_transition(kit, slot, rng)
    if slot < 80:
        return surface_water(kit, slot, rng)
    if slot < 88:
        return surface_decor(kit, slot, rng)
    return surface_animated(kit, slot, rng)


# ---------------------------------------------------------------------------
# Interior families
# ---------------------------------------------------------------------------


def floor_ramp(kit: TileKit, theme: ThemeStyle, *, lane: bool) -> Ramp:
    """The five-step value ramp one interior floor band is drawn from.

    The Null Hearth floor is its own material rather than a variant of the
    theme's ground, so it takes its steps from the dark mass ramp; every other
    theme walks on ground.  Returning one ramp for the whole band is what
    keeps a floor's fill, grain, wear, and stain on the same material: a value
    borrowed from a different ramp is exactly how a quiet floor acquires a
    separately lit swatch.

    A lane is the same floor polished by traffic, so its mid value sits part
    of a step above the chamber's rather than a whole one: two walkable
    materials must not own a stronger value boundary than the room's collision
    does.
    """
    base: Ramp = (
        (kit.mass[0], kit.mass[0], kit.mass[1], kit.mass[2], kit.mass[3])
        if theme.floor == "void" else kit.ground
    )
    if not lane:
        return base
    return (base[0], base[1], mix(base[2], base[3], 0.55), base[3], base[4])


def interior_floor_base(
    cell: np.ndarray,
    kit: TileKit,
    theme: ThemeStyle,
    rng: random.Random,
    *,
    lane: bool = False,
    seam: bool = False,
) -> None:
    """The theme's floor material.  ``lane`` is the trodden reading of the
    same material: chambers use 0-3, the routes through them use 4-7.

    ``seam`` is what carries the material's construction — plank runs, slab
    joints, grate bars, panel lines.  Only the seam variant of each band gets
    it.  ``tools/author_rooms.py`` lays the base variant on roughly three
    quarters of a room's floor, so the ordinary floor of a cave, a lair, or a
    boss arena is a quiet ground with sparse grain, and the construction
    pattern appears as an authored minority rather than as an allover lattice
    printed under everything the player has to read.
    """
    surface = floor_ramp(kit, theme, lane=lane)
    flat_fill(cell, surface[2])
    motif = theme.floor
    dim, lift = calm_tones(surface)
    if motif == "void":
        if seam:
            paint(cell, (CELL_YS % 8 == 0) | (CELL_XS % 12 == 0), lift)
        cluster_texture(cell, rng, (dim, lift), 5, spacing=4)
        return
    if not seam:
        cluster_texture(cell, rng, (dim, lift), 5, spacing=4)
        return
    if motif == "board":
        paint(cell, CELL_YS % 8 == 0, dim)
        paint(cell, (CELL_XS % 9 == 3) & (CELL_YS % 8 != 0), dim)
        paint(cell, CELL_YS % 8 == 1, lift)
    elif motif == "packed":
        cluster_texture(cell, rng, (dim, lift), 9, spacing=3)
    elif motif == "slab":
        paint(cell, (CELL_XS % 8 == 0) | (CELL_YS % 8 == 0), dim)
        paint(cell, (CELL_XS % 8 == 1) & (CELL_YS % 8 == 1), lift)
    elif motif == "loam":
        cluster_texture(
            cell, rng,
            (dim, mix(kit.ground[2], kit.soil[2], 0.30), lift), 9, spacing=3,
        )
    elif motif == "grate":
        paint(cell, CELL_YS % 6 == 0, dim)
        paint(cell, (CELL_YS % 6 == 2) & (CELL_XS % 4 == 0), lift)
    elif motif == "panel":
        paint(cell, (CELL_XS % 8 == 0) | (CELL_YS % 8 == 0), dim)
        paint(cell, mask_disc(4, 3, 1.0) | mask_disc(12, 9, 1.0), lift)
    elif motif == "tile":
        # Four laid tiles per cell: the joint, then one lit lip along the
        # upper edge of each course.  Lipping both axes would put half the
        # cell into the pattern and leave no quiet base tone.
        paint(cell, (CELL_XS % 8 == 0) | (CELL_YS % 8 == 0), dim)
        paint(cell, (CELL_YS % 8 == 1) & (CELL_XS % 8 != 0), lift)
    else:  # poured
        cluster_texture(cell, rng, (lift, dim), 8, spacing=3)


def interior_floor(
    kit: TileKit, theme: ThemeStyle, slot: int, rng: random.Random
) -> np.ndarray:
    """0-3 chamber floor, 4-7 the same floor worn by traffic.

    Within each band: 0/4 quiet base, 1/5 a wear drift, 2/6 the material's
    construction seam, 3/7 a small stain or grit accent.  Nothing in the band
    carries a mark large enough to advertise the tile grid when the same cell
    covers a chamber.
    """
    lane = slot >= 4
    variant = slot % 4
    cell = new_cell()
    interior_floor_base(cell, kit, theme, rng, lane=lane, seam=variant == 2)
    surface = floor_ramp(kit, theme, lane=lane)
    dim, lift = calm_tones(surface)
    if variant == 1:
        # Wear runs off two edges, so a run of these cells merges into one
        # worn area instead of printing a grid of dark blobs.
        paint(cell, mask_ellipse(3, 13, 7.0, 6.0), dim)
        cluster_texture(cell, rng, (dim, lift), 4, spacing=4)
    elif variant == 2:
        cluster_texture(cell, rng, (dim,), 3, spacing=5)
    elif variant == 3:
        if lane:
            cluster_texture(
                cell, rng,
                (mix(surface[2], kit.stone[2], 0.30),
                 mix(surface[2], kit.stone[3], 0.30)), 6, spacing=4,
            )
        else:
            stain = mask_ellipse(10, 6, 4.6, 4.0)
            paint(cell, stain,
                  mix(surface[2], mix(surface[1], kit.accent[0], 0.35), 0.45))
    else:
        cluster_texture(cell, rng, (dim, lift), 4, spacing=5)
    if lane and variant:
        # Traffic polish: one quiet scuffed run, an adjacent step either side
        # of the lane's own value, so a route reads as smoother ground rather
        # than as a painted stripe.  The base lane cell never carries it: that
        # cell covers three quarters of a route, and a mark at a fixed
        # coordinate inside it would print one dashed line per cell row.
        row = 4 + variant * 3
        scuff = mask_dash(rng.randrange(BASE_TILE), row, 9)
        paint(cell, scuff, lift)
        paint(cell, shift_mask(scuff, 1, 0) & ~scuff, dim)
    return cell


def interior_wall(
    kit: TileKit, theme: ThemeStyle, slot: int, rng: random.Random
) -> np.ndarray:
    """One cell of the interior wall autotile, transparent over the floor.

    Same 16 keys and same convention as blocking terrain, so a chamber wall
    is a mass with an interior, not a chain of edge pieces.
    """
    key = AUTOTILE_SLOT_KEYS["interior_wall"][slot]
    cell = new_cell()
    corner = AUTOTILE_CORNERS.get(key)
    open_sides = AUTOTILE_OPEN_SIDES.get(key, ())
    inset = WALL_INSET + 2 if key == "solitary" else WALL_INSET
    mask = autotile_mask(inset, open_sides, corner=corner)
    structure_pattern(cell, mask, kit, rng, theme.wall)
    autotile_relief(cell, mask, kit.stone, kit.shadow, open_sides,
                    face_depth=3, notch=corner)
    if key == "solitary":
        # A free-standing pillar: one more course of shadow so it lifts off
        # the floor instead of reading as a floor plate.
        paint(cell, outside_strip(mask, "south", 2), kit.shadow)
        paint(cell, outside_strip(mask, "east", 1), kit.shadow)
    return cell


def interior_door(
    kit: TileKit, theme: ThemeStyle, slot: int, rng: random.Random
) -> np.ndarray:
    cell = new_cell()
    interior_floor_base(cell, kit, theme, rng)
    frame = mask_all() & ~mask_rect(3, 2, 10, 14)
    structure_pattern(cell, frame, kit, rng, theme.wall)
    leaf = mask_rect(3, 2, 10, 12)
    if slot == 24:
        paint(cell, leaf, kit.shadow)
        paint(cell, mask_rect(3, 2, 10, 1), kit.stone[4])
        paint(cell, mask_rect(3, 14, 10, 2), kit.stone[2])
    elif slot == 25:
        paint(cell, leaf, kit.mass[2])
        paint(cell, leaf & (CELL_XS % 3 == 0), kit.mass[1])
        lock = mask_disc(8, 9, 2.2)
        paint(cell, lock, kit.accent[1])
        paint(cell, mask_rect(7, 9, 2, 3), kit.mass[0])
    elif slot == 26:
        paint(cell, leaf, kit.stone[1])
        seal = ((CELL_XS + CELL_YS) % 4 == 0) & leaf
        paint(cell, seal, kit.accent[0])
        paint(cell, mask_disc(8, 8, 3.0) & ~mask_disc(8, 8, 1.6), kit.accent[2])
    elif slot == 27:
        paint(cell, leaf, kit.mass[1])
        paint(cell, leaf & (CELL_YS % 2 == 0), kit.mass[3])
        paint(cell, mask_rect(3, 7, 10, 1), kit.shadow)
    elif slot == 28:
        paint(cell, leaf, kit.shadow)
        splinter = leaf & ((CELL_XS * 2 + CELL_YS) % 5 <= 1) & mask_rows(2, 9)
        paint(cell, splinter, kit.mass[2])
        paint(cell, mask_rect(3, 2, 10, 1), kit.mass[4])
        cluster_texture(cell, rng, (kit.mass[1],), 5, mask=leaf, spacing=3)
    else:
        paint(cell, leaf, kit.stone[2])
        paint(cell, mask_rect(3, 6, 10, 1), kit.stone[0])
        paint(cell, mask_rect(3, 7, 10, 1), kit.stone[4])
        cluster_texture(cell, rng, (kit.stone[1],), 5, mask=leaf, spacing=3)
    return cell


def interior_hazard(
    kit: TileKit, theme: ThemeStyle, slot: int, rng: random.Random
) -> np.ndarray:
    cell = new_cell()
    interior_floor_base(cell, kit, theme, rng)
    kind = INTERIOR_SLOT_NAMES[slot].split("_", 1)[1]
    if kind == "pit":
        rim = mask_all() & ~mask_rect(2, 2, 12, 13)
        paint(cell, mask_rect(2, 2, 12, 14), kit.shadow)
        paint(cell, mask_rect(3, 3, 10, 12), (0, 0, 0))
        paint(cell, rim, kit.stone[1])
        paint(cell, mask_side_border(rim, "south") & rim, kit.stone[4])
    elif kind == "coolant":
        flat_fill(cell, kit.water[1])
        paint(cell, (CELL_YS % 5 == 1), kit.water[3])
        paint(cell, mask_border(mask_all() & ~mask_rect(1, 1, 14, 14)),
              kit.stone[2])
        cluster_texture(cell, rng, (kit.water[4],), 5, spacing=4)
    elif kind == "rail":
        paint(cell, (CELL_YS >= 5) & (CELL_YS <= 10), kit.mass[1])
        paint(cell, (CELL_YS == 5) | (CELL_YS == 10), kit.stone[4])
        paint(cell, (CELL_XS % 4 == 1) & (CELL_YS >= 6) & (CELL_YS <= 9),
              kit.mass[2])
        paint(cell, (CELL_YS == 7) | (CELL_YS == 8), kit.accent[1])
    elif kind == "current":
        flat_fill(cell, kit.mass[1])
        arc = ((CELL_XS * 2 + CELL_YS) % 7 <= 1)
        paint(cell, arc, kit.accent[1])
        paint(cell, arc & (CELL_YS % 3 == 0), kit.accent[2])
        paint(cell, mask_rows(0, 1) | mask_rows(15, BASE_TILE), kit.stone[1])
    elif kind == "vent":
        paint(cell, mask_rect(2, 2, 12, 12), kit.stone[1])
        paint(cell, mask_rect(2, 2, 12, 12) & (CELL_YS % 3 == 1), kit.shadow)
        paint(cell, mask_rect(4, 4, 8, 8) & (CELL_YS % 3 == 2), kit.accent[1])
        paint(cell, mask_border(mask_rect(2, 2, 12, 12)), kit.stone[3])
    elif kind == "ice":
        flat_fill(cell, kit.water[3])
        facet = ((CELL_XS + CELL_YS) % 5 == 0) | ((CELL_XS - CELL_YS) % 7 == 0)
        paint(cell, facet, kit.water[4])
        paint(cell, facet & (CELL_XS % 3 == 0), kit.water[1])
    elif kind == "signal":
        flat_fill(cell, kit.mass[1])
        ring = mask_disc(8, 8, 6.4) & ~mask_disc(8, 8, 5.0)
        inner = mask_disc(8, 8, 3.4) & ~mask_disc(8, 8, 2.2)
        paint(cell, ring, kit.accent[1])
        paint(cell, inner, kit.accent[2])
        paint(cell, mask_disc(8, 8, 1.2), kit.accent[0])
    else:
        flat_fill(cell, kit.stone[1])
        for base_x in (2, 6, 10, 14):
            spike = (CELL_XS >= base_x - CELL_YS // 4) & (
                CELL_XS <= base_x + CELL_YS // 4
            ) & mask_rows(4, 14)
            paint(cell, spike, kit.stone[3])
            paint(cell, spike & mask_rows(4, 6), kit.stone[4])
        paint(cell, mask_rows(14, BASE_TILE), kit.shadow)
    return cell


def interior_mechanism(
    kit: TileKit, theme: ThemeStyle, slot: int, rng: random.Random
) -> np.ndarray:
    """Fittings sit on the floor, so the cell is transparent around them."""
    cell = new_cell()
    kind = INTERIOR_SLOT_NAMES[slot].split("_", 1)[1]
    if kind == "switch":
        plate = mask_rect(4, 5, 8, 7)
        paint(cell, plate, kit.stone[2])
        paint(cell, mask_border(plate), kit.stone[0])
        paint(cell, mask_rect(6, 7, 4, 3), kit.accent[1])
    elif kind == "plate":
        plate = mask_rect(2, 3, 12, 11)
        paint(cell, plate, kit.stone[1])
        paint(cell, mask_border(plate), kit.stone[3])
        paint(cell, mask_rect(4, 5, 8, 7) & ((CELL_XS + CELL_YS) % 3 == 0),
              kit.stone[4])
    elif kind == "relay":
        column = mask_rect(5, 3, 6, 11)
        paint(cell, column, kit.mass[2])
        paint(cell, mask_rect(5, 3, 1, 11), kit.mass[4])
        paint(cell, mask_rect(6, 5, 4, 4), kit.accent[1])
        paint(cell, mask_rect(7, 6, 2, 2), kit.accent[2])
        paint(cell, mask_border(column), kit.mass[0])
    elif kind == "lever":
        paint(cell, mask_rect(6, 10, 4, 5), kit.stone[2])
        arm = ((CELL_XS - 8) == -(CELL_YS - 10) // 2) & mask_rows(2, 11)
        paint(cell, arm, kit.mass[3])
        paint(cell, mask_disc(5, 3, 2.0), kit.accent[1])
    elif kind == "terminal":
        body = mask_rect(2, 4, 12, 10)
        paint(cell, body, kit.mass[2])
        screen = mask_rect(4, 6, 8, 5)
        paint(cell, screen, kit.accent[0])
        paint(cell, screen & (CELL_YS % 2 == 0), kit.accent[2])
        paint(cell, mask_border(body), kit.mass[0])
    elif kind == "lift":
        cage = mask_all() & ~mask_rect(3, 3, 10, 10)
        paint(cell, cage, kit.mass[2])
        paint(cell, mask_rect(3, 3, 10, 10), kit.stone[1])
        paint(cell, mask_rect(3, 3, 10, 10) & ((CELL_XS + CELL_YS) % 4 == 0),
              kit.stone[3])
        paint(cell, mask_border(cage), kit.mass[0])
    elif kind == "valve":
        wheel = mask_disc(8, 8, 6.0) & ~mask_disc(8, 8, 4.2)
        paint(cell, wheel, kit.stone[3])
        spokes = ((CELL_XS == 7) | (CELL_XS == 8) | (CELL_YS == 7) | (CELL_YS == 8))
        paint(cell, spokes & mask_disc(8, 8, 6.0), kit.stone[2])
        paint(cell, mask_disc(8, 8, 1.8), kit.accent[1])
        paint(cell, mask_border(wheel), kit.stone[0])
    else:
        paint(cell, mask_rect(5, 9, 6, 6), kit.stone[2])
        paint(cell, mask_rect(5, 9, 6, 1), kit.stone[4])
        flame = mask_ellipse(8, 6, 3.0, 4.0)
        paint(cell, flame, kit.accent[1])
        paint(cell, mask_ellipse(8, 7, 1.4, 2.2), kit.accent[2])
        paint(cell, mask_border(flame), kit.mass[0])
    return cell


def interior_decor(
    kit: TileKit, theme: ThemeStyle, slot: int, rng: random.Random
) -> np.ndarray:
    cell = new_cell()
    kind = INTERIOR_SLOT_NAMES[slot].split("_", 1)[1]
    if kind == "crate":
        box = mask_rect(3, 4, 10, 10)
        paint(cell, box, kit.mass[2])
        paint(cell, mask_border(box), kit.mass[0])
        paint(cell, box & ((CELL_XS + CELL_YS) % 9 == 0), kit.mass[4])
        paint(cell, mask_rect(3, 8, 10, 1), kit.mass[1])
        paint(cell, mask_rect(4, 14, 9, 1), kit.shadow)
    elif kind == "barrel":
        body = mask_ellipse(8, 9, 4.6, 6.0)
        paint(cell, body, kit.stone[2])
        paint(cell, body & (CELL_YS % 5 == 0), kit.stone[0])
        paint(cell, body & (CELL_XS == 5), kit.stone[4])
        paint(cell, mask_border(body), kit.mass[0])
    elif kind == "shelf":
        paint(cell, mask_rect(1, 2, 14, 11), kit.mass[2])
        paint(cell, mask_rect(1, 6, 14, 1), kit.mass[0])
        paint(cell, mask_rect(1, 10, 14, 1), kit.mass[0])
        cluster_texture(cell, rng, (kit.accent[1], kit.stone[3]), 8,
                        mask=mask_rect(2, 3, 12, 9), spacing=3, wrap=False)
    elif kind == "pipe":
        paint(cell, mask_rows(5, 9), kit.stone[2])
        paint(cell, mask_rows(5, 6), kit.stone[4])
        paint(cell, mask_rows(8, 9), kit.stone[0])
        paint(cell, (CELL_XS % 7 == 2) & mask_rows(4, 10), kit.stone[1])
    elif kind == "stain":
        stain = mask_ellipse(7, 9, 6.0, 4.6)
        paint(cell, stain, mix(kit.mass[1], kit.accent[0], 0.4))
        paint(cell, mask_border(stain), kit.mass[1])
    elif kind == "banner":
        paint(cell, mask_rect(4, 0, 8, 12), kit.accent[1])
        paint(cell, mask_rect(4, 0, 8, 2), kit.mass[2])
        paint(cell, mask_rect(6, 4, 4, 4), kit.accent[2])
        paint(cell, mask_rect(4, 12, 8, 1), kit.mass[0])
    elif kind == "cable":
        run = ((CELL_YS == 4 + (CELL_XS % 5) // 3) | (CELL_YS == 11 - CELL_XS % 3))
        paint(cell, run, kit.mass[1])
        paint(cell, np.roll(run, -1, axis=0) & ~run, kit.mass[3])
    else:
        board = mask_rect(2, 3, 12, 7)
        paint(cell, board, kit.mass[3])
        paint(cell, mask_border(board), kit.mass[0])
        paint(cell, mask_rect(4, 5, 8, 1), kit.accent[2])
        paint(cell, mask_rect(4, 7, 6, 1), kit.accent[2])
        paint(cell, mask_rect(7, 10, 2, 4), kit.mass[2])
    return cell


def interior_overhead(
    kit: TileKit, theme: ThemeStyle, slot: int, rng: random.Random
) -> np.ndarray:
    cell = new_cell()
    kind = INTERIOR_SLOT_NAMES[slot].split("_", 1)[1]
    if kind == "beam":
        paint(cell, mask_rows(2, 6), kit.mass[2])
        paint(cell, mask_rows(2, 3), kit.mass[4])
        paint(cell, mask_rows(6, 8), kit.shadow)
    elif kind == "arch":
        arch = mask_disc(8, 12, 8.0) & ~mask_disc(8, 13, 5.4)
        paint(cell, arch & mask_rows(0, 12), kit.stone[2])
        paint(cell, mask_border(arch & mask_rows(0, 12)), kit.stone[0])
        paint(cell, arch & mask_rows(1, 3), kit.stone[4])
    elif kind == "canopy":
        paint(cell, mask_rows(0, 7), kit.mass[2])
        paint(cell, mask_rows(0, 7) & ((CELL_XS + CELL_YS) % 4 == 0), kit.mass[3])
        paint(cell, mask_rows(7, 9), kit.shadow)
    elif kind == "duct":
        paint(cell, mask_cols(5, 11), kit.stone[2])
        paint(cell, mask_cols(5, 6), kit.stone[4])
        paint(cell, mask_cols(10, 11), kit.stone[0])
        paint(cell, mask_cols(5, 11) & (CELL_YS % 5 == 0), kit.stone[1])
    elif kind == "smoke":
        for index, radius in enumerate((3.4, 2.6, 1.8)):
            puff = mask_disc(4 + index * 4, 10 - index * 3, radius)
            paint(cell, puff, mix(kit.stone[4], kit.accent[2], 0.25))
            paint(cell, mask_border(puff), kit.stone[3])
    else:
        paint(cell, mask_rows(0, 3), kit.stone[1])
        paint(cell, mask_rows(3, 4), kit.stone[3])
        paint(cell, mask_rows(4, 5) & (CELL_XS % 3 == 0), kit.shadow)
    return cell


def interior_signature(
    kit: TileKit, kind: str, rng: random.Random
) -> np.ndarray:
    """One of twelve site primitives; the theme palette does the rest."""
    cell = new_cell(kit.stone[1])
    if kind == "column":
        body = mask_rect(4, 0, 8, BASE_TILE)
        paint(cell, body, kit.stone[2])
        paint(cell, mask_rect(4, 0, 2, BASE_TILE), kit.stone[4])
        paint(cell, mask_rect(10, 0, 2, BASE_TILE), kit.stone[0])
        paint(cell, mask_rect(3, 2, 10, 2) | mask_rect(3, 12, 10, 2), kit.stone[3])
    elif kind == "arch":
        paint(cell, mask_all(), kit.stone[2])
        opening = mask_disc(8, 11, 6.0) | mask_rect(3, 11, 11, 5)
        paint(cell, opening, kit.shadow)
        paint(cell, mask_border(opening), kit.stone[4])
    elif kind == "basin":
        paint(cell, mask_all(), kit.stone[2])
        bowl = mask_ellipse(8, 8, 6.4, 6.0)
        paint(cell, bowl, kit.water[1])
        paint(cell, bowl & (CELL_YS % 4 == 1), kit.water[3])
        paint(cell, mask_border(bowl), kit.stone[0])
    elif kind == "drum":
        paint(cell, mask_all(), kit.mass[1])
        body = mask_ellipse(8, 8, 6.0, 7.0)
        paint(cell, body, kit.stone[2])
        paint(cell, body & (CELL_YS % 4 == 0), kit.stone[0])
        paint(cell, body & (CELL_XS == 4), kit.stone[4])
        paint(cell, mask_disc(8, 8, 2.0), kit.accent[1])
    elif kind == "grate":
        paint(cell, mask_all(), kit.mass[1])
        paint(cell, CELL_XS % 3 == 0, kit.stone[3])
        paint(cell, CELL_YS % 7 == 0, kit.stone[2])
        paint(cell, mask_border(mask_all() & ~mask_rect(1, 1, 14, 14)),
              kit.stone[4])
    elif kind == "spire":
        paint(cell, mask_all(), kit.mass[1])
        spire = (CELL_XS >= 8 - CELL_YS // 2) & (CELL_XS <= 7 + CELL_YS // 2)
        paint(cell, spire, kit.mass[3])
        paint(cell, spire & ((CELL_XS + CELL_YS) % 4 == 0), kit.accent[1])
        paint(cell, mask_border(spire), kit.mass[0])
    elif kind == "console":
        paint(cell, mask_all(), kit.stone[1])
        desk = mask_rect(1, 5, 14, 9)
        paint(cell, desk, kit.mass[2])
        paint(cell, mask_rect(2, 6, 12, 4), kit.accent[0])
        paint(cell, mask_rect(2, 6, 12, 4) & (CELL_XS % 3 == 0), kit.accent[2])
        paint(cell, mask_border(desk), kit.mass[0])
    elif kind == "channel":
        paint(cell, mask_all(), kit.stone[2])
        trench = mask_cols(4, 12)
        paint(cell, trench, kit.shadow)
        paint(cell, mask_cols(6, 10), kit.accent[0])
        paint(cell, mask_cols(6, 10) & (CELL_YS % 4 == 0), kit.accent[2])
        paint(cell, mask_border(trench), kit.stone[4])
    elif kind == "core":
        paint(cell, mask_all(), kit.mass[1])
        for radius, color in ((6.6, kit.accent[0]), (4.4, kit.accent[1]),
                              (2.2, kit.accent[2])):
            paint(cell, mask_disc(8, 8, radius), color)
        paint(cell, mask_disc(8, 8, 7.4) & ~mask_disc(8, 8, 6.6), kit.mass[0])
    elif kind == "frame":
        paint(cell, mask_all(), kit.shadow)
        lattice = (CELL_XS % 5 <= 1) | (CELL_YS % 5 <= 1)
        paint(cell, lattice, kit.stone[3])
        paint(cell, lattice & ((CELL_XS + CELL_YS) % 6 == 0), kit.stone[4])
    elif kind == "vault":
        paint(cell, mask_all(), kit.stone[2])
        plate = mask_rect(2, 2, 12, 12)
        paint(cell, plate, kit.mass[2])
        paint(cell, mask_border(plate), kit.mass[0])
        paint(cell, mask_disc(8, 8, 4.0) & ~mask_disc(8, 8, 2.4), kit.stone[4])
        paint(cell, mask_disc(8, 8, 1.2), kit.accent[1])
    else:
        paint(cell, mask_all(), kit.mass[1])
        paint(cell, mask_rows(0, 3), kit.stone[2])
        for base_x, length in ((3, 9), (7, 12), (11, 7)):
            paint(cell, mask_rect(base_x, 3, 2, length), kit.stone[3])
            paint(cell, mask_rect(base_x, 3 + length, 2, 2), kit.accent[1])
    cluster_texture(cell, rng, (kit.stone[0], kit.stone[4]), 4, spacing=6)
    return cell


def interior_cell_art(theme_index: int, slot: int) -> np.ndarray:
    kit = interior_kit(theme_index)
    theme = INTERIOR_STYLES[theme_index]
    rng = cell_rng(
        "interiors-lairs", kit.band_id, slot, INTERIOR_SLOT_NAMES[slot]
    )
    if slot < 8:
        return interior_floor(kit, theme, slot, rng)
    if slot < 24:
        return interior_wall(kit, theme, slot, rng)
    if slot < 30:
        return interior_door(kit, theme, slot, rng)
    if slot < 38:
        return interior_hazard(kit, theme, slot, rng)
    if slot < 46:
        return interior_mechanism(kit, theme, slot, rng)
    if slot < 54:
        return interior_decor(kit, theme, slot, rng)
    if slot < 60:
        return interior_overhead(kit, theme, slot, rng)
    return interior_signature(kit, theme.signatures[slot - 60], rng)


# ---------------------------------------------------------------------------
# World props
#
# Every prop in the runtime atlas is authored here on a 32x32 base canvas —
# the exact base form of the atlas's 64x64 logical cell — and expanded once
# with NEAREST, exactly like the three construction-kit pages.  The retained
# generated master at atlases/world-props-master.png is concept material only:
# it was drawn from a three-quarter camera, which the parity contract rejects
# outright, and its chroma key left a magenta matte under several cells.
#
# One projection, shared by all 36 props:
#   * the top surface is the dominant plane;
#   * height is carried by at most a shallow south-facing vertical face, or by
#     a mast/canopy running north from a base that stays on the ground;
#   * light comes from the upper left, so the inside of the north and west
#     lips takes the lit step and the south and east lips the shaded step;
#   * the whole silhouette carries the material's darkest step as a contour,
#     which is what keeps a prop legible over both a pale mesa terrace and
#     dark Echo ash;
#   * one compact hard-edged contact row follows the base, offset away from
#     the light.  Never a soft, blurred, magenta or purple ellipse.
#
# Geometry: src/render.c draws these through lok_draw_foot_sprite, which blits
# the 64x64 cell at (foot_x - 32, foot_y - 60).  The foot anchor is therefore
# logical (32, 60) = base (16, 30): a prop is centred on the base column
# boundary at x = 16 and its lowest art row is base row 29.  Cell order and
# cell size are unchanged, so every authored room index still means the same
# object.
# ---------------------------------------------------------------------------

PROP_CELL = 64
PROP_COLUMNS = 6
PROP_ROWS = 6
PROP_BASE = PROP_CELL // ART_SCALE
PROP_FOOT_X = PROP_BASE // 2
PROP_GROUND_Y = 29
PROP_BODY_BOTTOM = PROP_GROUND_Y - 1

PROP_YS, PROP_XS = np.mgrid[0:PROP_BASE, 0:PROP_BASE]

# Authored prop palette.  The prop atlas is shared by every region, so it
# cannot borrow a region master's ramps the way a kit cell does: it owns one
# fixed ramp per material and always keeps its darkest step for the contour.
WOOD: Ramp = ((36, 24, 16), (72, 48, 28), (112, 76, 44), (148, 104, 60),
              (188, 144, 88))
METAL: Ramp = ((28, 32, 40), (60, 68, 80), (96, 106, 120), (132, 144, 158),
               (180, 192, 206))
STONE: Ramp = ((44, 40, 36), (88, 80, 68), (136, 124, 106), (180, 168, 146),
               (220, 210, 188))
IRON: Ramp = ((20, 22, 26), (44, 48, 56), (72, 78, 88), (104, 112, 124),
              (144, 154, 166))
EMBER: Ramp = ((72, 26, 10), (144, 54, 16), (212, 96, 26), (252, 148, 48),
               (255, 208, 124))
SIGNAL: Ramp = ((12, 42, 52), (24, 84, 100), (40, 132, 152), (84, 192, 208),
                (168, 240, 246))
LEAF: Ramp = ((16, 40, 24), (32, 70, 38), (56, 104, 54), (88, 144, 74),
              (136, 184, 104))
GLASS: Ramp = ((32, 24, 52), (64, 48, 96), (100, 78, 144), (144, 120, 192),
               (196, 180, 236))
FROST: Ramp = ((52, 64, 84), (92, 108, 132), (140, 158, 180), (188, 204, 222),
               (236, 244, 252))
COPPER: Ramp = ((48, 26, 16), (100, 54, 30), (148, 86, 48), (192, 124, 70),
                (228, 170, 108))
CREAM: Ramp = ((60, 52, 44), (116, 104, 88), (172, 158, 134), (212, 200, 176),
               (244, 236, 214))
VOID: Ramp = ((14, 16, 26), (30, 34, 52), (50, 56, 82), (76, 86, 116),
              (120, 134, 170))
SHADE: Color = (26, 24, 34)

# Base-pixel bounds per class, straight from the parity contract's scale
# hierarchy.  Kilix is (20-24)x(24-30) base, so a small prop is unmistakably
# smaller than him and a landmark only just outgrows him.
PROP_SIZE_CLASSES = {
    "small": (12, 20, 12, 24),
    "landmark": (24, 64, 24, 64),
}


def prop_cell() -> np.ndarray:
    return new_cell(extent=PROP_BASE)


def prop_rect(x: int, y: int, width: int, height: int) -> np.ndarray:
    return mask_rect(x, y, width, height, extent=PROP_BASE)


def prop_disc(centre_x: float, centre_y: float, radius: float) -> np.ndarray:
    return mask_disc(centre_x, centre_y, radius, extent=PROP_BASE)


def prop_ellipse(
    centre_x: float, centre_y: float, radius_x: float, radius_y: float
) -> np.ndarray:
    return mask_ellipse(centre_x, centre_y, radius_x, radius_y,
                        extent=PROP_BASE)


def prop_left(width: int) -> int:
    """The left column that centres ``width`` on the foot anchor."""
    return PROP_FOOT_X - width // 2


def chamfer(mask: np.ndarray, size: int = 1) -> np.ndarray:
    """Knock the four corners off a rectangular silhouette.

    A hard 90-degree corner reads as a tile, not an object; one or two pixels
    off each corner is enough to make a crate read as a crate at 1x.
    """
    box = np.argwhere(mask)
    if not len(box):
        return mask
    top, left = box.min(axis=0)
    bottom, right = box.max(axis=0)
    trimmed = mask.copy()
    for corner_y in (top, bottom - size + 1):
        for corner_x in (left, right - size + 1):
            trimmed &= ~prop_rect(int(corner_x), int(corner_y), size, size)
    return trimmed


class PropForm(NamedTuple):
    """The painted planes of one prop member, for the detail pass to clip."""

    body: np.ndarray
    top: np.ndarray
    face: np.ndarray
    core: np.ndarray


def extrude_face(top: np.ndarray, depth: int) -> np.ndarray:
    """The shallow south-facing vertical face under a top surface."""
    edge = mask_side_border(top, "south", outside=False)
    face = np.zeros_like(top)
    for step in range(1, depth + 1):
        face |= shift_mask(edge, step, 0)
    return face & ~top


def prop_contact(cell: np.ndarray, body: np.ndarray) -> None:
    """One compact hard-edged contact row hugging the base of ``body``."""
    below = shift_mask(mask_side_border(body, "south", outside=False), 1, 0)
    mark = below & ~body
    # The lit west side casts the least, so the mark starts one pixel in.
    mark &= shift_mask(mark, 0, 1)
    paint(cell, mark, SHADE)


def prop_plane(
    cell: np.ndarray,
    top: np.ndarray,
    ramp: Ramp,
    *,
    face: int = 3,
    contact: bool = True,
) -> PropForm:
    """Paint one prop member with the atlas's single shared projection."""
    face_mask = extrude_face(top, face) if face > 0 else np.zeros_like(top)
    body = top | face_mask
    contour = mask_border(body, outside=False)
    core = body & ~contour
    paint(cell, top, ramp[3])
    paint(cell, face_mask, ramp[1])
    if core.any():
        inside = top & ~contour
        paint(cell, inner_strip(inside, "south", 1, outside=False), ramp[2])
        paint(cell, inner_strip(inside, "east", 1, outside=False), ramp[2])
        paint(cell, inner_strip(inside, "north", 1, outside=False), ramp[4])
        paint(cell, inner_strip(inside, "west", 1, outside=False), ramp[4])
        paint(cell, contour, ramp[0])
    else:
        # A one or two pixel member has no interior to shade, so it keeps the
        # material's mid step and takes the contour only where light does not
        # reach.
        paint(cell, body, ramp[2])
        paint(cell, mask_side_border(body, "north", outside=False), ramp[3])
        paint(cell, mask_side_border(body, "west", outside=False), ramp[3])
        paint(cell, mask_side_border(body, "south", outside=False), ramp[0])
        paint(cell, mask_side_border(body, "east", outside=False), ramp[0])
    if contact:
        prop_contact(cell, body)
    return PropForm(body, top, face_mask, core)


def shard(centre_x: int, top: int, bottom: int, width: int) -> np.ndarray:
    """A hard-edged tapering shard: brittle growth never draws a curve."""
    mask = np.zeros((PROP_BASE, PROP_BASE), dtype=bool)
    rows = max(1, bottom - top)
    for step in range(rows + 1):
        span = max(1, round(width * (step + 1) / (rows + 1)))
        mask |= prop_rect(centre_x - span // 2, top + step, span, 1)
    return mask


# --- 0-11 interaction props -------------------------------------------------


def prop_supply_chest() -> np.ndarray:
    """0 supply_chest: the ordinary lootable crate, 16x16 base."""
    cell = prop_cell()
    form = prop_plane(cell, chamfer(prop_rect(8, 14, 16, 11)), WOOD, face=4)
    paint(cell, form.top & (PROP_YS % 4 == 2) & form.core, WOOD[2])
    paint(cell, form.top & (PROP_YS % 4 == 3) & form.core, WOOD[4])
    for x in (9, 21):
        paint(cell, prop_rect(x, 15, 2, 2) & form.core, IRON[2])
        paint(cell, prop_rect(x, 22, 2, 2) & form.core, IRON[2])
        paint(cell, prop_rect(x, 15, 2, 1) & form.core, IRON[3])
    paint(cell, prop_rect(9, 23, 14, 1) & form.core, WOOD[1])
    paint(cell, prop_rect(14, 25, 4, 3) & form.core, IRON[2])
    paint(cell, prop_rect(15, 26, 2, 1) & form.core, EMBER[2])
    return cell


def prop_vault_cache() -> np.ndarray:
    """1 vault_cache: a sealed field cache, heavier than a crate."""
    cell = prop_cell()
    form = prop_plane(cell, chamfer(prop_rect(7, 12, 18, 12)), METAL, face=5)
    for x, y in ((9, 14), (22, 14), (9, 21), (22, 21)):
        paint(cell, prop_rect(x, y, 1, 1) & form.core, METAL[4])
    ring = prop_disc(16, 18, 4.2) & ~prop_disc(16, 18, 2.4)
    paint(cell, ring & form.core, SIGNAL[1])
    paint(cell, prop_disc(16, 18, 2.4) & form.core, SIGNAL[0])
    paint(cell, prop_rect(15, 17, 2, 2) & form.core, SIGNAL[3])
    paint(cell, prop_rect(11, 25, 10, 2) & form.core, IRON[1])
    paint(cell, prop_rect(11, 25, 10, 1) & form.core, SIGNAL[2])
    return cell


def circuit_door(opened: bool) -> np.ndarray:
    """2/3 circuit_door_closed / circuit_door_open.

    Top-down: one broad stone frame with two heavier jambs, a threshold step
    in front of it, and the shutter between the jambs.  Closed and open differ
    in silhouette, not only in colour: the leaves retract into the jambs and
    the opening becomes a lit void.
    """
    cell = prop_cell()
    # The head of the wall the door interrupts: one broad coursed top surface.
    head = prop_plane(cell, prop_rect(3, 6, 26, 8), STONE, face=2,
                      contact=False)
    paint(cell, head.top & (PROP_YS % 3 == 1) & head.core, STONE[1])
    paint(cell, head.top & (PROP_XS % 7 == 2) & (PROP_YS % 3 != 1)
          & head.core, STONE[1])
    for left in (3, 23):
        jamb = prop_plane(cell, prop_rect(left, 14, 6, 12), STONE, face=3)
        paint(cell, jamb.top & (PROP_YS % 4 == 1) & jamb.core, STONE[1])
        paint(cell, prop_rect(left + 1, 15, 4, 1) & jamb.core, STONE[4])
        paint(cell, prop_rect(left + 4, 16, 1, 9) & jamb.core, STONE[1])
    leaf = prop_rect(9, 14, 14, 12)
    if opened:
        form = prop_plane(cell, leaf, IRON, face=3)
        paint(cell, prop_rect(11, 16, 10, 10) & form.core, IRON[0])
        for x in (9, 21):
            paint(cell, prop_rect(x, 15, 2, 11) & form.core, METAL[3])
            paint(cell, prop_rect(x, 15, 1, 11) & form.core, METAL[4])
        paint(cell, prop_rect(11, 16, 10, 1) & form.core, SIGNAL[3])
        paint(cell, prop_rect(11, 24, 10, 1) & form.core, SIGNAL[2])
    else:
        form = prop_plane(cell, leaf, METAL, face=3)
        paint(cell, leaf & ((PROP_XS - 9) % 5 == 0) & form.core, METAL[1])
        paint(cell, prop_rect(10, 15, 12, 1) & form.core, METAL[4])
        ring = prop_disc(16, 21, 3.2) & ~prop_disc(16, 21, 1.8)
        paint(cell, ring & form.core, IRON[1])
        paint(cell, prop_disc(16, 21, 1.8) & form.core, IRON[0])
        paint(cell, prop_rect(15, 20, 2, 1) & form.core, EMBER[2])
    return cell


def prop_circuit_door_closed() -> np.ndarray:
    return circuit_door(False)


def prop_circuit_door_open() -> np.ndarray:
    return circuit_door(True)


def prop_brittle_wall_plug() -> np.ndarray:
    """4 brittle_wall_plug: the plug a Cinder Charge opens, crack-clustered."""
    cell = prop_cell()
    plug = (prop_rect(11, 12, 10, 3) | prop_rect(9, 15, 14, 3)
            | prop_rect(7, 18, 18, 5) | prop_rect(10, 23, 12, 3))
    form = prop_plane(cell, plug, GLASS, face=3)
    # Flat facets that follow the stepped outline: copied growth never rounds.
    paint(cell, prop_rect(11, 12, 5, 6) & form.core, GLASS[4])
    paint(cell, prop_rect(16, 13, 6, 5) & form.core, GLASS[2])
    paint(cell, prop_rect(7, 18, 9, 5) & form.core, GLASS[1])
    paint(cell, prop_rect(16, 18, 8, 5) & form.core, GLASS[3])
    paint(cell, prop_rect(10, 23, 12, 2) & form.core, GLASS[1])
    # The clustered triangular cracks are the cue that a charge answers here,
    # so they own the strongest value boundary on the prop.
    star = (prop_rect(15, 14, 2, 12) | prop_rect(9, 19, 14, 2)
            | prop_rect(11, 15, 2, 2) | prop_rect(13, 17, 2, 2)
            | prop_rect(19, 15, 2, 2) | prop_rect(18, 17, 2, 2)
            | prop_rect(12, 23, 2, 2) | prop_rect(19, 23, 2, 2))
    paint(cell, star & form.core, GLASS[0])
    paint(cell, shift_mask(star, -1, 0) & form.core & ~star, GLASS[4])
    return cell


def prop_heavy_push_block() -> np.ndarray:
    """5 heavy_push_block: handholds on the cap, a rail groove at the foot."""
    cell = prop_cell()
    form = prop_plane(cell, chamfer(prop_rect(7, 12, 18, 12)), STONE, face=5)
    paint(cell, form.top & (PROP_XS % 5 == 3) & form.core, STONE[2])
    for x in (8, 21):
        paint(cell, prop_rect(x, 16, 3, 5) & form.core, IRON[2])
        paint(cell, prop_rect(x, 16, 3, 1) & form.core, IRON[4])
        paint(cell, prop_rect(x, 18, 3, 1) & form.core, IRON[0])
    paint(cell, prop_rect(12, 14, 8, 1) & form.core, STONE[4])
    paint(cell, prop_rect(12, 21, 8, 1) & form.core, STONE[1])
    paint(cell, prop_rect(9, 26, 14, 2) & form.core, IRON[1])
    paint(cell, prop_rect(9, 26, 14, 1) & form.core, IRON[3])
    return cell


def relay_beacon(active: bool) -> np.ndarray:
    """6/7 beacon_active / beacon_inactive: the region's relay hearth.

    The bowl, shaft and plinth are identical in both states so the landmark
    stays a spatial memory anchor; only the fire and the bowl's interior
    shape change.
    """
    cell = prop_cell()
    if active:
        paint(cell, prop_rect(14, 2, 4, 3), EMBER[3])
        paint(cell, prop_rect(15, 2, 2, 2), EMBER[4])
        paint(cell, prop_rect(11, 4, 3, 2), EMBER[2])
        paint(cell, prop_rect(18, 4, 3, 2), EMBER[2])
    bowl = prop_plane(cell, prop_disc(16, 10, 6.2), STONE, face=3,
                      contact=False)
    paint(cell, (prop_disc(16, 10, 6.2) & ~prop_disc(16, 10, 4.4))
          & bowl.core, STONE[2])
    if active:
        paint(cell, prop_disc(16, 10, 4.4) & bowl.core, EMBER[1])
        paint(cell, prop_disc(16, 10, 3.0) & bowl.core, EMBER[3])
        paint(cell, prop_disc(16, 10, 1.4) & bowl.core, EMBER[4])
    else:
        paint(cell, prop_disc(16, 10, 4.4) & bowl.core, IRON[1])
        paint(cell, prop_disc(16, 10, 2.6) & bowl.core, IRON[0])
        paint(cell, prop_rect(12, 9, 8, 1) & bowl.core, FROST[1])
    column = prop_plane(cell, prop_rect(11, 16, 10, 6), STONE, face=0,
                        contact=False)
    paint(cell, prop_rect(11, 16, 10, 1) & column.core, STONE[4])
    paint(cell, column.top & (PROP_XS % 4 == 1) & column.core, STONE[1])
    plinth = prop_plane(cell, prop_rect(4, 22, 24, 4), STONE, face=3)
    paint(cell, prop_rect(5, 23, 22, 1) & plinth.core, STONE[4])
    paint(cell, plinth.top & (PROP_XS % 5 == 2) & plinth.core, STONE[1])
    for x in (8, 15, 22):
        paint(cell, prop_rect(x, 27, 2, 1) & plinth.core,
              EMBER[2] if active else FROST[1])
    return cell


def prop_beacon_active() -> np.ndarray:
    return relay_beacon(True)


def prop_beacon_inactive() -> np.ndarray:
    return relay_beacon(False)


def prop_echo_gate() -> np.ndarray:
    """8 echo_gate: two jambs and a cold threshold with registered marks."""
    cell = prop_cell()
    for left in (3, 23):
        jamb = prop_plane(cell, prop_rect(left, 4, 6, 22), STONE, face=3)
        paint(cell, jamb.top & (PROP_YS % 4 == 1) & jamb.core, STONE[1])
        paint(cell, jamb.top & (PROP_XS % 3 == 1) & (PROP_YS % 4 != 1)
              & jamb.core, STONE[1])
        paint(cell, prop_rect(left + 1, 5, 4, 1) & jamb.core, STONE[4])
        paint(cell, prop_rect(left + 2, 8, 2, 2) & jamb.core, GLASS[3])
    slab = prop_plane(cell, prop_rect(9, 14, 14, 12), STONE, face=3)
    paint(cell, prop_rect(10, 15, 12, 1) & slab.core, STONE[4])
    for centre_x, centre_y, outer, inner in ((16, 20, 5.4, 4.2),
                                             (17, 19, 2.8, 1.8)):
        ring = prop_disc(centre_x, centre_y, outer) & ~prop_disc(
            centre_x, centre_y, inner)
        paint(cell, ring & slab.core, GLASS[2])
        paint(cell, ring & (PROP_YS % 3 == 0) & slab.core, GLASS[4])
    return cell


def prop_magline_anchor() -> np.ndarray:
    """9 magline_anchor: dark plate, one bright conductor point, cargo ring."""
    cell = prop_cell()
    form = prop_plane(cell, chamfer(prop_rect(7, 16, 18, 10), 2), IRON,
                      face=3)
    paint(cell, prop_rect(9, 18, 14, 6) & form.core, IRON[1])
    paint(cell, prop_rect(9, 18, 14, 1) & form.core, IRON[3])
    ring = prop_disc(16, 21, 3.6) & ~prop_disc(16, 21, 2.2)
    paint(cell, ring & form.core, METAL[3])
    paint(cell, ring & (PROP_YS >= 22) & form.core, METAL[1])
    paint(cell, prop_disc(16, 21, 2.2) & form.core, SIGNAL[0])
    paint(cell, prop_disc(16, 21, 1.2) & form.core, SIGNAL[3])
    for x in (10, 21):
        paint(cell, prop_rect(x, 19, 2, 4) & form.core, METAL[2])
        paint(cell, prop_rect(x, 19, 2, 1) & form.core, METAL[4])
    paint(cell, prop_rect(9, 25, 14, 1) & form.core, IRON[1])
    return cell


def prop_pressure_switch() -> np.ndarray:
    """10 pressure_switch: a plate set into the floor, so it casts nothing."""
    cell = prop_cell()
    form = prop_plane(cell, chamfer(prop_rect(7, 18, 18, 12), 2), IRON,
                      face=0, contact=False)
    inner = prop_rect(10, 21, 12, 6)
    paint(cell, inner & form.core, METAL[2])
    paint(cell, prop_rect(10, 21, 12, 1) & form.core, METAL[4])
    paint(cell, prop_rect(10, 26, 12, 1) & form.core, METAL[1])
    paint(cell, prop_rect(15, 21, 2, 6) & form.core, SIGNAL[2])
    paint(cell, prop_rect(10, 23, 12, 1) & form.core, SIGNAL[1])
    for x in (8, 23):
        paint(cell, prop_rect(x, 23, 1, 1) & form.core, METAL[4])
    return cell


def prop_relay_terminal() -> np.ndarray:
    """11 relay_terminal: a console under a small relay dish."""
    cell = prop_cell()
    dish = prop_plane(cell, prop_disc(16, 11, 4.6), METAL, face=2,
                      contact=False)
    ring = prop_disc(16, 11, 3.0) & ~prop_disc(16, 11, 1.6)
    paint(cell, ring & dish.core, SIGNAL[1])
    paint(cell, prop_disc(16, 11, 1.6) & dish.core, SIGNAL[3])
    form = prop_plane(cell, prop_rect(6, 15, 20, 11), METAL, face=3)
    paint(cell, prop_rect(8, 17, 16, 5) & form.core, IRON[1])
    paint(cell, prop_rect(9, 18, 14, 1) & form.core, SIGNAL[2])
    paint(cell, prop_rect(9, 20, 10, 1) & form.core, SIGNAL[1])
    paint(cell, prop_rect(7, 16, 18, 1) & form.core, METAL[4])
    for x in (9, 21):
        paint(cell, prop_rect(x, 26, 2, 2) & form.core, EMBER[2])
    return cell


# --- 12-17 settlement props -------------------------------------------------


def prop_town_sign() -> np.ndarray:
    """12 town_sign: a boarded route sign on one post."""
    cell = prop_cell()
    board = prop_plane(cell, prop_rect(9, 10, 14, 7), WOOD, face=2,
                       contact=False)
    paint(cell, prop_rect(11, 12, 10, 3) & board.core, CREAM[3])
    paint(cell, prop_rect(12, 12, 8, 1) & board.core, WOOD[1])
    paint(cell, prop_rect(12, 14, 6, 1) & board.core, WOOD[1])
    post = prop_plane(cell, prop_rect(14, 17, 4, 12), WOOD, face=0)
    paint(cell, prop_rect(15, 18, 1, 10) & post.core, WOOD[4])
    return cell


def prop_shop_sign() -> np.ndarray:
    """13 shop_sign: a hung copper trade plate; a service reads before text."""
    cell = prop_cell()
    plate = prop_plane(cell, prop_disc(16, 12, 6.0), COPPER, face=2,
                       contact=False)
    paint(cell, prop_disc(16, 12, 4.4) & plate.core, COPPER[0])
    # An original hearth mark: a bowl of fire, readable as a silhouette.
    paint(cell, prop_rect(13, 14, 6, 2) & plate.core, CREAM[3])
    paint(cell, prop_rect(14, 11, 4, 3) & plate.core, EMBER[2])
    paint(cell, prop_rect(15, 9, 2, 3) & plate.core, EMBER[3])
    paint(cell, prop_rect(15, 10, 1, 2) & plate.core, EMBER[4])
    prop_plane(cell, prop_rect(15, 17, 2, 3), IRON, face=0, contact=False)
    post = prop_plane(cell, prop_rect(14, 20, 4, 9), WOOD, face=0)
    paint(cell, prop_rect(15, 21, 1, 7) & post.core, WOOD[4])
    return cell


def prop_market_counter() -> np.ndarray:
    """14 market_counter: stock on a back shelf, then the serving counter."""
    cell = prop_cell()
    shelf = prop_plane(cell, prop_rect(2, 6, 28, 5), WOOD, face=2,
                       contact=False)
    for x in (5, 11, 17, 23):
        paint(cell, prop_rect(x, 7, 3, 3) & shelf.core, COPPER[3])
        paint(cell, prop_rect(x, 7, 3, 1) & shelf.core, COPPER[4])
        paint(cell, prop_rect(x + 1, 8, 1, 2) & shelf.core, CREAM[3])
    form = prop_plane(cell, prop_rect(2, 14, 28, 11), CREAM, face=4)
    paint(cell, prop_rect(3, 15, 26, 1) & form.core, CREAM[4])
    paint(cell, prop_rect(3, 23, 26, 1) & form.core, CREAM[1])
    paint(cell, prop_rect(20, 17, 7, 5) & form.core, METAL[2])
    paint(cell, prop_rect(21, 18, 5, 1) & form.core, SIGNAL[2])
    paint(cell, prop_rect(5, 17, 6, 5) & form.core, WOOD[2])
    paint(cell, prop_rect(6, 18, 4, 3) & form.core, EMBER[2])
    paint(cell, prop_rect(3, 26, 26, 2) & (PROP_XS % 6 == 3) & form.core,
          CREAM[1])
    return cell


def prop_forge_anvil() -> np.ndarray:
    """15 forge_anvil: horned iron face on a wood stump."""
    cell = prop_cell()
    anvil = (prop_rect(9, 13, 14, 6) | prop_rect(6, 15, 3, 3)
             | prop_rect(11, 19, 10, 2))
    form = prop_plane(cell, anvil, IRON, face=2, contact=False)
    paint(cell, prop_rect(10, 14, 12, 1) & form.core, IRON[4])
    paint(cell, prop_rect(10, 17, 12, 1) & form.core, IRON[1])
    paint(cell, prop_rect(7, 15, 2, 1) & form.core, IRON[3])
    paint(cell, prop_rect(18, 15, 2, 2) & form.core, IRON[0])
    stump = prop_plane(cell, prop_rect(10, 22, 12, 4), WOOD, face=3)
    paint(cell, prop_rect(11, 23, 10, 1) & stump.core, WOOD[4])
    paint(cell, prop_rect(11, 25, 10, 1) & stump.core, WOOD[1])
    paint(cell, prop_rect(11, 27, 10, 1) & stump.core, WOOD[1])
    return cell


def prop_workshop_bench() -> np.ndarray:
    """16 workshop_bench: planks, a vice, and work laid out on the top."""
    cell = prop_cell()
    bench = prop_rect(6, 14, 20, 12)
    form = prop_plane(cell, bench, WOOD, face=3)
    paint(cell, bench & (PROP_YS % 4 == 1) & form.core, WOOD[2])
    paint(cell, prop_rect(7, 15, 18, 1) & form.core, WOOD[4])
    paint(cell, prop_rect(7, 17, 4, 5) & form.core, IRON[2])
    paint(cell, prop_rect(7, 17, 4, 1) & form.core, IRON[4])
    paint(cell, prop_rect(14, 18, 8, 1) & form.core, METAL[3])
    paint(cell, prop_rect(14, 21, 6, 1) & form.core, METAL[2])
    paint(cell, prop_rect(20, 20, 3, 3) & form.core, EMBER[2])
    return cell


def prop_map_table() -> np.ndarray:
    """17 map_table: a route sheet pinned to a table, read from above."""
    cell = prop_cell()
    form = prop_plane(cell, prop_rect(6, 14, 20, 12), WOOD, face=3)
    paper = prop_rect(8, 16, 16, 8)
    paint(cell, paper & form.core, CREAM[3])
    paint(cell, mask_border(paper, outside=False) & form.core, CREAM[1])
    paint(cell, prop_rect(9, 19, 14, 1) & form.core, SIGNAL[2])
    paint(cell, prop_rect(15, 17, 1, 6) & form.core, SIGNAL[1])
    paint(cell, prop_rect(11, 21, 2, 2) & form.core, EMBER[2])
    paint(cell, prop_rect(19, 17, 2, 2) & form.core, EMBER[3])
    return cell


# --- 18-25 natural and regional props ---------------------------------------


def prop_ember_tree() -> np.ndarray:
    """18 ember_tree: canopy from above, trunk visible only at its south."""
    cell = prop_cell()
    canopy = prop_ellipse(16, 13, 12, 10.5)
    form = prop_plane(cell, canopy, LEAF, face=3, contact=False)
    for x, y in ((7, 10), (12, 5), (18, 6), (21, 11), (9, 17), (18, 18),
                 (13, 12), (23, 16)):
        lump = prop_rect(x, y, 4, 2) | prop_rect(x + 1, y - 1, 2, 1)
        paint(cell, lump & form.core, LEAF[4])
        paint(cell, prop_rect(x, y + 2, 4, 1) & form.core, LEAF[1])
    for x, y in ((10, 13), (20, 9), (14, 19), (22, 20), (6, 15), (16, 6)):
        paint(cell, prop_rect(x, y, 2, 2) & form.core, EMBER[2])
        paint(cell, prop_rect(x, y, 1, 1) & form.core, EMBER[4])
    trunk = prop_plane(cell, prop_rect(14, 22, 4, 4), WOOD, face=3)
    paint(cell, prop_rect(15, 23, 1, 2) & trunk.core, WOOD[4])
    return cell


def prop_sootbloom_mushrooms() -> np.ndarray:
    """19 sootbloom_mushrooms: three caps from above, staggered in depth."""
    cell = prop_cell()
    caps = ((21, 16, 5.0, False), (12, 18, 6.0, False), (16, 24, 3.6, True))
    for centre_x, centre_y, radius, last in caps:
        cap = prop_ellipse(centre_x, centre_y, radius, radius * 0.78)
        form = prop_plane(cell, cap, GLASS, face=2, contact=last)
        paint(cell, prop_ellipse(centre_x - 1, centre_y - 1, radius * 0.52,
                                 radius * 0.34) & form.core, GLASS[4])
        # Gills: the cap reads as a cap once the colour is discarded.
        paint(cell, cap & ((PROP_XS + centre_y) % 3 == 0)
              & (PROP_YS >= centre_y) & form.core, GLASS[1])
        paint(cell, prop_rect(centre_x - 2, centre_y + 1, 4, 1)
              & form.core, CREAM[2])
        paint(cell, prop_rect(centre_x, centre_y - 3, 2, 1)
              & form.core, SIGNAL[3])
    return cell


def prop_glass_thicket_shrub() -> np.ndarray:
    """20 glass_thicket_shrub: brittle copied growth, low and wide."""
    cell = prop_cell()
    for centre_x, top, width in ((10, 16, 5), (14, 13, 6), (19, 15, 6),
                                 (23, 18, 4)):
        form = prop_plane(cell, shard(centre_x, top, 24, width), GLASS,
                          face=0, contact=False)
        paint(cell, prop_rect(centre_x - 1, top + 1, 1, 22 - top) & form.core,
              GLASS[4])
    clump = prop_plane(cell, prop_ellipse(16, 24, 9, 3.0), GLASS, face=2)
    paint(cell, prop_rect(9, 22, 14, 1) & clump.core, GLASS[4])
    paint(cell, prop_ellipse(16, 24, 5, 1.4) & clump.core, GLASS[1])
    return cell


def prop_canal_bollard() -> np.ndarray:
    """21 canal_bollard: mooring post with a rope ring, on an iron pad."""
    cell = prop_cell()
    cap = prop_plane(cell, prop_ellipse(16, 18, 5.0, 4.4), COPPER, face=4,
                     contact=False)
    paint(cell, prop_ellipse(16, 18, 3.4, 2.8) & cap.core, COPPER[1])
    paint(cell, prop_ellipse(16, 17, 2.0, 1.4) & cap.core, COPPER[4])
    # A rope coil turned twice around the post.
    for y in (22, 24):
        paint(cell, prop_rect(11, y, 10, 1) & cap.core, CREAM[3])
        paint(cell, prop_rect(11, y + 1, 10, 1) & cap.core, CREAM[1])
    pad = prop_plane(cell, prop_rect(10, 26, 12, 3), IRON, face=0)
    paint(cell, prop_rect(11, 26, 10, 1) & pad.core, IRON[3])
    return cell


def prop_mesa_wind_vane() -> np.ndarray:
    """22 mesa_wind_vane: three blades on a hub over a ballasted mast."""
    cell = prop_cell()
    blades = (
        prop_rect(15, 2, 2, 6),
        prop_rect(19, 9, 8, 2) | prop_rect(25, 11, 2, 2),
        prop_rect(5, 9, 8, 2) | prop_rect(5, 11, 2, 2),
    )
    for blade in blades:
        form = prop_plane(cell, blade, FROST, face=0, contact=False)
        paint(cell, blade & mask_border(blade, outside=False)
              & (PROP_YS % 2 == 0) & ~form.core, FROST[2])
    hub = prop_plane(cell, prop_disc(16, 8, 3.0), METAL, face=2, contact=False)
    paint(cell, prop_disc(16, 8, 1.4) & hub.core, SIGNAL[3])
    prop_plane(cell, prop_rect(14, 11, 4, 12), METAL, face=0, contact=False)
    base = prop_plane(cell, prop_ellipse(16, 25, 12, 4.0), STONE, face=0)
    paint(cell, prop_ellipse(16, 24, 8, 1.6) & base.core, STONE[4])
    paint(cell, prop_rect(6, 26, 4, 1) & base.core, STONE[1])
    return cell


def prop_rail_signal_mast() -> np.ndarray:
    """23 rail_signal_mast: two arms, one lamp showing, one dark."""
    cell = prop_cell()
    prop_plane(cell, prop_rect(15, 2, 2, 5), METAL, face=0, contact=False)
    for arm in (prop_rect(11, 7, 5, 2), prop_rect(18, 9, 6, 2)):
        prop_plane(cell, arm, IRON, face=0, contact=False)
    west = prop_plane(cell, prop_disc(9, 8, 2.4), IRON, face=2, contact=False)
    paint(cell, prop_disc(9, 8, 1.2) & west.core, IRON[0])
    east = prop_plane(cell, prop_disc(24, 10, 3.0), IRON, face=2,
                      contact=False)
    paint(cell, prop_disc(24, 10, 1.6) & east.core, EMBER[3])
    mast = prop_plane(cell, prop_rect(14, 7, 4, 17), METAL, face=0,
                      contact=False)
    paint(cell, prop_rect(15, 8, 1, 15) & mast.core, METAL[4])
    base = prop_plane(cell, prop_rect(4, 24, 24, 2), IRON, face=3)
    paint(cell, prop_rect(5, 24, 22, 1) & base.core, IRON[3])
    paint(cell, prop_rect(5, 27, 22, 1) & (PROP_XS % 4 == 1) & base.core,
          IRON[3])
    return cell


def prop_frost_antenna_ruin() -> np.ndarray:
    """24 frost_antenna_ruin: a torn dish on a mast that has stopped standing
    straight, half buried in a drift."""
    cell = prop_cell()
    dish = ((prop_disc(12, 9, 6.0) & ~prop_disc(12, 9, 3.4))
            & ~prop_rect(12, 3, 8, 6))
    form = prop_plane(cell, dish, FROST, face=0, contact=False)
    paint(cell, prop_rect(7, 11, 3, 2) & form.core, SIGNAL[3])
    paint(cell, prop_rect(6, 8, 2, 3) & form.core, FROST[4])
    paint(cell, prop_rect(9, 14, 5, 2) & form.core, FROST[1])
    for x, y, width, height in ((11, 11, 4, 6), (13, 16, 4, 5),
                                (14, 20, 5, 4)):
        segment = prop_plane(cell, prop_rect(x, y, width, height), METAL,
                             face=0, contact=False)
        paint(cell, prop_rect(x + 1, y, 1, height) & segment.core, METAL[4])
    mound = prop_plane(cell, prop_ellipse(16, 25, 12, 4.0), FROST, face=0)
    paint(cell, prop_ellipse(16, 24, 8, 1.8) & mound.core, FROST[4])
    for x in (7, 22):
        paint(cell, prop_rect(x, 25, 3, 1) & mound.core, VOID[2])
    return cell


def prop_blackfrost_cluster() -> np.ndarray:
    """25 blackfrost_cluster: tall dark spikes on a pale crust."""
    cell = prop_cell()
    for centre_x, top, width in ((11, 15, 5), (16, 12, 6), (21, 16, 4)):
        form = prop_plane(cell, shard(centre_x, top, 24, width), VOID,
                          face=0, contact=False)
        paint(cell, prop_rect(centre_x - 1, top + 1, 1, 21 - top) & form.core,
              FROST[2])
    crust = prop_plane(cell, prop_ellipse(16, 24, 9, 3.0), FROST, face=2)
    paint(cell, prop_ellipse(16, 23, 5, 1.2) & crust.core, FROST[4])
    paint(cell, prop_rect(11, 25, 3, 1) & crust.core, VOID[1])
    return cell


# --- 26-35 machinery, venue and lair props ----------------------------------


def prop_ceramic_pump() -> np.ndarray:
    """26 ceramic_pump: a ceramic drum with the intake rising to its east."""
    cell = prop_cell()
    pipe = prop_rect(20, 10, 5, 8) | prop_rect(16, 14, 6, 4)
    form = prop_plane(cell, pipe, COPPER, face=0, contact=False)
    paint(cell, prop_rect(21, 11, 1, 6) & form.core, COPPER[4])
    paint(cell, prop_rect(20, 10, 5, 1) & form.core, SIGNAL[3])
    paint(cell, prop_rect(20, 14, 5, 1) & form.core, COPPER[1])
    drum = prop_plane(cell, prop_ellipse(16, 20, 9, 6.0), CREAM, face=3)
    rim = prop_ellipse(16, 20, 9, 6.0) & ~prop_ellipse(16, 20, 6.6, 4.2)
    paint(cell, rim & drum.core, CREAM[2])
    paint(cell, rim & (PROP_YS <= 17) & drum.core, CREAM[4])
    paint(cell, prop_ellipse(16, 20, 6.6, 4.2) & drum.core, CREAM[1])
    paint(cell, prop_ellipse(16, 20, 6.6, 4.2) & (PROP_XS % 5 == 1)
          & drum.core, CREAM[0])
    paint(cell, prop_ellipse(16, 20, 2.6, 1.8) & drum.core, SIGNAL[1])
    paint(cell, prop_rect(15, 19, 2, 2) & drum.core, SIGNAL[3])
    for x, y in ((10, 17), (21, 17), (9, 22), (22, 22), (16, 15)):
        paint(cell, prop_rect(x, y, 1, 1) & drum.core, COPPER[3])
    paint(cell, prop_rect(11, 24, 10, 2) & drum.core, CREAM[1])
    paint(cell, prop_rect(11, 24, 10, 1) & drum.core, CREAM[0])
    return cell


def prop_kiln_furnace() -> np.ndarray:
    """27 kiln_furnace: brick stack, stone apron, ember mouth on the face."""
    cell = prop_cell()
    chimney = prop_plane(cell, prop_rect(13, 2, 6, 8), COPPER, face=0,
                         contact=False)
    paint(cell, prop_rect(14, 2, 4, 2) & chimney.core, IRON[0])
    paint(cell, prop_rect(15, 3, 2, 1) & chimney.core, EMBER[2])
    stack = prop_plane(cell, prop_rect(7, 10, 18, 9), COPPER, face=0,
                       contact=False)
    paint(cell, stack.top & (PROP_YS % 3 == 1) & stack.core, COPPER[1])
    paint(cell, stack.top & (PROP_XS % 6 == 2) & (PROP_YS % 3 != 1)
          & stack.core, COPPER[1])
    apron = prop_plane(cell, prop_rect(3, 19, 26, 6), STONE, face=4)
    paint(cell, prop_rect(4, 20, 24, 1) & apron.core, STONE[4])
    paint(cell, prop_rect(12, 25, 8, 4) & apron.core, EMBER[0])
    paint(cell, prop_rect(13, 26, 6, 2) & apron.core, EMBER[1])
    paint(cell, prop_rect(14, 26, 4, 1) & apron.core, EMBER[3])
    return cell


def prop_rail_cart() -> np.ndarray:
    """28 rail_cart: an open cinder cart standing on a short rail."""
    cell = prop_cell()
    form = prop_plane(cell, prop_rect(6, 12, 20, 9), IRON, face=4)
    paint(cell, prop_rect(7, 13, 18, 1) & form.core, IRON[4])
    paint(cell, prop_rect(9, 14, 14, 6) & form.core, IRON[0])
    heap = (prop_rect(10, 17, 12, 2) | prop_rect(12, 16, 8, 1)
            | prop_rect(14, 15, 4, 1))
    paint(cell, heap & form.core, EMBER[1])
    paint(cell, (prop_rect(12, 16, 6, 1) | prop_rect(14, 15, 3, 1))
          & form.core, EMBER[2])
    paint(cell, prop_rect(15, 15, 1, 1) & form.core, EMBER[3])
    for centre_x in (10, 22):
        wheel = prop_plane(cell, prop_disc(centre_x, 24, 3.4), METAL, face=0,
                           contact=False)
        paint(cell, prop_disc(centre_x, 24, 1.6) & wheel.core, METAL[1])
        paint(cell, prop_rect(centre_x - 2, 22, 2, 1) & wheel.core, METAL[4])
    rail = prop_plane(cell, prop_rect(6, 27, 20, 3), METAL, face=0,
                      contact=False)
    paint(cell, prop_rect(6, 27, 20, 1) & rail.core, METAL[4])
    paint(cell, prop_rect(6, 28, 20, 1) & rail.core, METAL[1])
    return cell


def prop_transit_platform() -> np.ndarray:
    """29 transit_platform: a boarded deck, guard rail, and one step down."""
    cell = prop_cell()
    rail = prop_plane(cell, prop_rect(2, 6, 28, 3), METAL, face=0,
                      contact=False)
    for x in (3, 9, 15, 21, 27):
        paint(cell, prop_rect(x, 6, 1, 3) & rail.core, METAL[4])
    deck = prop_rect(2, 10, 28, 13)
    form = prop_plane(cell, deck, STONE, face=3, contact=False)
    paint(cell, deck & (PROP_XS % 5 == 2) & form.core, STONE[2])
    paint(cell, prop_rect(3, 11, 26, 1) & form.core, STONE[4])
    stripe = prop_rect(3, 21, 26, 2)
    paint(cell, stripe & form.core, EMBER[2])
    paint(cell, stripe & (PROP_XS % 4 < 2) & form.core, IRON[1])
    step = prop_plane(cell, prop_rect(9, 26, 14, 3), STONE, face=0)
    paint(cell, prop_rect(10, 26, 12, 1) & step.core, STONE[4])
    return cell


def prop_range_target() -> np.ndarray:
    """30 range_target: the Ember Range face on a plank stand."""
    cell = prop_cell()
    form = prop_plane(cell, prop_disc(16, 13, 9.6), CREAM, face=0,
                      contact=False)
    paint(cell, prop_disc(16, 13, 7.2) & form.core, EMBER[1])
    paint(cell, prop_disc(16, 13, 5.0) & form.core, CREAM[3])
    paint(cell, prop_disc(16, 13, 2.8) & form.core, EMBER[2])
    paint(cell, prop_disc(16, 13, 1.2) & form.core, EMBER[4])
    prop_plane(cell, prop_rect(14, 22, 4, 4), WOOD, face=0, contact=False)
    base = prop_plane(cell, prop_rect(4, 26, 24, 3), WOOD, face=0)
    paint(cell, prop_rect(5, 26, 22, 1) & base.core, WOOD[4])
    return cell


def prop_occluder_plate() -> np.ndarray:
    """31 occluder_plate: a floor marker that reads by chevron shape alone."""
    cell = prop_cell()
    form = prop_plane(cell, chamfer(prop_rect(7, 18, 18, 12), 2), METAL,
                      face=0, contact=False)
    inner = prop_rect(9, 20, 14, 8)
    paint(cell, inner & form.core, IRON[1])
    paint(cell, mask_border(inner, outside=False) & form.core, METAL[3])
    arrow = (prop_rect(15, 21, 2, 1) | prop_rect(14, 22, 4, 1)
             | prop_rect(12, 23, 8, 1) | prop_rect(15, 24, 2, 4))
    paint(cell, arrow & form.core, SIGNAL[3])
    paint(cell, (prop_rect(11, 25, 3, 1) | prop_rect(18, 25, 3, 1))
          & form.core, SIGNAL[1])
    return cell


def prop_relay_ember_pedestal() -> np.ndarray:
    """32 relay_ember_pedestal: a carried ember on a collared plinth."""
    cell = prop_cell()
    core = prop_plane(cell, prop_disc(16, 10, 4.0), EMBER, face=2,
                      contact=False)
    paint(cell, prop_disc(16, 10, 2.2) & core.core, EMBER[4])
    prop_plane(cell, prop_rect(12, 13, 8, 3), STONE, face=0, contact=False)
    form = prop_plane(cell, prop_rect(8, 16, 16, 8), STONE, face=5)
    paint(cell, prop_rect(9, 17, 14, 1) & form.core, STONE[4])
    paint(cell, prop_rect(9, 22, 14, 1) & form.core, STONE[1])
    for x in (11, 15, 19):
        paint(cell, prop_rect(x, 25, 2, 2) & form.core, SIGNAL[2])
    return cell


def prop_timed_heat_vent() -> np.ndarray:
    """33 timed_heat_vent: a floor grate, flush, with a warning rim."""
    cell = prop_cell()
    form = prop_plane(cell, chamfer(prop_rect(7, 16, 18, 14), 2), IRON,
                      face=0, contact=False)
    grate = prop_rect(10, 19, 12, 8)
    paint(cell, grate & form.core, IRON[0])
    for x in (11, 14, 17, 20):
        paint(cell, prop_rect(x, 19, 2, 8) & form.core, EMBER[1])
        paint(cell, prop_rect(x, 19, 1, 8) & form.core, EMBER[2])
    paint(cell, mask_border(grate, outside=False) & form.core, IRON[3])
    for x in (8, 12, 16, 20):
        paint(cell, prop_rect(x, 17, 2, 1) & form.core, EMBER[3])
    return cell


def prop_circuit_console() -> np.ndarray:
    """34 circuit_console: the Circuit Weave bench, hood and input row."""
    cell = prop_cell()
    hood = prop_plane(cell, prop_rect(7, 10, 18, 5), METAL, face=0,
                      contact=False)
    paint(cell, prop_rect(8, 10, 16, 1) & hood.core, METAL[4])
    paint(cell, prop_rect(9, 12, 14, 2) & hood.core, IRON[1])
    form = prop_plane(cell, prop_rect(6, 15, 20, 11), METAL, face=3)
    screen = prop_rect(9, 17, 14, 5)
    paint(cell, screen & form.core, SIGNAL[0])
    paint(cell, mask_border(screen, outside=False) & form.core, METAL[1])
    paint(cell, prop_rect(10, 17, 12, 1) & form.core, SIGNAL[2])
    paint(cell, prop_rect(10, 19, 8, 1) & form.core, SIGNAL[3])
    paint(cell, prop_rect(14, 19, 1, 3) & form.core, SIGNAL[2])
    for x in (9, 13, 17, 21):
        paint(cell, prop_rect(x, 23, 2, 2) & form.core, EMBER[2])
    return cell


def prop_medal_cabinet() -> np.ndarray:
    """35 medal_cabinet: three awarded medals behind a glazed front."""
    cell = prop_cell()
    crest = prop_plane(cell, prop_rect(12, 8, 8, 4), WOOD, face=0,
                       contact=False)
    paint(cell, prop_rect(15, 9, 2, 2) & crest.core, EMBER[3])
    form = prop_plane(cell, prop_rect(7, 12, 18, 13), WOOD, face=4)
    glazing = prop_rect(9, 14, 14, 8)
    paint(cell, glazing & form.core, SIGNAL[0])
    paint(cell, mask_border(glazing, outside=False) & form.core, WOOD[1])
    paint(cell, prop_rect(10, 15, 12, 1) & form.core, SIGNAL[1])
    for x, ramp in ((11, EMBER), (15, CREAM), (19, COPPER)):
        paint(cell, prop_rect(x, 17, 2, 2) & form.core, ramp[3])
        paint(cell, prop_rect(x, 19, 2, 2) & form.core, ramp[1])
    paint(cell, prop_rect(8, 26, 16, 1) & form.core, WOOD[1])
    return cell


# The builder table is index-locked to PROP_NAMES: src/render.c and
# tools/author_rooms.py both address these cells by index, so a cell's meaning
# may never move.
PROP_BUILDERS: tuple[tuple[str, str, Any], ...] = (
    ("supply_chest", "small", prop_supply_chest),
    ("vault_cache", "small", prop_vault_cache),
    ("circuit_door_closed", "landmark", prop_circuit_door_closed),
    ("circuit_door_open", "landmark", prop_circuit_door_open),
    ("brittle_wall_plug", "small", prop_brittle_wall_plug),
    ("heavy_push_block", "small", prop_heavy_push_block),
    ("beacon_active", "landmark", prop_beacon_active),
    ("beacon_inactive", "landmark", prop_beacon_inactive),
    ("echo_gate", "landmark", prop_echo_gate),
    ("magline_anchor", "small", prop_magline_anchor),
    ("pressure_switch", "small", prop_pressure_switch),
    ("relay_terminal", "small", prop_relay_terminal),
    ("town_sign", "small", prop_town_sign),
    ("shop_sign", "small", prop_shop_sign),
    ("market_counter", "landmark", prop_market_counter),
    ("forge_anvil", "small", prop_forge_anvil),
    ("workshop_bench", "small", prop_workshop_bench),
    ("map_table", "small", prop_map_table),
    ("ember_tree", "landmark", prop_ember_tree),
    ("sootbloom_mushrooms", "small", prop_sootbloom_mushrooms),
    ("glass_thicket_shrub", "small", prop_glass_thicket_shrub),
    ("canal_bollard", "small", prop_canal_bollard),
    ("mesa_wind_vane", "landmark", prop_mesa_wind_vane),
    ("rail_signal_mast", "landmark", prop_rail_signal_mast),
    ("frost_antenna_ruin", "landmark", prop_frost_antenna_ruin),
    ("blackfrost_cluster", "small", prop_blackfrost_cluster),
    ("ceramic_pump", "small", prop_ceramic_pump),
    ("kiln_furnace", "landmark", prop_kiln_furnace),
    ("rail_cart", "small", prop_rail_cart),
    ("transit_platform", "landmark", prop_transit_platform),
    ("range_target", "landmark", prop_range_target),
    ("occluder_plate", "small", prop_occluder_plate),
    ("relay_ember_pedestal", "small", prop_relay_ember_pedestal),
    ("timed_heat_vent", "small", prop_timed_heat_vent),
    ("circuit_console", "small", prop_circuit_console),
    ("medal_cabinet", "small", prop_medal_cabinet),
)

if tuple(entry[0] for entry in PROP_BUILDERS) != PROP_NAMES:
    raise AssertionError("prop builder table does not match PROP_NAMES order")


FIELD_PROPS = ("ember_tree", "sootbloom_mushrooms", "canal_bollard",
               "glass_thicket_shrub", "rail_signal_mast", "frost_antenna_ruin")


def field_prop(sheet: Image.Image, name: str, size_class: str) -> np.ndarray:
    row, col = divmod(FIELD_PROPS.index(name), 3)
    split = round(sheet.height * 0.422)
    crop = sheet.crop((round(col * sheet.width / 3), split if row else 0,
                       round((col + 1) * sheet.width / 3), sheet.height if row else split))
    sprite = trim_alpha(harden_alpha(crop))
    width, height = (26, 28) if size_class == "landmark" else (18, 19)
    sprite = harden_alpha(sprite.resize((width, height), Image.Resampling.LANCZOS))
    sprite = trim_alpha(sprite)
    cell = Image.new("RGBA", (PROP_BASE, PROP_BASE))
    cell.alpha_composite(sprite, ((PROP_BASE - sprite.width) // 2,
                                 PROP_GROUND_Y + 1 - sprite.height))
    return np.asarray(cell)


def compile_field_banks() -> None:
    sheet = Image.open(SOURCE / "props/field-banks.png").convert("RGBA")
    atlas = Image.new("RGBA", (384, 128))
    for region in range(6):
        sprite = fit_sprite(grid_cell(sheet, 3, 2, region % 3, region // 3),
                            64, 64, margin=1, bottom_margin=1)
        atlas.paste(sprite, (region * 64, 0))
        echo = ImageOps.colorize(sprite.convert("L"), "#131728", "#97c5cf")
        echo.putalpha(sprite.getchannel("A"))
        atlas.paste(harden_alpha(echo), (region * 64, 64))
    save_png(atlas, GRAPHICS / "tilesets/field-banks.png")


def compile_prop_atlas() -> dict[str, Any]:
    """Author 36 top-down props and expand each one exactly 2x with NEAREST."""
    output = GRAPHICS / "atlases" / "world-props.png"
    atlas = Image.new(
        "RGBA",
        (PROP_COLUMNS * PROP_CELL, PROP_ROWS * PROP_CELL),
        (0, 0, 0, 0),
    )
    entries: list[dict[str, Any]] = []
    fingerprints: dict[bytes, str] = {}
    sheet = Image.open(SOURCE / "props/field-props.png").convert("RGBA")
    for index, (name, size_class, builder) in enumerate(PROP_BUILDERS):
        cell = field_prop(sheet, name, size_class) if name in FIELD_PROPS else builder()
        if cell.shape != (PROP_BASE, PROP_BASE, 4):
            raise AssertionError(f"{name}: prop is not a {PROP_BASE}px cell")
        alpha = cell[..., 3]
        if not set(np.unique(alpha).tolist()) <= {0, 255}:
            raise AssertionError(f"{name}: prop alpha is not 0 or 255")
        if np.any(cell[alpha == 0, :3]):
            raise AssertionError(f"{name}: transparent RGB is not cleared")
        rows, columns = np.nonzero(alpha)
        if not len(rows):
            raise AssertionError(f"{name}: prop has no visible pixels")
        width = int(columns.max() - columns.min()) + 1
        height = int(rows.max() - rows.min()) + 1
        if int(rows.max()) != PROP_GROUND_Y:
            raise AssertionError(
                f"{name}: base sits on row {int(rows.max())}, not "
                f"{PROP_GROUND_Y}; the 60px foot offset would float it"
            )
        low_w, high_w, low_h, high_h = PROP_SIZE_CLASSES[size_class]
        if not low_w <= width <= high_w or not low_h <= height <= high_h:
            raise AssertionError(
                f"{name}: {width}x{height} base breaks the {size_class} "
                f"bounds ({low_w}-{high_w})x({low_h}-{high_h})"
            )
        fingerprint = cell.tobytes()
        duplicate = fingerprints.get(fingerprint)
        if duplicate is not None:
            raise AssertionError(f"{name}: duplicates {duplicate}")
        fingerprints[fingerprint] = name
        column, row = index % PROP_COLUMNS, index // PROP_COLUMNS
        logical = Image.fromarray(cell, "RGBA").resize(
            (PROP_CELL, PROP_CELL), Image.Resampling.NEAREST
        )
        atlas.paste(logical, (column * PROP_CELL, row * PROP_CELL))
        entries.append(
            {
                "name": name,
                "index": index,
                "column": column,
                "row": row,
                "size_class": size_class,
                "base_width": width,
                "base_height": height,
            }
        )
    save_png(atlas, output)
    return {
        "image": str(output.relative_to(GRAPHICS)),
        "columns": PROP_COLUMNS,
        "rows": PROP_ROWS,
        "cell_width": PROP_CELL,
        "cell_height": PROP_CELL,
        "base_cell": PROP_BASE,
        "foot_anchor": [
            PROP_FOOT_X * ART_SCALE,
            (PROP_GROUND_Y + 1) * ART_SCALE,
        ],
        "entries": entries,
    }


# ---------------------------------------------------------------------------
# Page assembly
# ---------------------------------------------------------------------------


def tile_page_entry(page_id: str, index: int) -> tuple[np.ndarray, str]:
    if page_id == "interiors-lairs":
        band, slot = divmod(index, INTERIOR_SLOTS)
        return (
            interior_cell_art(band, slot),
            f"{THEME_IDS[band]}_{slot:02d}_{INTERIOR_SLOT_NAMES[slot]}",
        )
    band, slot = divmod(index, SURFACE_SLOTS)
    prefix = REGION_IDS[band]
    if page_id == "echo-overworld":
        prefix = f"echo-{prefix}"
    return (
        surface_cell_art(page_id, band, slot),
        f"{prefix}_{slot:02d}_{SURFACE_SLOT_NAMES[slot]}",
    )


def apply_material(cell: np.ndarray, master: Image.Image, page: str, index: int) -> None:
    interior = page == "interiors-lairs"
    band, slot = divmod(index, INTERIOR_SLOTS if interior else SURFACE_SLOTS)
    if interior:
        column = 0 if slot < 8 else 3 if slot < 30 else 5
        if slot >= 38:
            return
    else:
        if slot >= 80:
            return
        column = (0 if slot < 8 else 1 if slot < 20 else 2 if slot < 36 else
                  3 if slot < 48 else 1 if slot < 72 else 4 if slot < 76 else 5)
    tile = grid_cell(master, 6, 6, column, band % 6, inset=4)
    # Offset the sample within a swatch for variants of a shared material.
    side = min(tile.size) // 2
    x = slot * 37 % (tile.width - side)
    y = slot * 23 % (tile.height - side)
    sample = np.asarray(tile.crop((x, y, x + side, y + side)).resize(
        (BASE_TILE, BASE_TILE), Image.Resampling.BOX), dtype=float)
    value = sample.mean(axis=2)
    rgb = cell[..., :3].astype(float)
    if slot < 8:
        # Keep the floor quiet beneath actors. Only mineral inclusions show.
        mask = value > np.percentile(value, 90)
        if page == "hearthside-overworld":
            rgb = rgb * 0.50 + sample.mean(axis=(0, 1)) * 0.50
        rgb[mask] += 12
    else:
        relief = value - np.median(value)
        road = not interior and (8 <= slot < 20 or 48 <= slot < 72)
        rgb += (0.42 if road else 1.15) * relief[..., None]
        if page == "hearthside-overworld":
            rgb = rgb * 0.77 + sample * 0.23
    cell[..., :3] = np.where(cell[..., 3:] > 0, np.clip(rgb, 0, 255), 0)
    if not interior and 48 <= slot < 72:
        name = SURFACE_SLOT_NAMES[slot]
        road_mask = (mask_ellipse(8, 8, 5.6, 5.2) if name == "special_boundary"
                     else transition_mask(name))
        # Exposed corners of path tiles share the neighbouring soil material.
        ground_slot = slot % 8
        ground = surface_cell_art(page, band, ground_slot)
        apply_material(ground, master, page, band * SURFACE_SLOTS + ground_slot)
        cell[~road_mask] = ground[~road_mask]


def compile_tile_page(page_id: str) -> dict[str, Any]:
    """Author 576 base cells and expand each one exactly 2x with NEAREST."""
    output = GRAPHICS / "tilesets" / f"{page_id}.png"
    atlas = Image.new(
        "RGBA", (TILE_PAGE_WIDTH, TILE_PAGE_HEIGHT), (0, 0, 0, 0)
    )
    entries: list[dict[str, Any]] = []
    fingerprints: dict[bytes, str] = {}
    master = Image.open(SOURCE / "terrain-master.png").convert("RGB")
    for index in range(TILE_PAGE_CELLS):
        cell, name = tile_page_entry(page_id, index)
        apply_material(cell, master, page_id, index)
        if cell.shape != (BASE_TILE, BASE_TILE, 4):
            raise AssertionError(f"{page_id}/{name}: cell is not 16x16 RGBA")
        unique = np.unique(cell.reshape(-1, 4), axis=0)
        if len(unique) < 2:
            raise AssertionError(f"{page_id}/{name}: cell is one flat colour")
        fingerprint = cell.tobytes()
        duplicate = fingerprints.get(fingerprint)
        if duplicate is not None:
            raise AssertionError(
                f"{page_id}/{name}: duplicates {duplicate}"
            )
        fingerprints[fingerprint] = name
        column, row = index % TILE_PAGE_COLUMNS, index // TILE_PAGE_COLUMNS
        logical = Image.fromarray(cell, "RGBA").resize(
            (LOGICAL_TILE, LOGICAL_TILE), Image.Resampling.NEAREST
        )
        atlas.paste(logical, (column * LOGICAL_TILE, row * LOGICAL_TILE))
        entries.append(
            {
                "name": name,
                "index": index,
                "column": column,
                "row": row,
            }
        )
    save_png(atlas, output)
    return {
        "image": str(output.relative_to(GRAPHICS)),
        "columns": TILE_PAGE_COLUMNS,
        "rows": TILE_PAGE_ROWS,
        "cell_width": LOGICAL_TILE,
        "cell_height": LOGICAL_TILE,
        "entries": entries,
    }


def slot_records(
    names: tuple[str, ...], bands: tuple[tuple[int, int, str, str], ...]
) -> list[dict[str, Any]]:
    records: list[dict[str, Any]] = []
    for slot, name in enumerate(names):
        family = next(
            (entry for entry in bands if entry[0] <= slot <= entry[1]), None
        )
        if family is None:
            raise AssertionError(f"slot {slot} has no declared family")
        records.append(
            {
                "slot": slot,
                "name": name,
                "family": family[2],
                "collision": family[3],
            }
        )
    return records


def write_kit_layout() -> None:
    """Publish the slot contract the room author and world compiler share."""
    layout = {
        "schema_version": 1,
        "base_tile": BASE_TILE,
        "logical_tile": LOGICAL_TILE,
        "art_scale": ART_SCALE,
        "grid": {
            "columns": TILE_PAGE_COLUMNS,
            "rows": TILE_PAGE_ROWS,
            "cells": TILE_PAGE_CELLS,
        },
        "index_formula": (
            "index = band * band_slots + slot; column = index % 32; "
            "row = index // 32"
        ),
        "pages": [
            {
                "id": "hearthside-overworld",
                "band_kind": "region",
                "band_slots": SURFACE_SLOTS,
                "bands": list(REGION_IDS),
            },
            {
                "id": "echo-overworld",
                "band_kind": "region",
                "band_slots": SURFACE_SLOTS,
                "bands": [f"echo-{region}" for region in REGION_IDS],
            },
            {
                "id": "interiors-lairs",
                "band_kind": "theme",
                "band_slots": INTERIOR_SLOTS,
                "bands": list(THEME_IDS),
            },
        ],
        "surface_slots": slot_records(SURFACE_SLOT_NAMES, SURFACE_SLOT_BANDS),
        "interior_slots": slot_records(
            INTERIOR_SLOT_NAMES, INTERIOR_SLOT_BANDS
        ),
        "geometry": {
            "transition_inset": TRANSITION_INSET,
            "path_low": PATH_LOW,
            "path_high": PATH_HIGH,
            "mass_inset": MASS_INSET,
            "wall_inset": WALL_INSET,
        },
        "autotiles": AUTOTILE_KEYS,
        "transition_convention": (
            "One rule covers every directional slot in this kit: the name "
            "records the side on which the OTHER material lies, never the "
            "side the material itself occupies.  Surface area pieces 48-59: "
            "edge_n is a path with ground to its north, outer_nw has ground "
            "to the north AND the west (a convex corner of the path region), "
            "inner_nw has ground only in the north-west diagonal (a concave "
            f"corner); every boundary sits at base-pixel inset "
            f"{TRANSITION_INSET}.  Surface lane pieces 60-71 name their arms "
            "instead: end_n reaches the north edge only, junction_T_n is a "
            "T whose stem points north, junction_X has four arms, and "
            "special_boundary is an isolated patch; the lane spans base "
            f"pixels {PATH_LOW}..{PATH_HIGH - 1}, the same coordinate, so an "
            "area edge and a lane side meet exactly.  Blocking terrain 20-35 "
            "and interior walls 8-23 use the same naming: the silhouette "
            f"retracts {MASS_INSET} (surface) or {WALL_INSET} (interior) "
            "base pixels on each named side and runs to the cell edge "
            "everywhere else, so a mass is continuous across cells; "
            "outer_* retracts two adjacent sides, inner_* removes only the "
            "named diagonal notch, *_fill is the interior of the mass, "
            "*_ridge_h/v is one cell thick, and mass_solitary / wall_pillar "
            "is a free-standing block.  Both families answer to the same 16 "
            "keys, published under \"autotiles\"."
        ),
    }
    (GRAPHICS / "tilesets" / "kit-layout.json").write_text(
        json.dumps(layout, indent=2) + "\n"
    )


def resize_opaque(source: Path, output: Path, size: tuple[int, int]) -> None:
    image = Image.open(source).convert("RGB")
    fitted = ImageOps.fit(
        image,
        size,
        method=Image.Resampling.LANCZOS,
        centering=(0.5, 0.5),
    )
    save_png(fitted, output)


def compile_wordmark() -> Image.Image:
    master_path = GRAPHICS / "ui" / "legend-of-kilix-wordmark-master.png"
    master = trim_alpha(Image.open(master_path).convert("RGBA"))
    canvas = Image.new("RGBA", (768, 320), (0, 0, 0, 0))
    scale = min(744 / master.width, 296 / master.height)
    size = (max(1, round(master.width * scale)), max(1, round(master.height * scale)))
    wordmark = harden_alpha(master.resize(size, Image.Resampling.LANCZOS))
    canvas.alpha_composite(wordmark, ((768 - size[0]) // 2, (320 - size[1]) // 2))
    save_png(canvas, GRAPHICS / "ui" / "legend-of-kilix-wordmark.png")
    return canvas


def compile_ui_kit() -> None:
    master = Image.open(GRAPHICS / "ui" / "ui-kit-master.png").convert("RGBA")
    kit = harden_alpha(master.resize((768, 512), Image.Resampling.LANCZOS))
    save_png(kit, GRAPHICS / "ui" / "ui-kit.png")


def compile_scenes(wordmark: Image.Image) -> None:
    for layer in ("hearthside", "echo"):
        for source in sorted((SOURCE / "backgrounds" / layer).glob("*.png")):
            resize_opaque(
                source,
                GRAPHICS / "backgrounds" / layer / source.name,
                (1280, 800),
            )
    for source in sorted((SOURCE / "backgrounds" / "minigames").glob("*.png")):
        resize_opaque(
            source,
            GRAPHICS / "backgrounds" / "minigames" / source.name,
            (512, 352),
        )
    for name in ("hearthside-world-map", "echo-world-map"):
        resize_opaque(
            SOURCE / "maps" / f"{name}-master.png",
            GRAPHICS / "maps" / f"{name}.png",
            (512, 352),
        )
    resize_opaque(
        SOURCE / "title" / "title-background-master.png",
        GRAPHICS / "backgrounds" / "title-background.png",
        (1280, 800),
    )
    background = Image.open(
        GRAPHICS / "backgrounds" / "title-background.png"
    ).convert("RGBA")
    logo = wordmark.resize((691, 288), Image.Resampling.LANCZOS)
    background.alpha_composite(logo, (34, 28))
    save_png(background.convert("RGB"), GRAPHICS / "backgrounds" / "title-screen.png")


def prune_retired_outputs() -> None:
    """Drop asset families the authored-room rebuild retired.

    The twelve full-screen regional playfields are no longer gameplay art: a
    single texture cannot express boundaries, blockers, or landmarks, and the
    Echo plate was a palette-only conversion.  Their Hearthside masters stay
    under ``source/backgrounds/playable`` as concept and palette material.
    """
    shutil.rmtree(GRAPHICS / "backgrounds" / "playable", ignore_errors=True)


def compile_cinematics() -> None:
    entries: list[dict[str, Any]] = []
    for order, scene in enumerate(CINEMATIC_SCENES, start=1):
        output = GRAPHICS / "cinematics" / f"{scene['file']}.png"
        resize_opaque(
            SOURCE / "cinematics" / f"{scene['file']}-master.png",
            output,
            (1280, 800),
        )
        entries.append(
            {
                "id": scene["id"],
                "order": order,
                "image": str(output.relative_to(GRAPHICS)),
                "width": 1280,
                "height": 800,
                "trigger_text_id": scene["trigger_text_id"],
                "story_beat": scene["story_beat"],
            }
        )
    index = {
        "schema_version": 1,
        "canvas": {"width": 1280, "height": 800},
        "scenes": entries,
    }
    (GRAPHICS / "cinematics" / "index.json").write_text(
        json.dumps(index, indent=2) + "\n"
    )


def compile_contact_sheet() -> None:
    entries = [
        ("Title", GRAPHICS / "backgrounds" / "title-screen.png"),
        ("Hearthside map", GRAPHICS / "maps" / "hearthside-world-map.png"),
        ("Echo map", GRAPHICS / "maps" / "echo-world-map.png"),
        ("Kilix atlas", GRAPHICS / "atlases" / "player.png"),
        ("NPCs", GRAPHICS / "atlases" / "npcs.png"),
        ("Enemies", GRAPHICS / "atlases" / "enemies.png"),
        ("Bosses", GRAPHICS / "atlases" / "bosses.png"),
        ("Items", GRAPHICS / "atlases" / "items.png"),
        ("World props", GRAPHICS / "atlases" / "world-props.png"),
        ("Effects", GRAPHICS / "effects" / "vfx.png"),
        ("Portraits", GRAPHICS / "portraits" / "dialogue-portraits.png"),
        ("UI kit", GRAPHICS / "ui" / "ui-kit.png"),
        ("Hearth tiles", GRAPHICS / "tilesets" / "hearthside-overworld.png"),
        ("Echo tiles", GRAPHICS / "tilesets" / "echo-overworld.png"),
        ("Lair tiles", GRAPHICS / "tilesets" / "interiors-lairs.png"),
        ("Circuit pieces", GRAPHICS / "atlases" / "minigames" / "circuit-pieces.png"),
        ("Ember Range", GRAPHICS / "backgrounds" / "minigames" / "ember-range.png"),
        ("Relay Run", GRAPHICS / "backgrounds" / "minigames" / "relay-run.png"),
        ("Circuit Weave", GRAPHICS / "backgrounds" / "minigames" / "circuit-weave.png"),
        ("Kilix model", GRAPHICS / "models" / "kilix-model-sheet.png"),
        ("Embercross", GRAPHICS / "backgrounds" / "hearthside" / "embercross-basin.png"),
        ("Echo Embercross", GRAPHICS / "backgrounds" / "echo" / "embercross-basin.png"),
        ("Sootbloom", GRAPHICS / "backgrounds" / "hearthside" / "sootbloom-canopy.png"),
        ("Echo Sootbloom", GRAPHICS / "backgrounds" / "echo" / "sootbloom-canopy.png"),
        ("Copperwash", GRAPHICS / "backgrounds" / "hearthside" / "copperwash-delta.png"),
        ("Glasswind", GRAPHICS / "backgrounds" / "hearthside" / "glasswind-mesa.png"),
        ("Cinderrail", GRAPHICS / "backgrounds" / "hearthside" / "cinderrail-barrens.png"),
        ("Frostline", GRAPHICS / "backgrounds" / "hearthside" / "frostline-crown.png"),
    ]
    columns, cell_width, cell_height = 4, 320, 220
    rows = math.ceil(len(entries) / columns)
    sheet = Image.new("RGB", (columns * cell_width, rows * cell_height), (9, 13, 20))
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.load_default()
    for index, (label, path) in enumerate(entries):
        column, row = index % columns, index // columns
        x, y = column * cell_width, row * cell_height
        image = Image.open(path).convert("RGBA")
        preview = ImageOps.contain(image, (cell_width - 16, cell_height - 34), Image.Resampling.LANCZOS)
        plate = Image.new("RGBA", preview.size, (20, 28, 38, 255))
        plate.alpha_composite(preview)
        sheet.paste(plate.convert("RGB"), (x + (cell_width - plate.width) // 2, y + 24))
        draw.text((x + 8, y + 7), label, fill=(255, 218, 145), font=font)
    save_png(sheet, GRAPHICS / "previews" / "graphics-contact-sheet.png")


def checkerboard(size: tuple[int, int]) -> Image.Image:
    """Neutral backdrop so a reviewer can see which kit cells are overlays."""
    width, height = size
    ys, xs = np.mgrid[0:height, 0:width]
    tint = ((xs // 8 + ys // 8) % 2).astype(np.uint8)
    board = np.zeros((height, width, 4), dtype=np.uint8)
    board[..., 0] = 26 + tint * 12
    board[..., 1] = 29 + tint * 13
    board[..., 2] = 36 + tint * 14
    board[..., 3] = 255
    return Image.fromarray(board, "RGBA")


def compile_tile_kit_contact_sheet() -> None:
    """Review sheet: every kit page at 1x base and at 2x logical scale."""
    pages = [
        (page_id, GRAPHICS / "tilesets" / f"{page_id}.png")
        for page_id in TILE_PAGE_IDS
    ]
    gutter, margin = 168, 16
    base_height = TILE_PAGE_HEIGHT // ART_SCALE
    block_height = 26 + 16 + base_height + 20 + TILE_PAGE_HEIGHT + 24
    sheet = Image.new(
        "RGB",
        (
            margin * 2 + gutter + TILE_PAGE_WIDTH,
            margin + block_height * len(pages),
        ),
        (9, 13, 20),
    )
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.load_default()
    for page_index, (page_id, path) in enumerate(pages):
        interiors = page_id == "interiors-lairs"
        bands = THEME_IDS if interiors else REGION_IDS
        band_rows = 2 if interiors else 3
        slots = INTERIOR_SLOTS if interiors else SURFACE_SLOTS
        page = Image.open(path).convert("RGBA")
        flat = Image.alpha_composite(checkerboard(page.size), page)
        base = flat.resize(
            (TILE_PAGE_WIDTH // ART_SCALE, base_height),
            Image.Resampling.NEAREST,
        )
        top = margin + page_index * block_height
        left = margin + gutter
        draw.text(
            (margin, top),
            f"{page_id}  {TILE_PAGE_COLUMNS}x{TILE_PAGE_ROWS} cells  "
            f"{len(bands)} bands x {slots} slots",
            fill=(255, 218, 145),
            font=font,
        )
        draw.text((margin, top + 26), "1x base", fill=(150, 178, 200), font=font)
        sheet.paste(base.convert("RGB"), (left, top + 26))
        logical_top = top + 26 + base_height + 20
        draw.text(
            (margin, logical_top - 14),
            "2x logical",
            fill=(150, 178, 200),
            font=font,
        )
        sheet.paste(flat.convert("RGB"), (left, logical_top))
        for band_index, band_id in enumerate(bands):
            band_top = logical_top + band_index * band_rows * LOGICAL_TILE
            draw.text(
                (margin, band_top + 4),
                f"{band_index} {band_id}",
                fill=(196, 208, 222),
                font=font,
            )
            draw.line(
                (
                    left,
                    band_top,
                    left + TILE_PAGE_WIDTH - 1,
                    band_top,
                ),
                fill=(255, 218, 145),
            )
    save_png(sheet, GRAPHICS / "previews" / "tile-kits-contact-sheet.png")


def compile_cinematic_contact_sheet() -> None:
    columns, cell_width, cell_height = 2, 640, 420
    rows = math.ceil(len(CINEMATIC_SCENES) / columns)
    sheet = Image.new(
        "RGB",
        (columns * cell_width, rows * cell_height),
        (9, 13, 20),
    )
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.load_default()
    for index, scene in enumerate(CINEMATIC_SCENES):
        column, row = index % columns, index // columns
        x, y = column * cell_width, row * cell_height
        path = GRAPHICS / "cinematics" / f"{scene['file']}.png"
        image = Image.open(path).convert("RGB")
        preview = ImageOps.contain(
            image,
            (cell_width - 16, cell_height - 34),
            Image.Resampling.LANCZOS,
        )
        sheet.paste(
            preview,
            (x + (cell_width - preview.width) // 2, y + 24),
        )
        draw.text(
            (x + 8, y + 7),
            f"{index + 1:02d} {scene['id']}",
            fill=(255, 218, 145),
            font=font,
        )
    save_png(
        sheet,
        GRAPHICS / "previews" / "cinematics-contact-sheet.png",
    )


def image_record(path: Path, role: str, alpha_required: bool) -> dict[str, Any]:
    with Image.open(path) as image:
        return {
            "path": str(path.relative_to(ROOT)),
            "role": role,
            "width": image.width,
            "height": image.height,
            "mode": image.mode,
            "alpha_required": alpha_required,
            "sha256": sha256(path),
        }


def compile_runtime_bundle() -> dict[str, Any]:
    records: list[dict[str, Any]] = []
    magic = b"LOKRGBA1"

    for name, source in RUNTIME_BUNDLE_SPECS:
        image = Image.open(source).convert("RGBA")
        payload = image.tobytes()
        output = GRAPHICS / "runtime" / f"{name}.lokrgba"
        ensure_parent(output)
        output.write_bytes(
            magic + struct.pack("<II", image.width, image.height) + payload
        )
        records.append(
            {
                "name": name,
                "path": str(output.relative_to(ROOT)),
                "source": str(source.relative_to(ROOT)),
                "format": "LOKRGBA1",
                "pixel_format": "straight-alpha RGBA8",
                "width": image.width,
                "height": image.height,
                "stride": image.width * 4,
                "header_bytes": 16,
                "payload_bytes": len(payload),
                "sha256": sha256(output),
                "source_sha256": sha256(source),
            }
        )

    bundle = {
        "schema_version": 1,
        "format": "LOKRGBA1",
        "byte_order": "little-endian",
        "pixel_format": "straight-alpha RGBA8",
        "packages": records,
    }
    (GRAPHICS / "runtime" / "index.json").write_text(
        json.dumps(bundle, indent=2) + "\n"
    )
    return bundle


def write_manifest(
    atlas_index: dict[str, Any], renderer_bundle: dict[str, Any]
) -> None:
    runtime_specs: list[tuple[Path, str, bool]] = [
        (GRAPHICS / "tilesets/field-banks.png", "regional bank silhouettes", True),
        (GRAPHICS / "atlases" / "player.png", "player animation atlas", True),
        (GRAPHICS / "atlases" / "npcs.png", "NPC atlas", True),
        (GRAPHICS / "atlases" / "enemies.png", "enemy and elite atlas", True),
        (GRAPHICS / "atlases" / "bosses.png", "boss atlas", True),
        (GRAPHICS / "atlases" / "items.png", "item icon atlas", True),
        (GRAPHICS / "atlases" / "world-props.png", "world prop atlas", True),
        (GRAPHICS / "atlases" / "minigames" / "circuit-pieces.png", "Circuit Weave pieces", True),
        (GRAPHICS / "effects" / "vfx.png", "visual-effects atlas", True),
        (GRAPHICS / "portraits" / "dialogue-portraits.png", "dialogue portraits", True),
        (GRAPHICS / "ui" / "ui-kit.png", "HUD and menu component sheet", True),
        (GRAPHICS / "ui" / "legend-of-kilix-wordmark.png", "title wordmark", True),
        (GRAPHICS / "models" / "kilix-model-sheet.png", "Kilix model reference", True),
    ]
    runtime_specs.extend(
        (
            GRAPHICS / "tilesets" / f"{name}.png",
            f"{name} construction kit",
            True,
        )
        for name in TILE_PAGE_IDS
    )
    runtime_specs.extend(
        (GRAPHICS / "maps" / f"{name}-world-map.png", f"{name} world map", False)
        for name in ("hearthside", "echo")
    )
    runtime_specs.extend(
        (path, f"{path.stem} {path.parent.name} regional landscape", False)
        for layer in ("hearthside", "echo")
        for path in sorted((GRAPHICS / "backgrounds" / layer).glob("*.png"))
    )
    runtime_specs.extend(
        (path, f"{path.stem} minigame playfield", False)
        for path in sorted((GRAPHICS / "backgrounds" / "minigames").glob("*.png"))
    )
    runtime_specs.extend(
        (GRAPHICS / "backgrounds" / name, role, False)
        for name, role in (
            ("title-background.png", "title background without wordmark"),
            ("title-screen.png", "composited title screen"),
        )
    )
    runtime_specs.extend(
        (
            GRAPHICS / "cinematics" / f"{scene['file']}.png",
            f"cinematic scene: {scene['story_beat']}",
            False,
        )
        for scene in CINEMATIC_SCENES
    )

    source_paths = sorted(
        set(SOURCE.rglob("*.png"))
        | set(GRAPHICS.glob("**/*-master.png"))
    )
    shared_runtime_atlases = [
        {
            "id": asset_id,
            "path": path,
            "alpha_required": alpha_required,
            "grid": {
                "columns": columns,
                "rows": rows,
                "width": width,
                "height": height,
                "cell_width": width // columns,
                "cell_height": height // rows,
            },
        }
        for (
            asset_id,
            path,
            alpha_required,
            columns,
            rows,
            width,
            height,
        ) in (
            ("field-banks", "assets/graphics/tilesets/field-banks.png", True, 6, 2, 384, 128),
            (
                "player",
                "assets/graphics/atlases/player.png",
                True,
                16,
                8,
                1024,
                512,
            ),
            (
                "hearthside-overworld",
                "assets/graphics/tilesets/hearthside-overworld.png",
                True,
                TILE_PAGE_COLUMNS,
                TILE_PAGE_ROWS,
                TILE_PAGE_WIDTH,
                TILE_PAGE_HEIGHT,
            ),
            (
                "echo-overworld",
                "assets/graphics/tilesets/echo-overworld.png",
                True,
                TILE_PAGE_COLUMNS,
                TILE_PAGE_ROWS,
                TILE_PAGE_WIDTH,
                TILE_PAGE_HEIGHT,
            ),
            (
                "interiors-lairs",
                "assets/graphics/tilesets/interiors-lairs.png",
                True,
                TILE_PAGE_COLUMNS,
                TILE_PAGE_ROWS,
                TILE_PAGE_WIDTH,
                TILE_PAGE_HEIGHT,
            ),
            (
                "world-props",
                "assets/graphics/atlases/world-props.png",
                True,
                6,
                6,
                384,
                384,
            ),
            (
                "npcs",
                "assets/graphics/atlases/npcs.png",
                True,
                4,
                16,
                256,
                1024,
            ),
            (
                "enemies",
                "assets/graphics/atlases/enemies.png",
                True,
                6,
                28,
                384,
                1792,
            ),
            (
                "bosses",
                "assets/graphics/atlases/bosses.png",
                True,
                3,
                2,
                576,
                384,
            ),
            (
                "items",
                "assets/graphics/atlases/items.png",
                True,
                8,
                6,
                256,
                192,
            ),
            (
                "vfx",
                "assets/graphics/effects/vfx.png",
                True,
                8,
                6,
                512,
                384,
            ),
            (
                "portraits",
                "assets/graphics/portraits/dialogue-portraits.png",
                True,
                4,
                3,
                384,
                288,
            ),
        )
    ]
    manifest = {
        "schema_version": 1,
        "game": "legend-of-kilix",
        "atlases": shared_runtime_atlases,
        "bitmaps": [],
        "art_direction": "original native-2x Kilix pixel art",
        "clean_room": {
            "commercial_reference_images_used_as_generation_inputs": False,
            "inputs": [
                "Kilix Rancher original character art",
                "Kilix JPAK original screenshot",
                "Super Kilix original screenshot",
                "Kilix-owned firekitten brand mark",
                "Legend of Kilix written scope and original generated masters",
            ],
        },
        "counts": {
            "player_frames": 128,
            "npcs": len(NPC_NAMES),
            "standard_enemies": 18,
            "elite_enemies": 6,
            "bosses": len(BOSS_NAMES),
            "item_icons": len(ITEM_NAMES),
            "vfx_sprites": len(VFX_NAMES),
            "world_props": len(PROP_NAMES),
            "circuit_pieces": len(CIRCUIT_NAMES),
            "portraits": len(PORTRAIT_NAMES),
            "terrain_tiles": len(TILE_PAGE_IDS) * TILE_PAGE_CELLS,
            "regional_landscapes": 12,
            "regional_playfields": 0,
            "cinematic_scenes": len(CINEMATIC_SCENES),
            "minigame_playfields": 3,
            "world_maps": 2,
        },
        "runtime_assets": [
            image_record(path, role, alpha)
            for path, role, alpha in runtime_specs
        ],
        "renderer_bundle": renderer_bundle,
        "source_masters": [
            image_record(path, "retained authoring master", "A" in Image.open(path).getbands())
            for path in source_paths
        ],
        "indexes": {
            "atlas_index": "assets/graphics/atlases/index.json",
            "player_clips": "assets/graphics/atlases/player.json",
            "renderer_bundle": "assets/graphics/runtime/index.json",
            "cinematic_scenes": "assets/graphics/cinematics/index.json",
        },
        "compiler": "tools/compile_graphics.py",
        "hud_icons": {
            "path": "assets/graphics/ui/hud-icons.png",
            "master": "assets/graphics/ui/hud-icons-master.png",
            "generator": "tools/hud_icons.py",
            "seed": 20261204,
            "date": "2026-12-04",
            "cells": [
                "vitality",
                "sparks",
                "key",
                "charge",
                "beacon",
                "map",
            ],
        },
    }
    (GRAPHICS / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    (GRAPHICS / "atlases" / "index.json").write_text(
        json.dumps(atlas_index, indent=2) + "\n"
    )


def compile_all() -> None:
    compile_player()
    atlas_index: dict[str, Any] = {"schema_version": 1, "atlases": {}}
    atlas_index["atlases"]["npcs"] = compile_sprite_atlas(
        GRAPHICS / "atlases" / "npcs-master.png",
        GRAPHICS / "atlases" / "npcs.png",
        columns=4, rows=4, cell_width=64, cell_height=64,
        center_vertical=False, names=NPC_NAMES,
    )
    atlas_index["atlases"]["enemies"] = compile_sprite_atlas(
        GRAPHICS / "atlases" / "enemies-master.png",
        GRAPHICS / "atlases" / "enemies.png",
        columns=6, rows=4, cell_width=64, cell_height=64,
        center_vertical=False, names=ENEMY_NAMES,
    )
    atlas_index["atlases"]["bosses"] = compile_sprite_atlas(
        GRAPHICS / "atlases" / "bosses-master.png",
        GRAPHICS / "atlases" / "bosses.png",
        columns=3, rows=2, cell_width=192, cell_height=192,
        center_vertical=False, names=BOSS_NAMES,
    )
    atlas_index["atlases"]["items"] = compile_sprite_atlas(
        GRAPHICS / "atlases" / "items-master.png",
        GRAPHICS / "atlases" / "items.png",
        columns=8, rows=6, cell_width=32, cell_height=32,
        center_vertical=True, names=ITEM_NAMES,
        margin=2, bottom_margin=3,
    )
    atlas_index["atlases"]["world_props"] = compile_prop_atlas()
    atlas_index["atlases"]["vfx"] = compile_sprite_atlas(
        GRAPHICS / "effects" / "vfx-master.png",
        GRAPHICS / "effects" / "vfx.png",
        columns=8, rows=6, cell_width=64, cell_height=64,
        center_vertical=True, names=VFX_NAMES,
    )
    atlas_index["atlases"]["portraits"] = compile_sprite_atlas(
        GRAPHICS / "portraits" / "dialogue-portraits-master.png",
        GRAPHICS / "portraits" / "dialogue-portraits.png",
        columns=4, rows=3, cell_width=96, cell_height=96,
        center_vertical=False, names=PORTRAIT_NAMES,
    )
    atlas_index["atlases"]["circuit_pieces"] = compile_sprite_atlas(
        SOURCE / "minigames" / "circuit-pieces.png",
        GRAPHICS / "atlases" / "minigames" / "circuit-pieces.png",
        columns=4, rows=4, cell_width=48, cell_height=48,
        center_vertical=True, names=CIRCUIT_NAMES,
    )
    for name in TILE_PAGE_IDS:
        atlas_index["atlases"][name.replace("-", "_")] = compile_tile_page(name)
    compile_field_banks()
    write_kit_layout()
    wordmark = compile_wordmark()
    compile_ui_kit()
    compile_scenes(wordmark)
    prune_retired_outputs()
    compile_cinematics()
    compile_contact_sheet()
    compile_tile_kit_contact_sheet()
    compile_cinematic_contact_sheet()
    renderer_bundle = compile_runtime_bundle()
    write_manifest(atlas_index, renderer_bundle)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.parse_args()
    compile_all()
    print(f"compiled Legend of Kilix graphics under {GRAPHICS}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
