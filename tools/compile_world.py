#!/usr/bin/env python3
"""Validate authored Legend of Kilix world data and emit its C catalog."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
from typing import Any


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
}
FLAGS = {
    "salvaged-rifle": "LOK_WORLD_FLAG_SALVAGED_RIFLE",
    "echo-scanner": "LOK_WORLD_FLAG_ECHO_SCANNER",
    "circuit-key": "LOK_WORLD_FLAG_CIRCUIT_KEY",
    "cold-spark-cleared": "LOK_WORLD_FLAG_COLD_SPARK_CLEARED",
    "beam-emitter": "LOK_WORLD_FLAG_BEAM_EMITTER",
}
PROGRESSION_PICKUPS = {
    "salvaged-rifle",
    "echo-scanner",
    "circuit-key",
    "beam-emitter",
}
REQUIRED_SLICE_PICKUPS = {
    "health",
    "charge",
    "sparks",
    "echo-scanner",
    "circuit-key",
    "beam-emitter",
}


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def c_string(value: str) -> str:
    return json.dumps(value, ensure_ascii=True)


def c_float(value: int | float) -> str:
    number = float(value)
    require(number == number and abs(number) != float("inf"),
            f"non-finite coordinate {value!r}")
    text = f"{number:.6f}".rstrip("0").rstrip(".")
    if "." not in text:
        text += ".0"
    return text + "f"


def flag_expression(name: str | None) -> str:
    if name is None:
        return "LOK_WORLD_FLAG_NONE"
    require(name in FLAGS, f"unknown progression flag {name!r}")
    return FLAGS[name]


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


def validate_world(data: dict[str, Any]) -> dict[str, int]:
    require(data.get("schema_version") == 2,
            "world schema_version must be 2")
    logical = data.get("logical_room")
    require(logical == {
        "width": 512,
        "height": 352,
        "tile_size": 32,
        "columns": 16,
        "rows": 11,
    }, "logical room contract changed")
    require(data.get("address_grid") == {"columns": 16, "rows": 8},
            "address grid contract changed")
    layers = data.get("layers")
    regions = data.get("regions")
    rooms = data.get("rooms")
    require(isinstance(layers, list) and
            layers == ["hearthside", "echo"],
            "world layers must retain hearthside and echo order")
    require(isinstance(regions, list) and len(regions) == 6 and
            len(set(regions)) == 6,
            "world must name six unique regions")
    require(isinstance(rooms, list) and rooms,
            "world must contain rooms")

    by_id: dict[str, dict[str, Any]] = {}
    addresses: set[tuple[str, int, int]] = set()
    kind_counts = {kind: 0 for kind in ROOM_KINDS}
    enemy_archetypes: set[str] = set()
    pickup_kinds: set[str] = set()
    pickup_ids: set[str] = set()
    boss_count = 0
    shop_with_two_npcs = False

    for room_index, room in enumerate(rooms):
        label = f"room[{room_index}]"
        require(isinstance(room, dict), f"{label} must be an object")
        room_id = room.get("id")
        require(isinstance(room_id, str) and room_id,
                f"{label} has no id")
        require(room_id not in by_id, f"duplicate room id {room_id}")
        by_id[room_id] = room
        kind = room.get("kind")
        require(kind in ROOM_KINDS,
                f"{room_id} has unknown kind {kind!r}")
        kind_counts[kind] += 1
        layer = room.get("layer")
        require(layer in layers, f"{room_id} has unknown layer")
        address = room.get("address")
        require(isinstance(address, list) and len(address) == 2 and
                all(isinstance(item, int) for item in address),
                f"{room_id} has invalid address")
        x, y = address
        require(0 <= x < 16 and 0 <= y < 8,
                f"{room_id} address is outside the grid")
        address_key = (layer, x, y)
        require(address_key not in addresses,
                f"{room_id} duplicates address {address_key}")
        addresses.add(address_key)
        require(room.get("region") in regions,
                f"{room_id} has unknown region")
        require(room.get("theme") in {"hearthside", "echo",
                                      "interiors", "lairs"},
                f"{room_id} has unknown theme")

        exits = room.get("exits")
        enemies = room.get("enemies")
        npcs = room.get("npcs")
        pickups = room.get("pickups")
        require(isinstance(exits, list) and len(exits) <= 4,
                f"{room_id} has invalid exits")
        require(isinstance(enemies, list) and len(enemies) <= 16,
                f"{room_id} has invalid enemies")
        require(isinstance(npcs, list), f"{room_id} has invalid npcs")
        require(isinstance(pickups, list),
                f"{room_id} has invalid pickups")
        exit_directions: set[str] = set()
        for exit_data in exits:
            direction = exit_data.get("direction")
            require(direction in DIRECTIONS and
                    direction not in exit_directions,
                    f"{room_id} has invalid or duplicate exit direction")
            exit_directions.add(direction)
            require(isinstance(exit_data.get("target"), str),
                    f"{room_id} exit has no target")
            validate_point(exit_data.get("spawn"),
                           f"{room_id}.{direction}.spawn")
            if "requires" in exit_data:
                flag_expression(exit_data["requires"])
        room_has_boss = False
        for enemy_index, enemy in enumerate(enemies):
            enemy_label = f"{room_id}.enemy[{enemy_index}]"
            archetype = enemy.get("archetype")
            require(isinstance(archetype, str) and archetype,
                    f"{enemy_label} has no archetype")
            validate_point(enemy.get("position"),
                           f"{enemy_label}.position")
            require(isinstance(enemy.get("vitality"), int) and
                    enemy["vitality"] > 0,
                    f"{enemy_label} has invalid vitality")
            require(isinstance(enemy.get("atlas_index"), int) and
                    enemy["atlas_index"] >= 0,
                    f"{enemy_label} has invalid atlas index")
            require(isinstance(enemy.get("ranged"), bool),
                    f"{enemy_label} has invalid ranged flag")
            is_boss = enemy.get("boss", False)
            require(isinstance(is_boss, bool),
                    f"{enemy_label} has invalid boss flag")
            if is_boss:
                room_has_boss = True
                boss_count += 1
            else:
                enemy_archetypes.add(archetype)
        require(room.get("boss", False) == room_has_boss,
                f"{room_id} boss metadata disagrees")
        if "grants" in room:
            flag_expression(room["grants"])
            require(room_has_boss,
                    f"{room_id} grants a clear flag without a boss")
        for npc_index, npc in enumerate(npcs):
            npc_label = f"{room_id}.npc[{npc_index}]"
            require(isinstance(npc.get("id"), str) and npc["id"],
                    f"{npc_label} has no id")
            validate_point(npc.get("position"),
                           f"{npc_label}.position")
            require(isinstance(npc.get("atlas_index"), int) and
                    npc["atlas_index"] >= 0,
                    f"{npc_label} has invalid atlas index")
        for pickup_index, pickup in enumerate(pickups):
            pickup_label = f"{room_id}.pickup[{pickup_index}]"
            require(isinstance(pickup.get("id"), str) and pickup["id"],
                    f"{pickup_label} has no id")
            require(pickup["id"] not in pickup_ids,
                    f"duplicate pickup id {pickup['id']}")
            pickup_ids.add(pickup["id"])
            kind_name = pickup.get("kind")
            require(kind_name in PICKUP_KINDS,
                    f"{pickup_label} has unknown kind")
            pickup_kinds.add(kind_name)
            validate_point(pickup.get("position"),
                           f"{pickup_label}.position")
        shop = room.get("shop", False)
        require(isinstance(shop, bool),
                f"{room_id} has invalid shop flag")
        if kind == "settlement" and shop and len(npcs) >= 2:
            shop_with_two_npcs = True

    for room_id, room in by_id.items():
        for exit_data in room["exits"]:
            target_id = exit_data["target"]
            require(target_id in by_id,
                    f"{room_id} exits to missing room {target_id}")
            opposite = OPPOSITE[exit_data["direction"]]
            target_exits = by_id[target_id]["exits"]
            require(any(candidate["direction"] == opposite and
                        candidate["target"] == room_id
                        for candidate in target_exits),
                    f"{room_id} -> {target_id} is not reciprocal")

    start = data.get("start")
    require(isinstance(start, dict) and
            start.get("room") in by_id,
            "world start room is missing")
    validate_point(start.get("spawn"), "start.spawn")

    slice_contract = data.get("vertical_slice")
    require(isinstance(slice_contract, dict),
            "vertical_slice contract is missing")
    for kind, key in (
        ("overworld", "overworld_rooms"),
        ("settlement", "settlement_rooms"),
        ("cave", "cave_rooms"),
        ("lair", "lair_rooms"),
    ):
        require(kind_counts[kind] == slice_contract.get(key),
                f"vertical slice {kind} count does not match its contract")
    require(6 <= kind_counts["lair"] <= 8,
            "vertical slice must contain a 6-8 room lair")
    require(len(enemy_archetypes) >=
            slice_contract.get("required_enemy_archetypes", 0),
            "vertical slice lacks three enemy archetypes")
    require(boss_count >= slice_contract.get("required_bosses", 0),
            "vertical slice lacks its boss")
    require(shop_with_two_npcs,
            "vertical slice lacks a settlement shop with two NPCs")
    require(REQUIRED_SLICE_PICKUPS <= pickup_kinds,
            "vertical slice lacks required resource/progression pickups")
    require(len(pickup_ids) <= 512,
            "world exceeds persistent pickup capacity")

    reachable = {start["room"]}
    flags: set[str] = set()
    changed = True
    while changed:
        changed = False
        for room_id in tuple(reachable):
            room = by_id[room_id]
            for pickup in room["pickups"]:
                if pickup["kind"] in PROGRESSION_PICKUPS and \
                        pickup["kind"] not in flags:
                    flags.add(pickup["kind"])
                    changed = True
            grant = room.get("grants")
            if grant is not None and grant not in flags:
                flags.add(grant)
                changed = True
            for exit_data in room["exits"]:
                requirement = exit_data.get("requires")
                target_id = exit_data["target"]
                if requirement is not None and requirement not in flags:
                    continue
                if target_id not in reachable:
                    reachable.add(target_id)
                    changed = True
    require(reachable == set(by_id),
            "vertical-slice progression leaves rooms unreachable: " +
            ", ".join(sorted(set(by_id) - reachable)))
    require(set(FLAGS) <= flags,
            "vertical-slice progression cannot acquire every required flag")
    return {room_id: index for index, room_id in
            enumerate(by_id)}


def emit_world(data: dict[str, Any], room_indices: dict[str, int],
               source_hash: str) -> str:
    rooms = data["rooms"]
    lines = [
        "/* Generated by tools/compile_world.py. Do not edit manually. */",
        '#include "generated_world.h"',
        "",
    ]
    pickup_state_index = 0
    for room_index, room in enumerate(rooms):
        prefix = f"lok_room_{room_index}"
        if room["exits"]:
            lines.append(
                f"static const lok_world_exit {prefix}_exits[] = {{")
            for exit_data in room["exits"]:
                spawn_x, spawn_y = exit_data["spawn"]
                lines.append(
                    "    {"
                    f"{DIRECTIONS[exit_data['direction']]}, "
                    f"{room_indices[exit_data['target']]}u, "
                    f"{c_float(spawn_x)}, {c_float(spawn_y)}, "
                    f"{flag_expression(exit_data.get('requires'))}"
                    "},")
            lines.extend(["};", ""])
        if room["enemies"]:
            lines.append(
                f"static const lok_world_enemy_spawn "
                f"{prefix}_enemies[] = {{")
            for enemy in room["enemies"]:
                x, y = enemy["position"]
                lines.append(
                    "    {"
                    f"{c_string(enemy['archetype'])}, "
                    f"{c_float(x)}, {c_float(y)}, "
                    f"{enemy['vitality']}, {enemy['atlas_index']}, "
                    f"{str(enemy['ranged']).lower()}, "
                    f"{str(enemy.get('boss', False)).lower()}"
                    "},")
            lines.extend(["};", ""])
        if room["npcs"]:
            lines.append(
                f"static const lok_world_npc_spawn {prefix}_npcs[] = {{")
            for npc in room["npcs"]:
                x, y = npc["position"]
                lines.append(
                    "    {"
                    f"{c_string(npc['id'])}, {c_float(x)}, "
                    f"{c_float(y)}, {npc['atlas_index']}"
                    "},")
            lines.extend(["};", ""])
        if room["pickups"]:
            lines.append(
                f"static const lok_world_pickup {prefix}_pickups[] = {{")
            for pickup in room["pickups"]:
                x, y = pickup["position"]
                lines.append(
                    "    {"
                    f"{c_string(pickup['id'])}, "
                    f"{PICKUP_KINDS[pickup['kind']]}, "
                    f"{c_float(x)}, {c_float(y)}, "
                    f"{pickup_state_index}u"
                    "},")
                pickup_state_index += 1
            lines.extend(["};", ""])

    lines.append("const lok_world_room lok_world_rooms[] = {")
    for room_index, room in enumerate(rooms):
        prefix = f"lok_room_{room_index}"
        address_x, address_y = room["address"]
        exits_ptr = f"{prefix}_exits" if room["exits"] else "NULL"
        enemies_ptr = (
            f"{prefix}_enemies" if room["enemies"] else "NULL")
        npcs_ptr = f"{prefix}_npcs" if room["npcs"] else "NULL"
        pickups_ptr = (
            f"{prefix}_pickups" if room["pickups"] else "NULL")
        lines.extend([
            "    {",
            f"        {c_string(room['id'])}, "
            f"{ROOM_KINDS[room['kind']]},",
            f"        {c_string(room['layer'])}, "
            f"{address_x}, {address_y},",
            f"        {c_string(room['region'])}, "
            f"{c_string(room['theme'])},",
            f"        {exits_ptr}, {len(room['exits'])}u,",
            f"        {enemies_ptr}, {len(room['enemies'])}u,",
            f"        {npcs_ptr}, {len(room['npcs'])}u,",
            f"        {pickups_ptr}, {len(room['pickups'])}u,",
            f"        {flag_expression(room.get('grants'))}, "
            f"{str(room.get('shop', False)).lower()}, "
            f"{str(room.get('boss', False)).lower()}",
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
    else:
        output_path.parent.mkdir(parents=True, exist_ok=True)
        if not output_path.exists() or \
                output_path.read_text(encoding="utf-8") != generated:
            output_path.write_text(generated, encoding="utf-8")
    print(
        f"world validation passed: {len(data['rooms'])} rooms, "
        f"{sum(len(room['exits']) for room in data['rooms'])} exits, "
        f"{sum(len(room['enemies']) for room in data['rooms'])} enemies")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
