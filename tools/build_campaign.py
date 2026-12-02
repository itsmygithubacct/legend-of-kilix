#!/usr/bin/env python3
"""Expand the locked Cold Spark slice into the complete authored campaign.

The first fifteen rooms and their pickup order come from vertical_slice.json.
Keeping that prefix stable is a save-compatibility contract.  Everything after
the prefix is deterministic campaign data assembled here so topology, counts,
gates, and encounter coverage can be audited in one place.
"""

from __future__ import annotations

import argparse
import copy
import json
from pathlib import Path
from typing import Any

import author_rooms


OPPOSITE = {
    "north": "south",
    "south": "north",
    "west": "east",
    "east": "west",
}

REGIONS = [
    "embercross-basin",
    "sootbloom-canopy",
    "copperwash-delta",
    "glasswind-mesa",
    "cinderrail-barrens",
    "frostline-crown",
]

STANDARD_ENEMIES = [
    ("ash-hopper", 0, False),
    ("soot-sprig", 1, False),
    ("relay-wisp", 2, True),
    ("copperjaw-crab", 3, False),
    ("pump-leech", 4, False),
    ("current-skater", 5, True),
    ("glasswing-kite", 6, True),
    ("shard-roller", 7, False),
    ("bellows-bat", 8, True),
    ("rail-tick", 9, False),
    ("kiln-hound", 10, False),
    ("cinder-carriage", 11, True),
    ("frost-siphon", 12, True),
    ("aurora-moth", 13, True),
    ("blackfrost-ram", 14, False),
    ("echo-husk", 15, False),
    ("null-eye", 16, True),
    ("signal-mimic", 17, True),
]

ELITES = [
    ("briar-bulwark", 18, False),
    ("delta-coilguard", 19, True),
    ("mesa-prismback", 20, False),
    ("furnace-marshal", 21, True),
    ("crown-howler", 22, False),
    ("null-rewriter", 23, True),
]

SURFACE_SPECS: dict[str, list[tuple[str, tuple[int, int], str]]] = {
    "embercross-basin": [
        ("beacon-terrace", (5, 4), "overworld"),
        ("skiff-ridge", (11, 4), "overworld"),
        ("charcoal-orchard", (12, 4), "overworld"),
        ("kilnward-road", (13, 4), "overworld"),
        ("signal-overlook", (14, 4), "overworld"),
        ("embercross-aqueduct", (15, 4), "overworld"),
        ("old-switchyard", (5, 5), "overworld"),
        ("ashbell-field", (6, 5), "overworld"),
        ("parallax-gate", (7, 5), "overworld"),
        ("common-hearth-door", (9, 5), "overworld"),
    ],
    "sootbloom-canopy": [
        ("sootbloom-west-bough", (0, 2), "overworld"),
        ("glowroot-path", (1, 2), "overworld"),
        ("mosswire-square", (2, 2), "settlement"),
        ("lanterncap-grove", (3, 2), "overworld"),
        ("briar-switchback", (4, 2), "overworld"),
        ("rootglass-verge", (5, 2), "overworld"),
        ("pollen-viaduct", (6, 2), "overworld"),
        ("canopy-cistern", (0, 3), "overworld"),
        ("sporebell-clearing", (1, 3), "overworld"),
        ("amber-vineyard", (2, 3), "overworld"),
        ("hollow-trunk-road", (3, 3), "overworld"),
        ("brittle-bark-gate", (4, 3), "overworld"),
        ("mosswire-east-bough", (5, 3), "overworld"),
        ("leaf-relay-rise", (6, 3), "overworld"),
    ],
    "copperwash-delta": [
        ("delta-west-lock", (9, 6), "overworld"),
        ("reedwire-bank", (10, 6), "overworld"),
        ("coilport-quay", (11, 6), "settlement"),
        ("pumpwheel-lane", (12, 6), "overworld"),
        ("tideglass-bank", (13, 6), "overworld"),
        ("tidecoil-spillway", (14, 6), "overworld"),
        ("copperjaw-marsh", (15, 6), "overworld"),
        ("lowwater-crossing", (9, 7), "overworld"),
        ("conduit-islet", (10, 7), "overworld"),
        ("ferry-signal", (11, 7), "overworld"),
        ("brass-reed-field", (12, 7), "overworld"),
        ("current-garden", (13, 7), "overworld"),
        ("delta-east-lock", (14, 7), "overworld"),
        ("wave-relay-rise", (15, 7), "overworld"),
    ],
    "glasswind-mesa": [
        ("mesa-west-lift", (8, 0), "overworld"),
        ("shardstep-terrace", (9, 0), "overworld"),
        ("bellows-reach-observatory", (10, 0), "settlement"),
        ("kitewind-span", (11, 0), "overworld"),
        ("windbreak-steps", (12, 0), "overworld"),
        ("bellows-gantry", (13, 0), "overworld"),
        ("sunshard-vista", (14, 0), "overworld"),
        ("low-gravity-shelf", (15, 0), "overworld"),
        ("prismback-pass", (8, 1), "overworld"),
        ("collapsed-lift", (9, 1), "overworld"),
        ("glassgrass-plain", (10, 1), "overworld"),
        ("whistle-rock", (11, 1), "overworld"),
        ("mesa-east-lift", (12, 1), "overworld"),
        ("storm-calibrator", (13, 1), "overworld"),
    ],
    "cinderrail-barrens": [
        ("barrens-west-signal", (0, 6), "overworld"),
        ("slagway-fork", (1, 6), "overworld"),
        ("cinderrail-outpost", (2, 6), "overworld"),
        ("kiln-hound-yard", (3, 6), "overworld"),
        ("choir-switchyard", (4, 6), "overworld"),
        ("ember-freight-cut", (5, 6), "overworld"),
        ("relay-run-platform", (6, 6), "overworld"),
        ("caravan-spur", (0, 7), "overworld"),
        ("heatless-kiln", (1, 7), "overworld"),
        ("rail-tick-yard", (2, 7), "overworld"),
        ("furnace-overlook", (3, 7), "overworld"),
        ("ashcar-turntable", (4, 7), "overworld"),
        ("barrens-east-signal", (5, 7), "overworld"),
        ("lower-beacon-rise", (6, 7), "overworld"),
    ],
    "frostline-crown": [
        ("frostline-south-gate", (0, 0), "overworld"),
        ("snowmelt-stairs", (1, 0), "overworld"),
        ("frostline-refuge", (2, 0), "overworld"),
        ("blackfrost-ledge", (3, 0), "overworld"),
        ("aurora-roost", (4, 0), "overworld"),
        ("antenna-ruins", (5, 0), "overworld"),
        ("whitewire-bridge", (6, 0), "overworld"),
        ("crown-shelter", (7, 0), "overworld"),
        ("signal-snowfield", (0, 1), "overworld"),
        ("icebell-pass", (1, 1), "overworld"),
        ("upper-beacon-trail", (2, 1), "overworld"),
        ("howler-basin", (3, 1), "overworld"),
        ("aurora-alignment", (4, 1), "overworld"),
        ("crown-summit", (5, 1), "overworld"),
        ("returning-star-vista", (6, 1), "overworld"),
    ],
}


def enemy(archetype_index: int, slot: int = 0,
          vitality_bonus: int = 0) -> dict[str, Any]:
    name, atlas_index, ranged = STANDARD_ENEMIES[
        archetype_index % len(STANDARD_ENEMIES)]
    positions = [(176, 136), (336, 216), (272, 112)]
    x, y = positions[slot % len(positions)]
    return {
        "archetype": name,
        "position": [x, y],
        "vitality": 2 + (archetype_index % 3) + vitality_bonus,
        "atlas_index": atlas_index,
        "ranged": ranged,
    }


def elite(region_index: int) -> dict[str, Any]:
    name, atlas_index, ranged = ELITES[region_index]
    return {
        "archetype": name,
        "position": [272, 176],
        "vitality": 7 + region_index,
        "atlas_index": atlas_index,
        "ranged": ranged,
    }


def pickup(item_id: str, kind: str, x: int = 256,
           y: int = 176) -> dict[str, Any]:
    return {
        "id": item_id,
        "kind": kind,
        "position": [x, y],
    }


def room(room_id: str, kind: str, layer: str, address: tuple[int, int],
         region: str, theme: str | None = None) -> dict[str, Any]:
    return {
        "id": room_id,
        "kind": kind,
        "layer": layer,
        "address": list(address),
        "region": region,
        "theme": theme or (
            "echo" if layer == "echo" else
            "interiors" if kind == "cave" else
            "lairs" if kind == "lair" else "hearthside"),
        "exits": [],
        "enemies": [],
        "npcs": [],
        "pickups": [],
    }


def add_exit(source: dict[str, Any], direction: str, target: str,
             requires: str | list[str] | None = None,
             requires_key: bool = False) -> None:
    if any(item["direction"] == direction for item in source["exits"]):
        raise ValueError(f"{source['id']} already uses {direction}")
    spawn = {
        "north": [256, 304],
        "south": [256, 48],
        "west": [464, 176],
        "east": [48, 176],
    }[direction]
    record: dict[str, Any] = {
        "direction": direction,
        "target": target,
        "spawn": spawn,
    }
    if requires:
        record["requires"] = requires
    if requires_key:
        record["requires_key"] = True
    source["exits"].append(record)


def connect(by_id: dict[str, dict[str, Any]], first: str, second: str,
            direction: str = "east",
            requires: str | list[str] | None = None,
            requires_key: bool = False) -> None:
    add_exit(by_id[first], direction, second, requires, requires_key)
    add_exit(by_id[second], OPPOSITE[direction], first,
             None, requires_key)


def connect_available(by_id: dict[str, dict[str, Any]],
                      first: str, second: str,
                      requires: str | list[str] | None = None) -> None:
    for direction in ("north", "south", "west", "east"):
        opposite = OPPOSITE[direction]
        if not any(item["direction"] == direction
                   for item in by_id[first]["exits"]) and \
                not any(item["direction"] == opposite
                        for item in by_id[second]["exits"]):
            connect(by_id, first, second, direction, requires)
            return
    raise ValueError(f"no reciprocal directions remain for {first}, {second}")


def append_room(rooms: list[dict[str, Any]],
                by_id: dict[str, dict[str, Any]],
                value: dict[str, Any]) -> None:
    if value["id"] in by_id:
        raise ValueError(f"duplicate room id {value['id']}")
    rooms.append(value)
    by_id[value["id"]] = value


def populate_surface(value: dict[str, Any], sequence: int,
                     region_index: int) -> None:
    if value["kind"] == "settlement":
        settlement_npcs = [
            [
                ("mallow-rootkeeper", 5), ("toma-mosswire", 6),
                ("purl-mosswire", 3),
            ],
            [
                ("nema-coil", 7), ("saffi-weaver", 9),
                ("purl-coilport", 3),
            ],
            [
                ("professor-orris", 10), ("dovo-bellows", 11),
                ("purl-bellows", 3),
            ],
        ]
        npc_set = settlement_npcs[max(0, region_index - 1)]
        value["shop"] = True
        value["npcs"] = [
            {
                "id": npc_id,
                "position": [128 + npc_index * 128, 208],
                "atlas_index": atlas_index,
            }
            for npc_index, (npc_id, atlas_index) in enumerate(npc_set)
        ]
        return
    if value["id"] == "cinderrail-outpost":
        value["shop"] = True
        value["npcs"] = [
            {"id": "pepper-outpost", "position": [144, 208],
             "atlas_index": 2},
            {"id": "conductor-rook", "position": [352, 176],
             "atlas_index": 8},
        ]
        return
    if value["id"] == "frostline-refuge":
        value["shop"] = True
        value["npcs"] = [
            {"id": "warden-sura", "position": [144, 208],
             "atlas_index": 4},
            {"id": "purl-refuge", "position": [352, 176],
             "atlas_index": 3},
        ]
        return
    value["enemies"] = [
        enemy((region_index * 3 + sequence) % len(STANDARD_ENEMIES), 0)
    ]
    # Embercross is the tutorial basin and stays light; past it, most
    # fields hold a pair and every third a trio, so the tools and the
    # laser have something to do between the lairs.
    if sequence % 4 == 2 or (region_index > 0 and sequence % 5 != 4):
        value["enemies"].append(
            enemy((region_index * 3 + sequence + 7) %
                  len(STANDARD_ENEMIES), 1))
    if region_index > 1 and sequence % 3 == 2:
        value["enemies"].append(
            enemy((region_index * 5 + sequence + 3) %
                  len(STANDARD_ENEMIES), 2))
    if sequence == 9:
        value["enemies"] = [elite(region_index)]
        if region_index > 0:
            value["enemies"].append(
                enemy((region_index * 3 + 5) % len(STANDARD_ENEMIES), 1))
    if sequence % 5 == 1:
        value["pickups"].append(
            pickup(f"{value['id']}-sparks", "sparks", 368, 112))
    elif sequence % 7 == 3:
        value["pickups"].append(
            pickup(f"{value['id']}-charge", "charge", 128, 112))


def add_main_lair(rooms: list[dict[str, Any]],
                  by_id: dict[str, dict[str, Any]], *,
                  site: str, site_index: int, region: str,
                  surface: str, tool_kind: str, boss_name: str,
                  boss_index: int, grants: list[str],
                  enemy_offset: int) -> None:
    older_tools: dict[int, str] = {
        1: "echo-scanner",
        2: "cinder-charges",
        3: "magline",
        4: "forge-paws",
        5: "hearth-prism",
    }
    optional_rewards: dict[int, str] = {
        1: "capacitor-shard",
        2: "core-fragment",
        3: "capacitor-shard",
        4: "core-fragment",
        5: "capacitor-shard",
    }
    older_tool = older_tools[site_index]
    suffixes = [
        "entry", "conduit", "schematic-cache", "keyworks",
        "tool-vault", "sealed-crossing", "heartworks", "boss",
    ]
    ids: list[str] = []
    for index, suffix in enumerate(suffixes):
        room_id = f"{site}-{suffix}"
        value = room(
            room_id, "lair", "hearthside",
            (index % 4, site_index), region)
        value["site"] = site
        value["site_index"] = site_index
        if suffix not in {"schematic-cache", "boss"}:
            value["enemies"] = [
                enemy(enemy_offset + index, 0,
                      1 if suffix == "heartworks" else 0)
            ]
        append_room(rooms, by_id, value)
        ids.append(room_id)

    connect(by_id, surface, ids[0], "north")
    connect(by_id, ids[0], ids[1], "east")
    connect(by_id, ids[1], ids[2], "north")
    connect(by_id, ids[1], ids[3], "east")
    connect(by_id, ids[3], ids[4], "south")
    connect(
        by_id, ids[4], ids[5], "east",
        tool_kind, requires_key=True)
    connect(by_id, ids[5], ids[6], "north")
    connect(
        by_id, ids[6], ids[7], "east",
        [tool_kind, older_tool])
    connect(
        by_id, ids[2], ids[6], "east",
        [tool_kind, older_tool])

    by_id[ids[2]]["pickups"] = [
        pickup(f"{site}-schematic", "site-schematic", 224, 160),
        pickup(f"{site}-locator", "pulse-locator", 304, 160),
        pickup(
            f"{site}-mastery-cache",
            optional_rewards[site_index], 256, 224),
    ]
    by_id[ids[3]]["pickups"] = [
        pickup(f"{site}-circuit-key", "circuit-key", 352, 192)
    ]
    by_id[ids[4]]["pickups"] = [
        pickup(f"{site}-{tool_kind}", tool_kind, 256, 160)
    ]
    by_id[ids[6]]["enemies"] = [elite(site_index - 1)]
    by_id[ids[7]]["boss"] = True
    by_id[ids[7]]["grants"] = grants
    by_id[ids[7]]["enemies"] = [{
        "archetype": boss_name,
        "position": [256, 176],
        "vitality": 18 + boss_index * 4,
        "atlas_index": 17,
        "boss_atlas_index": boss_index,
        "ranged": boss_index % 2 == 1,
        "boss": True,
    }]


def add_final_complex(rooms: list[dict[str, Any]],
                      by_id: dict[str, dict[str, Any]]) -> None:
    specs = [
        ("null-hearth-entry", "hearthside"),
        ("null-archive-hearth", "hearthside"),
        ("null-archive-echo", "echo"),
        ("null-counterweight", "echo"),
        ("null-keyworks", "hearthside"),
        ("null-sealed-bridge", "hearthside"),
        ("null-memory-vault", "echo"),
        ("null-sovereign-chamber", "echo"),
        ("common-hearth", "hearthside"),
    ]
    for index, (room_id, layer) in enumerate(specs):
        value = room(
            room_id, "lair", layer, (8 + index % 4, 6),
            "embercross-basin")
        value["site"] = "null-hearth"
        value["site_index"] = 6
        if room_id not in {"common-hearth", "null-sovereign-chamber"}:
            value["enemies"] = [
                enemy(15 + index, 0, 2),
                enemy(16 + index, 1, 1),
            ]
        append_room(rooms, by_id, value)

    connect(
        by_id, "common-hearth-door", "null-hearth-entry", "north",
        ["rail-core", "crown-core", "phase-dial"])
    connect(by_id, "null-hearth-entry", "null-archive-hearth", "east",
            ["echo-scanner", "cinder-charges"])
    connect(by_id, "null-archive-hearth", "null-archive-echo", "north",
            ["phase-dial", "echo-stabilizer"])
    connect(by_id, "null-archive-echo", "null-counterweight", "east",
            ["magline", "forge-paws"])
    connect(by_id, "null-counterweight", "null-keyworks", "south",
            ["hearth-prism"])
    connect(by_id, "null-keyworks", "null-sealed-bridge", "east",
            requires_key=True)
    connect(by_id, "null-sealed-bridge", "null-memory-vault", "north",
            ["arcstep-soles", "current-proof"])
    connect(by_id, "null-memory-vault", "null-sovereign-chamber", "east",
            ["rail-core", "crown-core"])
    connect(by_id, "null-sovereign-chamber", "common-hearth", "south",
            "sovereign-defeated")

    by_id["null-keyworks"]["pickups"] = [
        pickup("null-hearth-circuit-key", "circuit-key", 352, 192)
    ]
    by_id["null-memory-vault"]["pickups"] = [
        pickup("null-core-fragment", "core-fragment", 160, 144)
    ]
    by_id["null-sovereign-chamber"]["boss"] = True
    by_id["null-sovereign-chamber"]["grants"] = "sovereign-defeated"
    by_id["null-sovereign-chamber"]["enemies"] = [{
        "archetype": "null-hearth-sovereign",
        "position": [256, 176],
        "vitality": 48,
        "atlas_index": 23,
        "boss_atlas_index": 5,
        "ranged": True,
        "boss": True,
    }]
    by_id["common-hearth"]["pickups"] = [
        pickup("restored-hearth-core", "hearth-core", 256, 160)
    ]
    by_id["common-hearth"]["npcs"] = [
        {"id": "aster-common-hearth", "position": [128, 224],
         "atlas_index": 1},
        {"id": "venn-common-hearth", "position": [384, 224],
         "atlas_index": 6},
    ]


def build_campaign(base: dict[str, Any]) -> dict[str, Any]:
    data = copy.deepcopy(base)
    data["schema_version"] = 3
    data["campaign"] = {
        "hearthside_surface_rooms": 88,
        "echo_surface_rooms": 48,
        "materially_changed_echo_rooms": 32,
        "settlements": 4,
        "caves_and_interiors": 20,
        "main_lairs": 5,
        "final_complexes": 1,
        "standard_enemy_archetypes": 18,
        "elite_archetypes": 6,
        "regional_and_final_bosses": 6,
        "minigames": 3,
    }
    rooms: list[dict[str, Any]] = data["rooms"]
    by_id = {value["id"]: value for value in rooms}
    if len(rooms) != 15:
        raise ValueError("vertical slice prefix must contain exactly 15 rooms")

    for value in rooms:
        if value["kind"] == "lair":
            value["site"] = "cold-spark"
            value["site_index"] = 0
    by_id["cold-spark-cave"]["site"] = "cold-spark"
    by_id["cold-spark-cave"]["site_index"] = 0
    by_id["cold-spark-signal-knot"]["enemies"][0]["atlas_index"] = 17
    for value in rooms:
        for exit_data in value["exits"]:
            if exit_data.get("requires") == "circuit-key":
                del exit_data["requires"]
                exit_data["requires_key"] = True
                target = by_id[exit_data["target"]]
                reverse = next(
                    candidate for candidate in target["exits"]
                    if candidate["target"] == value["id"])
                reverse["requires_key"] = True
    by_id["ember-range-yard"]["minigame"] = "ember-range"

    surface_by_region: dict[str, list[str]] = {
        region: [] for region in REGIONS}
    for value in rooms:
        if value["layer"] == "hearthside" and \
                value["kind"] in {"overworld", "settlement"}:
            surface_by_region[value["region"]].append(value["id"])

    for region_index, region in enumerate(REGIONS):
        for sequence, (room_id, address, kind) in enumerate(
                SURFACE_SPECS[region]):
            value = room(
                room_id, kind, "hearthside", address, region)
            populate_surface(value, sequence, region_index)
            append_room(rooms, by_id, value)
            surface_by_region[region].append(room_id)

    campaign_chain = (
        [room_id for room_id, _, _ in
         SURFACE_SPECS["embercross-basin"]] +
        [room_id for region in REGIONS[1:]
         for room_id, _, _ in SURFACE_SPECS[region]]
    )
    connect(by_id, "ember-range-yard", campaign_chain[0], "east")
    boundary_requirements = {
        "sootbloom-west-bough":
            ["cold-spark-cleared", "beam-emitter"],
        "delta-west-lock": ["leaf-sigil", "cinder-charges"],
        "mesa-west-lift": ["wave-sigil", "magline"],
        "barrens-west-signal":
            ["leaf-sigil", "wave-sigil", "peak-sigil",
             "phase-dial", "echo-stabilizer"],
        "frostline-south-gate": ["rail-core", "hearth-prism"],
    }
    for first, second in zip(campaign_chain, campaign_chain[1:]):
        connect(
            by_id, first, second, "east",
            boundary_requirements.get(second))
    for region in REGIONS:
        region_rooms = [
            room_id for room_id, _, _ in SURFACE_SPECS[region]]
        if region == "sootbloom-canopy":
            connect(
                by_id, region_rooms[0],
                region_rooms[len(region_rooms) // 2], "south")
        else:
            connect_available(
                by_id, region_rooms[0],
                region_rooms[len(region_rooms) // 2])

    connect_available(
        by_id, "canopy-cistern", "caravan-spur",
        ["phase-dial", "leaf-sigil"])
    connect_available(
        by_id, "windbreak-steps", "slagway-fork",
        ["forge-paws", "phase-dial"])
    connect_available(
        by_id, "tideglass-bank", "snowmelt-stairs",
        ["magline", "arcstep-soles"])
    connect(
        by_id, "returning-star-vista", "common-hearth-door", "north",
        ["rail-core", "crown-core", "phase-dial"])

    echo_sources: list[str] = [
        "crash-hollow", "embercross-east", "cold-spark-approach",
        "beacon-terrace", "signal-overlook", "old-switchyard",
        "parallax-gate", "common-hearth-door",
    ]
    for region in REGIONS[1:]:
        echo_sources.extend(surface_by_region[region][:8])
    if len(echo_sources) != 48:
        raise ValueError("Echo source selection must contain 48 rooms")
    echo_ids: list[str] = []
    phase_sources = {
        "parallax-gate", "mosswire-square", "coilport-quay",
        "bellows-reach-observatory", "cinderrail-outpost",
        "frostline-refuge", "common-hearth-door",
    }
    for sequence, source_id in enumerate(echo_sources):
        source = by_id[source_id]
        echo_id = f"echo-{source_id}"
        value = room(
            echo_id, "overworld", "echo",
            tuple(source["address"]), source["region"], "echo")
        value["echo_changed"] = True
        value["enemies"] = [
            enemy(15 + sequence, 0, 1),
        ]
        if sequence % 6 == 4:
            value["enemies"].append(enemy(16 + sequence, 1, 1))
        if source_id in phase_sources:
            value["phase_gate"] = True
            source["phase_gate"] = True
        append_room(rooms, by_id, value)
        echo_ids.append(echo_id)
    for first, second in zip(echo_ids, echo_ids[1:]):
        gate_by_index = {
            1: "echo-scanner",
            9: "cinder-charges",
            17: "magline",
            25: "forge-paws",
            33: "hearth-prism",
            41: "arcstep-soles",
        }
        connect(
            by_id, first, second, "east",
            gate_by_index.get(echo_ids.index(first)))

    interior_specs = [
        ("parallax-station", "storm-calibrator",
         ["leaf-sigil", "wave-sigil", "peak-sigil"],
         [
             pickup("venn-echo-stabilizer", "echo-stabilizer", 160, 144),
             pickup("venn-phase-dial", "phase-dial", 256, 144),
             pickup("venn-tuner-whistle", "tuner-whistle", 352, 144),
         ],
         [("venn-parallax", 6)]),
        ("skiff-workshop", "skiff-ridge", "echo-scanner",
         [pickup("skiff-capacitor-shard", "capacitor-shard")],
         [("brann-field-note", 0)]),
        ("charcoal-cellar", "charcoal-orchard", "cinder-charges",
         [pickup("charcoal-focusing-coil", "focusing-coil")], []),
        ("aqueduct-cache", "embercross-aqueduct", "magline",
         [pickup("aqueduct-sparks", "sparks")], []),
        ("mosswire-teahouse", "mosswire-square", "echo-scanner",
         [pickup("teahouse-health", "health")], [("mallow-at-tea", 5)]),
        ("glassroot-hollow", "lanterncap-grove", "cinder-charges",
         [pickup("glassroot-capacitor", "capacitor-shard")], []),
        ("briar-cache", "brittle-bark-gate", "forge-paws",
         [pickup("briar-emberguard", "emberguard-plate")], []),
        ("coilport-switchhouse", "coilport-quay", None,
         [pickup("switchhouse-charge", "charge")], [("nema-switchhouse", 7)]),
        ("drained-pump-room", "lowwater-crossing", "current-proof",
         [pickup("pump-focusing-coil", "focusing-coil")], []),
        ("reedwire-grotto", "reedwire-bank", "magline",
         [pickup("reedwire-sparks", "sparks")], []),
        ("observatory-annex", "bellows-reach-observatory", "echo-scanner",
         [pickup("annex-health", "health")], [("orris-annex", 10)]),
        ("shardfall-cave", "shardstep-terrace", "forge-paws",
         [pickup("shardfall-capacitor", "capacitor-shard")], []),
        ("lift-counterweight-room", "collapsed-lift", "magline",
         [pickup("lift-emberguard", "emberguard-plate")], []),
        ("outpost-bunkhouse", "cinderrail-outpost", "arcstep-soles",
         [pickup("bunkhouse-health", "health")], [("pepper-bunkhouse", 2)]),
        ("kiln-inspection-bay", "heatless-kiln", "hearth-prism",
         [pickup("kiln-charge", "charge")], []),
        ("freight-ledger-room", "ember-freight-cut", "echo-scanner",
         [pickup("freight-sparks", "sparks")], []),
        ("refuge-warmroom", "frostline-refuge", "arcstep-soles",
         [pickup("warmroom-health", "health")], [("sura-warmroom", 4)]),
        ("blackfrost-den", "blackfrost-ledge",
         ["hearth-prism", "arcstep-soles"],
         [pickup("den-capacitor", "capacitor-shard")], []),
        ("antenna-maintenance-room", "antenna-ruins", "arcstep-soles",
         [pickup("antenna-sparks", "sparks")], []),
    ]
    for index, (room_id, surface, requirement, pickups, npcs) in enumerate(
            interior_specs):
        source = by_id[surface]
        direction = "south"
        if any(exit_data["direction"] == direction
               for exit_data in source["exits"]):
            direction = "north"
        value = room(
            room_id, "cave", "hearthside",
            (index % 16, index % 8), source["region"])
        value["pickups"] = pickups
        value["npcs"] = [
            {"id": npc_id, "position": [256, 176],
             "atlas_index": atlas_index}
            for npc_id, atlas_index in npcs
        ]
        if not npcs and index % 3 != 0:
            value["enemies"] = [enemy(index + 4, 0)]
        if room_id == "coilport-switchhouse":
            value["minigame"] = "circuit-weave"
        append_room(rooms, by_id, value)
        connect(by_id, surface, room_id, direction, requirement)

    by_id["relay-run-platform"]["minigame"] = "relay-run"

    add_main_lair(
        rooms, by_id, site="rootglass-foundry", site_index=1,
        region="sootbloom-canopy", surface="rootglass-verge",
        tool_kind="cinder-charges", boss_name="rootglass-hart",
        boss_index=0, grants=["leaf-sigil", "relay-any"],
        enemy_offset=0)
    add_main_lair(
        rooms, by_id, site="tidecoil-pumpworks", site_index=2,
        region="copperwash-delta", surface="tidecoil-spillway",
        tool_kind="magline", boss_name="tidecoil-leviathan",
        boss_index=1, grants=["wave-sigil", "relay-any"],
        enemy_offset=3)
    by_id["tidecoil-pumpworks-schematic-cache"]["pickups"].append(
        pickup("nema-currentproof-furweave", "current-proof", 256, 208))
    add_main_lair(
        rooms, by_id, site="bellows-engine", site_index=3,
        region="glasswind-mesa", surface="bellows-gantry",
        tool_kind="forge-paws", boss_name="bellows-colossus",
        boss_index=2, grants=["peak-sigil", "relay-any"],
        enemy_offset=6)
    add_main_lair(
        rooms, by_id, site="furnace-cathedral", site_index=4,
        region="cinderrail-barrens", surface="choir-switchyard",
        tool_kind="hearth-prism", boss_name="furnace-choir",
        boss_index=3, grants="rail-core", enemy_offset=9)
    add_main_lair(
        rooms, by_id, site="aurora-array", site_index=5,
        region="frostline-crown", surface="aurora-roost",
        tool_kind="arcstep-soles", boss_name="aurora-crown-roc",
        boss_index=4, grants="crown-core", enemy_offset=12)
    by_id["aurora-array-schematic-cache"]["pickups"].append(
        pickup("isen-currentproof-furweave", "current-proof", 256, 208))
    add_final_complex(rooms, by_id)

    for value in rooms:
        value.setdefault("site", None)
        value.setdefault("site_index", -1)
        value.setdefault("phase_gate", False)
        value.setdefault("minigame", None)
        value.setdefault("echo_changed", False)
        value.setdefault("shop", False)
        value.setdefault("boss", False)
    author_rooms.author_all(data)
    return data


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "source", nargs="?", default="content/vertical_slice.json")
    parser.add_argument(
        "output", nargs="?", default="content/world.json")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    source = Path(args.source)
    output = Path(args.output)
    base = json.loads(source.read_text(encoding="utf-8"))
    campaign = build_campaign(base)
    rendered = json.dumps(
        campaign, indent=2, ensure_ascii=True) + "\n"
    if args.check:
        if not output.exists() or \
                output.read_text(encoding="utf-8") != rendered:
            raise ValueError(
                "campaign data is stale; run make world")
    elif not output.exists() or \
            output.read_text(encoding="utf-8") != rendered:
        output.write_text(rendered, encoding="utf-8")
    print(
        f"campaign build passed: {len(campaign['rooms'])} rooms, "
        f"{sum(len(value['pickups']) for value in campaign['rooms'])} "
        "pickups")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
