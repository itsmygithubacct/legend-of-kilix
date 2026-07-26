#!/usr/bin/env python3
"""Validate Legend of Kilix campaign data and emit its C catalog."""

from __future__ import annotations

import argparse
import hashlib
import json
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


def validate_world(data: dict[str, Any]) -> dict[str, int]:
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
    return {
        room_id: index for index, room_id in enumerate(by_id)
    }


def emit_world(data: dict[str, Any], room_indices: dict[str, int],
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
            f"{c_optional_string(value['minigame'])}",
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
    room_indices = validate_world(data)
    generated = emit_world(
        data, room_indices, hashlib.sha256(source_bytes).hexdigest())
    if arguments.check:
        require(output_path.exists(),
                f"generated world is missing: {output_path}")
        require(output_path.read_text(encoding="utf-8") == generated,
                "generated world is stale; run make world")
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
