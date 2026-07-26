#!/usr/bin/env python3
"""Compile Legend of Kilix image-generation masters into runtime PNG assets.

The source images under ``assets/graphics/source`` and the ``*-master.png``
files are intentionally retained at generation resolution.  This compiler
normalizes them to the dimensions promised by the game scope, assembles the
player animation atlas, emits atlas metadata, and records checksums.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import struct
from pathlib import Path
from typing import Any, Iterable

import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageOps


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

TILESET_ROWS = {
    "hearthside-overworld": (
        "embercross", "sootbloom", "copperwash", "glasswind",
        "cinderrail", "frostline", "shared_construction", "transitions",
    ),
    "echo-overworld": (
        "echo_embercross", "echo_sootbloom", "echo_copperwash",
        "echo_glasswind", "echo_cinderrail", "echo_frostline",
        "echo_construction", "echo_transitions",
    ),
    "interiors-lairs": (
        "homes_shops", "workshops_caves", "rootglass_lair",
        "pump_lair", "counterweight_lair", "furnace_lair",
        "antenna_lair", "null_hearth",
    ),
}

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
        walk_a = grid_cell(actions, 4, 6, source_column, 0)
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
                (walk_a, 0), (walk_a, -1), (walk_b, 0), (walk_b, -1),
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
            margin=1,
            bottom_margin=2,
            center_vertical=center_vertical,
        )
        atlas.alpha_composite(fitted, (column * cell_width, row * cell_height))
        entries.append({"name": name, "index": index, "column": column, "row": row})
    save_png(atlas, output)
    return {
        "image": str(output.relative_to(GRAPHICS)),
        "columns": columns,
        "rows": rows,
        "cell_width": cell_width,
        "cell_height": cell_height,
        "entries": entries,
    }


def compile_tileset(name: str) -> dict[str, Any]:
    source = SOURCE / "tilesets" / f"{name}-master.png"
    output = GRAPHICS / "tilesets" / f"{name}.png"
    image = Image.open(source).convert("RGB")
    atlas = Image.new("RGB", (8 * 32, 8 * 32))
    entries: list[dict[str, Any]] = []
    for row in range(8):
        for column in range(8):
            # A tiny inset removes the generated sheet's separator line without
            # discarding the content of its deliberately rectangular cells.
            cell = grid_cell(image, 8, 8, column, row, inset=1)
            cell = cell.resize((32, 32), Image.Resampling.LANCZOS)
            atlas.paste(cell, (column * 32, row * 32))
            entries.append(
                {
                    "name": f"{TILESET_ROWS[name][row]}_{column}",
                    "index": row * 8 + column,
                    "column": column,
                    "row": row,
                }
            )
    save_png(atlas, output)
    return {
        "image": str(output.relative_to(GRAPHICS)),
        "columns": 8,
        "rows": 8,
        "cell_width": 32,
        "cell_height": 32,
        "entries": entries,
    }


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
        (GRAPHICS / "tilesets" / f"{name}.png", f"{name} tiles", False)
        for name in TILESET_ROWS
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
                False,
                8,
                8,
                256,
                256,
            ),
            (
                "echo-overworld",
                "assets/graphics/tilesets/echo-overworld.png",
                False,
                8,
                8,
                256,
                256,
            ),
            (
                "interiors-lairs",
                "assets/graphics/tilesets/interiors-lairs.png",
                False,
                8,
                8,
                256,
                256,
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
                4,
                256,
                256,
            ),
            (
                "enemies",
                "assets/graphics/atlases/enemies.png",
                True,
                6,
                4,
                384,
                256,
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
            "terrain_tiles": len(TILESET_ROWS) * 64,
            "regional_landscapes": 12,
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
    )
    atlas_index["atlases"]["world_props"] = compile_sprite_atlas(
        GRAPHICS / "atlases" / "world-props-master.png",
        GRAPHICS / "atlases" / "world-props.png",
        columns=6, rows=6, cell_width=64, cell_height=64,
        center_vertical=False, names=PROP_NAMES,
    )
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
    for name in TILESET_ROWS:
        atlas_index["atlases"][name.replace("-", "_")] = compile_tileset(name)
    wordmark = compile_wordmark()
    compile_ui_kit()
    compile_scenes(wordmark)
    compile_cinematics()
    compile_contact_sheet()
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
