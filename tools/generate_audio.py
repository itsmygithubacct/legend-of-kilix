#!/usr/bin/env python3
"""Build the deterministic Legend of Kilix production sound library.

The game owns this cue map and python_sound_generator owns synthesis and the
approved recording banks.  Keeping the map here makes gameplay names stable
without teaching a general-purpose generator about one game's content model.
"""

from __future__ import annotations

import argparse
import array
import hashlib
import json
import random
import subprocess
import sys
import wave
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Sequence

import numpy as np

import scanner_safe


BASE_SEED = 0x4845415254  # Stable field-bank seed ("HEART").
SAMPLE_RATE = 44_100
GAME_ROOT = Path(__file__).resolve().parents[1]
MINIMAX_MUSIC_SOURCE = Path(
    "assets/audio/source/minimax/common-roads.mp3"
)
MINIMAX_MUSIC_MODEL = "music-2.5+"
MINIMAX_MUSIC_PROMPT = (
    "Original instrumental video-game exploration theme for an offbeat "
    "post-industrial cat wanderer called Kilix. Warm adventurous psychedelic "
    "folk-electronica with a memorable four-note rising spark motif, plucked "
    "dulcimer and guitar, hand percussion, woody bass, luminous analog "
    "synthesizers, and occasional restrained brass. Cinematic but playful, "
    "rich organic studio production, moderate 104 BPM in D minor with hopeful "
    "modal shifts. Designed as seamless background music: immediate musical "
    "opening, steady energy, no long intro, no finale or fade, no vocals, no "
    "lyrics, and no sound effects. A cohesive soundtrack suite with distinct "
    "exploration, town, mystery, and action passages."
)


@dataclass(frozen=True, slots=True)
class Layer:
    provider: str
    cue: str
    gain: float = 1.0
    offset: float = 0.0
    options: dict[str, Any] = field(default_factory=dict)


@dataclass(frozen=True, slots=True)
class CueSpec:
    cue_id: str
    folder: str
    description: str
    layers: tuple[Layer, ...]
    variations: int = 1
    loop: bool = False
    bus: str = "sfx"
    gain: float = 1.0
    priority: int = 50
    max_instances: int = 4
    cooldown_ms: int = 0
    peak_db: float = -4.0


def layer(
    provider: str,
    cue: str,
    gain: float = 1.0,
    offset: float = 0.0,
    **options: Any,
) -> Layer:
    return Layer(provider, cue, gain, offset, options)


def cue(
    cue_id: str,
    folder: str,
    description: str,
    *layers: Layer,
    variations: int = 1,
    loop: bool = False,
    bus: str = "sfx",
    gain: float = 1.0,
    priority: int = 50,
    max_instances: int = 4,
    cooldown_ms: int = 0,
    peak_db: float = -4.0,
) -> CueSpec:
    return CueSpec(
        cue_id,
        folder,
        description,
        tuple(layers),
        variations,
        loop,
        bus,
        gain,
        priority,
        max_instances,
        cooldown_ms,
        peak_db,
    )


def _specs() -> tuple[CueSpec, ...]:
    specs: list[CueSpec] = []

    # UI and dialogue -----------------------------------------------------
    specs += [
        cue("ui.cursor_move", "sfx/ui", "Move one menu selection.",
            layer("quirky", "cursor_move", style="lofi", intensity=0.65),
            variations=3, cooldown_ms=35, peak_db=-8.0),
        cue("ui.confirm", "sfx/ui", "Confirm a menu choice.",
            layer("rpg", "menu_confirm", theme="retro", intensity=0.75),
            variations=2, priority=60, peak_db=-7.0),
        cue("ui.cancel", "sfx/ui", "Cancel or close a menu.",
            layer("rpg", "menu_cancel", theme="retro", intensity=0.70),
            priority=60, peak_db=-8.0),
        cue("ui.error", "sfx/ui", "Rejected menu action.",
            layer("cyber", "terminal_error", style="electric", intensity=0.60),
            priority=65, cooldown_ms=100, peak_db=-8.0),
        cue("ui.pause_open", "sfx/ui", "Open the pause stack.",
            layer("rpg", "inventory_open", theme="retro", intensity=0.70),
            priority=70, max_instances=1, peak_db=-8.0),
        cue("ui.pause_close", "sfx/ui", "Close the pause stack.",
            layer("rpg", "inventory_close", theme="retro", intensity=0.70),
            priority=70, max_instances=1, peak_db=-8.0),
        cue("ui.inventory_open", "sfx/ui", "Open the tool inventory.",
            layer("rpg", "inventory_open", theme="fantasy", intensity=0.80),
            priority=65, max_instances=1, peak_db=-7.0),
        cue("ui.inventory_close", "sfx/ui", "Close the tool inventory.",
            layer("rpg", "inventory_close", theme="fantasy", intensity=0.80),
            priority=65, max_instances=1, peak_db=-7.0),
        cue("ui.map_open", "sfx/ui", "Open the world or lair map.",
            layer("cyber", "hologram_open", style="noir", intensity=0.65),
            priority=65, max_instances=1, peak_db=-8.0),
        cue("ui.map_close", "sfx/ui", "Close the world or lair map.",
            layer("cyber", "hologram_close", style="noir", intensity=0.65),
            priority=65, max_instances=1, peak_db=-8.0),
        cue("ui.dialogue_open", "sfx/ui", "Open a conversation panel.",
            layer("quirky", "dialogue_open", style="suburban", intensity=0.62),
            priority=55, max_instances=1, peak_db=-9.0),
        cue("ui.text_kilix", "sfx/dialogue", "Kilix dialogue glyph.",
            layer("quirky", "text_blip", style="psychedelic", intensity=0.58),
            variations=5, max_instances=2, cooldown_ms=22, peak_db=-12.0),
        cue("ui.text_npc_warm", "sfx/dialogue", "Warm civilian dialogue glyph.",
            layer("rpg", "text_blip", theme="fantasy", intensity=0.52),
            variations=4, max_instances=2, cooldown_ms=24, peak_db=-13.0),
        cue("ui.text_npc_dry", "sfx/dialogue", "Dry comic NPC dialogue glyph.",
            layer("quirky", "text_blip", style="lofi", intensity=0.50),
            variations=4, max_instances=2, cooldown_ms=24, peak_db=-13.0),
        cue("ui.text_machine", "sfx/dialogue", "Terminal or machine dialogue glyph.",
            layer("cyber", "dialogue_blip", style="corporate", intensity=0.48),
            variations=4, max_instances=2, cooldown_ms=24, peak_db=-13.0),
        cue("ui.objective_update", "sfx/ui", "Quest or objective text changed.",
            layer("cyber", "objective_update", style="electric", intensity=0.68),
            priority=70, max_instances=1, peak_db=-7.0),
        cue("ui.save_complete", "sfx/ui", "Durable save committed.",
            layer("quirky", "save_complete", style="suburban", intensity=0.70),
            priority=80, max_instances=1, peak_db=-7.0),
        cue("ui.exclamation", "sfx/ui", "NPC surprise or comic reaction.",
            layer("quirky", "exclamation", style="psychedelic", intensity=0.78),
            variations=2, priority=60, peak_db=-7.0),
    ]

    # Movement and physical Foley ----------------------------------------
    for surface, name, description in (
        ("grass", "grass", "Padded pawstep through grass."),
        ("dirt", "dirt", "Padded pawstep on packed soil."),
        ("concrete", "stone", "Padded pawstep on stone."),
        ("wood", "wood", "Padded pawstep on a wooden floor."),
        ("metal", "metal", "Padded pawstep on metal plate."),
        ("gravel", "gravel", "Padded pawstep through loose grit."),
        ("snow", "snow", "Padded pawstep through frost and snow."),
    ):
        specs.append(cue(
            f"movement.step_{name}", "sfx/movement", description,
            layer("footsteps", surface, footwear="barefoot", intensity=0.68,
                  variation=0.82),
            variations=4, max_instances=4, cooldown_ms=45, peak_db=-9.0,
        ))
    specs += [
        cue("movement.cloth_rustle", "sfx/movement", "Kilix gear and coat shift.",
            layer("ninja", "cloth_rustle", style="shadow", intensity=0.58,
                  foley_mix=0.82),
            variations=3, max_instances=2, cooldown_ms=90, peak_db=-11.0),
        cue("movement.soft_land", "sfx/movement", "Controlled short landing.",
            layer("ninja", "soft_land", style="shadow", intensity=0.62,
                  foley_mix=0.85),
            variations=3, priority=55, peak_db=-7.0),
        cue("movement.hard_land", "sfx/movement", "Heavy landing from a drop.",
            layer("ninja", "hard_land", style="cinematic", intensity=0.88,
                  foley_mix=0.92),
            variations=3, priority=70, peak_db=-3.5),
        cue("movement.wade", "sfx/movement", "One step through shallow coolant.",
            layer("water", "wade", mass="body", intensity=0.58),
            variations=4, max_instances=3, cooldown_ms=70, peak_db=-8.0),
        cue("movement.deep_water", "sfx/movement", "Enter or surge through deep coolant.",
            layer("water", "splash", mass="body", intensity=0.72),
            variations=3, priority=60, peak_db=-6.0),
        cue("movement.arcstep", "sfx/movement", "Arcstep Soles burst across a lane.",
            layer("ninja", "wall_kick", 0.62, style="arcade", intensity=0.78,
                  foley_mix=0.45),
            layer("cyber", "overclock", 0.72, 0.015, style="electric",
                  intensity=0.72),
            variations=4, priority=75, max_instances=2, cooldown_ms=120,
            peak_db=-3.5),
        cue("movement.arcstep_impact", "sfx/movement", "Arcstep impact switch or enemy hit.",
            layer("ninja", "hard_land", 0.58, style="arcade", intensity=0.82,
                  foley_mix=0.72),
            layer("cyber", "armor_hit", 0.68, 0.018, style="electric",
                  intensity=0.80),
            variations=3, priority=78, peak_db=-3.0),
    ]

    # Rifle, player, enemies, and bosses ---------------------------------
    specs += [
        cue("combat.rifle_butt_swing", "sfx/combat", "Air and gear arc of the rifle-butt swing.",
            layer("cyber", "melee_swing", style="noir", intensity=0.78,
                  foley_mix=0.96),
            variations=5, priority=80, max_instances=3, cooldown_ms=80,
            peak_db=-2.5),
        cue("combat.rifle_butt_hit_enemy", "sfx/combat", "Rifle stock connects with an enemy.",
            layer("cyber", "melee_hit", style="noir", intensity=0.82,
                  foley_mix=0.96),
            variations=5, priority=82, max_instances=4, cooldown_ms=35,
            peak_db=-2.0),
        cue("combat.rifle_butt_hit_metal", "sfx/combat", "Rifle stock glances off metal.",
            layer("ninja", "katana_clash", style="cinematic", intensity=0.75,
                  foley_mix=0.90),
            variations=4, priority=80, peak_db=-2.5),
        cue("combat.rifle_butt_hit_stone", "sfx/combat", "Rifle stock strikes stone.",
            layer("ninja", "kunai_impact_stone", style="cinematic", intensity=0.78,
                  foley_mix=0.92),
            variations=4, priority=80, peak_db=-3.0),
        cue("combat.laser_launch", "sfx/combat", "Bright orange rifle muzzle pulse and beam launch.",
            layer("weapons", "laser", intensity=0.92),
            variations=5, priority=90, max_instances=3, cooldown_ms=70,
            peak_db=-1.5),
        cue("combat.laser_impact_enemy", "sfx/combat", "Laser energy lands on a vulnerable enemy.",
            layer("cyber", "magic_impact", 0.82, style="electric", intensity=0.84),
            layer("ninja", "blade_hit", 0.34, 0.004, style="arcade",
                  intensity=0.60, foley_mix=0.62),
            variations=5, priority=84, max_instances=4, cooldown_ms=30,
            peak_db=-2.0),
        cue("combat.laser_impact_metal", "sfx/combat", "Laser ricochet from metal plate.",
            layer("ninja", "shuriken_impact_metal", 0.68, style="arcade",
                  intensity=0.72, foley_mix=0.88),
            layer("magic", "bolt", 0.58, 0.008, style="holy", intensity=0.70),
            variations=4, priority=82, peak_db=-2.5),
        cue("combat.laser_impact_stone", "sfx/combat", "Laser cracks against masonry.",
            layer("ninja", "kunai_impact_stone", 0.68, style="arcade",
                  intensity=0.75, foley_mix=0.90),
            layer("magic", "bolt", 0.52, 0.006, style="arcane", intensity=0.68),
            variations=4, priority=82, peak_db=-3.0),
        cue("combat.laser_impact_shield", "sfx/combat", "Laser disperses against an energy ward.",
            layer("magic", "shield", 0.78, style="arcane", intensity=0.78),
            layer("cyber", "armor_hit", 0.46, 0.010, style="electric", intensity=0.66),
            variations=3, priority=86, peak_db=-2.5),
        cue("combat.dry_disabled_shot", "sfx/combat", "Emitter, vitality, or charge denies a shot.",
            layer("cyber", "dry_fire", style="noir", intensity=0.72),
            variations=3, priority=85, max_instances=1, cooldown_ms=120,
            peak_db=-6.0),
        cue("combat.guard_hit", "sfx/combat", "Emberguard Plate absorbs a marked hit.",
            layer("cyber", "armor_hit", style="noir", intensity=0.78),
            variations=4, priority=82, peak_db=-3.0),
        cue("combat.kilix_hurt", "sfx/combat", "Kilix takes damage.",
            layer("rpg", "player_hurt", theme="fantasy", intensity=0.82,
                  foley_mix=0.96),
            variations=5, priority=95, max_instances=1, cooldown_ms=150,
            peak_db=-2.5),
        cue("combat.kilix_defeat", "sfx/combat", "Kilix is defeated.",
            layer("quirky", "party_down", 0.66, style="lofi", intensity=0.75,
                  foley_mix=0.94),
            layer("magic", "dissolve", 0.72, 0.08, style="nature", intensity=0.62),
            priority=100, max_instances=1, peak_db=-3.5),
        cue("combat.enemy_notice", "sfx/combat", "Enemy notices Kilix.",
            layer("ninja", "detected", style="arcade", intensity=0.72,
                  foley_mix=0.34),
            variations=3, priority=70, max_instances=2, cooldown_ms=180,
            peak_db=-6.0),
        cue("combat.enemy_attack", "sfx/combat", "Generic enemy projectile or committed attack.",
            layer("rpg", "enemy_attack", theme="dark", intensity=0.78,
                  foley_mix=0.96),
            variations=4, priority=72, max_instances=4, cooldown_ms=60,
            peak_db=-5.0),
        cue("combat.enemy_hit", "sfx/combat", "Standard enemy damage response.",
            layer("rpg", "attack_hit", theme="dark", intensity=0.78,
                  foley_mix=0.96),
            variations=5, priority=76, max_instances=4, cooldown_ms=28,
            peak_db=-4.0),
        cue("combat.enemy_defeat", "sfx/combat", "Standard enemy defeat burst.",
            layer("rpg", "enemy_defeat", 0.76, theme="retro", intensity=0.76,
                  foley_mix=0.96),
            layer("magic", "dissolve", 0.55, 0.015, style="shadow", intensity=0.58),
            variations=5, priority=78, max_instances=4, cooldown_ms=40,
            peak_db=-3.0),
        cue("combat.elite_defeat", "sfx/combat", "Elite enemy defeat flourish.",
            layer("rpg", "critical_hit", 0.56, theme="fantasy", intensity=0.82),
            layer("magic", "dissolve", 0.78, 0.035, style="arcane", intensity=0.78),
            variations=3, priority=86, peak_db=-2.0),
        cue("combat.encounter_start", "sfx/combat", "A room seals for combat.",
            layer("rpg", "battle_start", theme="dark", intensity=0.82),
            variations=2, priority=80, max_instances=1, peak_db=-4.0),
        cue("combat.encounter_clear", "sfx/combat", "A normal encounter clears.",
            layer("rpg", "victory", theme="retro", intensity=0.68),
            variations=2, priority=82, max_instances=1, peak_db=-5.0),
        cue("combat.boss_warning", "sfx/boss", "Boss wake-up and danger warning.",
            layer("quirky", "boss_start", 0.72, style="psychedelic", intensity=0.86),
            layer("ninja", "detected", 0.52, 0.025, style="cinematic",
                  intensity=0.90, foley_mix=0.46),
            priority=100, max_instances=1, peak_db=-1.5),
        cue("combat.boss_hit", "sfx/boss", "Boss armor or core takes damage.",
            layer("cyber", "armor_hit", 0.72, style="noir", intensity=0.92),
            layer("rpg", "critical_hit", 0.48, 0.012, theme="dark", intensity=0.72),
            variations=4, priority=90, max_instances=3, cooldown_ms=45,
            peak_db=-1.5),
        cue("combat.boss_phase", "sfx/boss", "Boss changes phase or exposes a core.",
            layer("cyber", "overclock", 0.72, style="electric", intensity=0.94),
            layer("magic", "charge", 0.70, 0.055, style="shadow", intensity=0.88),
            variations=2, priority=100, max_instances=1, peak_db=-1.5),
        cue("combat.boss_defeat", "sfx/boss", "Boss core collapses and the room releases.",
            layer("cyber", "emp_blast", 0.72, style="electric", intensity=0.94),
            layer("magic", "dissolve", 0.82, 0.09, style="holy", intensity=0.92),
            layer("rpg", "quest_complete", 0.58, 0.38, theme="fantasy",
                  intensity=0.86),
            variations=2, priority=100, max_instances=1, peak_db=-1.0),
    ]

    # Pickups, equipment, and progression --------------------------------
    specs += [
        cue("pickup.spark", "sfx/pickup", "Sparks currency pickup.",
            layer("rpg", "coin_pickup", theme="retro", intensity=0.68,
                  foley_mix=0.72),
            variations=4, priority=55, max_instances=5, cooldown_ms=25,
            peak_db=-6.0),
        cue("pickup.charge", "sfx/pickup", "Rifle charge cell pickup.",
            layer("cyber", "data_download", 0.70, style="electric", intensity=0.62),
            layer("rpg", "item_pickup", 0.46, 0.02, theme="retro", intensity=0.58),
            variations=4, priority=60, max_instances=4, peak_db=-5.0),
        cue("pickup.vitality", "sfx/pickup", "Small vitality refill.",
            layer("rpg", "heal_spell", theme="fantasy", intensity=0.58),
            variations=3, priority=65, max_instances=3, peak_db=-6.0),
        cue("pickup.core_fragment", "sfx/pickup", "One quarter of a Hearth Core.",
            layer("rpg", "experience_gain", theme="fantasy", intensity=0.78),
            variations=2, priority=72, max_instances=1, peak_db=-4.0),
        cue("pickup.hearth_core", "sfx/pickup", "Maximum vitality increases.",
            layer("rpg", "level_up", theme="fantasy", intensity=0.92),
            priority=92, max_instances=1, peak_db=-2.5),
        cue("pickup.capacitor_shard", "sfx/pickup", "Charge capacity fragment.",
            layer("cyber", "implant_activate", 0.66, style="electric", intensity=0.70),
            layer("rpg", "experience_gain", 0.48, 0.035, theme="retro",
                  intensity=0.70),
            variations=2, priority=75, max_instances=1, peak_db=-4.0),
        cue("pickup.circuit_key", "sfx/pickup", "Local lair Circuit Key.",
            layer("rpg", "door_unlock", theme="fantasy", intensity=0.74,
                  foley_mix=0.72),
            variations=2, priority=75, max_instances=1, peak_db=-4.0),
        cue("pickup.vault_seal", "sfx/pickup", "Major lair Vault Seal.",
            layer("rpg", "quest_complete", theme="dark", intensity=0.84),
            priority=88, max_instances=1, peak_db=-3.0),
        cue("pickup.site_schematic", "sfx/pickup", "Lair map schematic acquired.",
            layer("cyber", "data_download", 0.68, style="noir", intensity=0.72),
            layer("rpg", "item_pickup", 0.52, 0.04, theme="fantasy", intensity=0.64),
            priority=78, max_instances=1, peak_db=-4.0),
        cue("pickup.pulse_locator", "sfx/pickup", "Boss and cache locator acquired.",
            layer("cyber", "scan_ping", 0.72, style="electric", intensity=0.72),
            layer("rpg", "secret_found", 0.48, 0.055, theme="retro", intensity=0.62),
            priority=78, max_instances=1, peak_db=-4.0),
        cue("pickup.relay_sigil", "sfx/pickup", "One regional relay is restored.",
            layer("rpg", "quest_complete", theme="fantasy", intensity=0.92),
            priority=94, max_instances=1, peak_db=-2.0),
        cue("pickup.beacon_core", "sfx/pickup", "Beacon Core recovered.",
            layer("rpg", "level_up", 0.72, theme="dark", intensity=0.94),
            layer("magic", "heal", 0.60, 0.18, style="holy", intensity=0.84),
            priority=96, max_instances=1, peak_db=-1.5),
        cue("pickup.beam_emitter", "sfx/pickup", "Beam Emitter unlocks full-vitality laser fire.",
            layer("cyber", "implant_activate", 0.72, style="electric", intensity=0.90),
            layer("rpg", "magic_learn", 0.68, 0.08, theme="fantasy", intensity=0.90),
            priority=100, max_instances=1, peak_db=-1.5),
        cue("pickup.tool_acquired", "sfx/pickup", "Permanent adventure tool raised overhead.",
            layer("rpg", "magic_learn", 0.72, theme="fantasy", intensity=0.92),
            layer("quirky", "item_get", 0.54, 0.085, style="psychedelic", intensity=0.76),
            priority=100, max_instances=1, peak_db=-1.5),
        cue("pickup.secret_found", "sfx/pickup", "Hidden route or cache discovered.",
            layer("rpg", "secret_found", theme="fantasy", intensity=0.78),
            variations=2, priority=82, max_instances=1, peak_db=-3.5),
        cue("pickup.chest_open", "sfx/pickup", "Vault cache or chest opens.",
            layer("rpg", "chest_open", theme="fantasy", intensity=0.82,
                  foley_mix=0.78),
            variations=2, priority=78, max_instances=1, peak_db=-4.0),
        cue("pickup.canister_use", "sfx/pickup", "Field Canister opens and applies its contents.",
            layer("rpg", "potion_drink", theme="fantasy", intensity=0.72,
                  foley_mix=0.74),
            variations=2, priority=78, max_instances=1, peak_db=-5.0),
        cue("pickup.full_heal", "sfx/pickup", "Vitality restored to full laser eligibility.",
            layer("magic", "heal", style="holy", intensity=0.80),
            variations=2, priority=82, max_instances=1, peak_db=-4.0),
        cue("pickup.charge_refill", "sfx/pickup", "Rifle capacitor fully refilled.",
            layer("magic", "charge", 0.72, style="arcane", intensity=0.70),
            layer("cyber", "overclock", 0.48, 0.045, style="electric", intensity=0.62),
            variations=2, priority=78, max_instances=1, peak_db=-4.0),
    ]

    # Six selectable tools, world layers, and transit --------------------
    specs += [
        cue("tool.scanner_ping", "sfx/tools", "Echo Scanner active pulse.",
            layer("cyber", "scan_ping", style="electric", intensity=0.72),
            variations=3, priority=72, max_instances=2, cooldown_ms=180,
            peak_db=-5.0),
        cue("tool.scanner_reveal", "sfx/tools", "Scanner confirms a circuit, clue, or weakness.",
            layer("cyber", "hack_success", 0.72, style="electric", intensity=0.78),
            layer("rpg", "secret_found", 0.48, 0.055, theme="retro", intensity=0.62),
            variations=2, priority=80, peak_db=-3.5),
        cue("tool.scanner_fail", "sfx/tools", "Scanner finds no legal target.",
            layer("cyber", "hack_failure", style="noir", intensity=0.58),
            variations=2, priority=64, max_instances=1, cooldown_ms=180,
            peak_db=-7.0),
        cue("tool.cinder_place", "sfx/tools", "Place a Cinder Charge.",
            layer("ninja", "smoke_bomb", style="shadow", intensity=0.56,
                  foley_mix=0.52),
            variations=3, priority=72, max_instances=2, peak_db=-6.0),
        cue("tool.cinder_fuse", "sfx/tools", "Cinder Charge fuse warning tick.",
            layer("cyber", "trace_warning", style="electric", intensity=0.58),
            variations=3, priority=78, max_instances=3, cooldown_ms=90,
            peak_db=-7.0),
        cue("tool.cinder_explode", "sfx/tools", "Cinder Charge breach and area blast.",
            layer("fire", "fire_explosion", scale="bonfire", intensity=0.86),
            variations=4, priority=100, max_instances=2, cooldown_ms=120,
            peak_db=-1.0),
        cue("tool.forge_push", "sfx/tools", "Forge Paws shove a marked heavy object.",
            layer("ninja", "rope_tension", 0.58, style="cinematic", intensity=0.72,
                  foley_mix=0.78),
            layer("cyber", "melee_hit", 0.46, 0.10, style="noir", intensity=0.70),
            variations=3, priority=72, peak_db=-4.0),
        cue("tool.forge_lift", "sfx/tools", "Forge Paws lift or lock a heavy object.",
            layer("ninja", "rope_tension", style="cinematic", intensity=0.82,
                  foley_mix=0.88),
            variations=3, priority=72, peak_db=-4.0),
        cue("tool.forge_slam", "sfx/tools", "Forge Paws ground slam.",
            layer("ninja", "hard_land", 0.78, style="cinematic", intensity=0.96,
                  foley_mix=0.96),
            layer("cyber", "melee_hit", 0.58, 0.012, style="noir", intensity=0.92),
            variations=4, priority=96, max_instances=2, cooldown_ms=100,
            peak_db=-1.0),
        cue("tool.magline_fire", "sfx/tools", "Magline hook leaves the rifle mount.",
            layer("ninja", "grappling_hook_throw", style="arcade", intensity=0.78,
                  foley_mix=0.70),
            variations=4, priority=80, max_instances=2, cooldown_ms=90,
            peak_db=-3.0),
        cue("tool.magline_latch", "sfx/tools", "Magline catches a marked anchor or object.",
            layer("ninja", "grappling_hook_latch", style="cinematic", intensity=0.82,
                  foley_mix=0.94),
            variations=4, priority=82, max_instances=2, peak_db=-2.5),
        cue("tool.magline_retract", "sfx/tools", "Magline cable tensions and reels.",
            layer("ninja", "rope_tension", style="shadow", intensity=0.72,
                  foley_mix=0.88),
            variations=3, priority=72, max_instances=2, cooldown_ms=90,
            peak_db=-5.0),
        cue("tool.prism_cast", "sfx/tools", "Hearth Prism projects heat and light.",
            layer("magic", "cast", 0.76, style="holy", intensity=0.82),
            layer("fire", "fireball", 0.48, 0.05, scale="torch", intensity=0.58),
            variations=4, priority=82, max_instances=2, cooldown_ms=90,
            peak_db=-2.5),
        cue("tool.prism_ignite", "sfx/tools", "Hearth Prism lights a relay or brazier.",
            layer("fire", "ignite", scale="campfire", intensity=0.72),
            variations=3, priority=82, peak_db=-3.0),
        cue("tool.prism_melt", "sfx/tools", "Frost, thermal ink, or a cold ward gives way.",
            layer("fire", "extinguish", 0.62, scale="torch", intensity=0.62),
            layer("magic", "dissolve", 0.66, 0.03, style="nature", intensity=0.62),
            variations=3, priority=74, peak_db=-5.0),
        cue("tool.phase_enter", "sfx/tools", "Phase Dial enters the Echo Layer.",
            layer("magic", "teleport", 0.82, style="shadow", intensity=0.88),
            layer("cyber", "jack_in", 0.48, 0.025, style="noir", intensity=0.72),
            variations=3, priority=96, max_instances=1, peak_db=-2.0),
        cue("tool.phase_return", "sfx/tools", "Return Ping restores Hearthside.",
            layer("magic", "teleport", 0.82, style="holy", intensity=0.82),
            layer("cyber", "connection_open", 0.44, 0.035, style="electric",
                  intensity=0.62),
            variations=3, priority=96, max_instances=1, peak_db=-2.5),
        cue("tool.phase_denied", "sfx/tools", "Phase travel is unsafe or blocked.",
            layer("cyber", "connection_lost", style="noir", intensity=0.68),
            variations=2, priority=78, max_instances=1, cooldown_ms=250,
            peak_db=-6.0),
        cue("tool.whistle_call", "sfx/tools", "Tuner Whistle calls beacon transit.",
            layer("rpg", "summon_charge", 0.62, theme="fantasy", intensity=0.78),
            layer("magic", "charge", 0.58, 0.09, style="nature", intensity=0.68),
            variations=2, priority=88, max_instances=1, peak_db=-3.5),
        cue("tool.transit_arrive", "sfx/tools", "Beacon transport arrives at a stop.",
            layer("cyber", "transport_arrive", 0.72, style="noir", intensity=0.78),
            layer("rpg", "summon_appear", 0.52, 0.08, theme="fantasy", intensity=0.70),
            variations=2, priority=88, max_instances=1, peak_db=-3.0),
    ]

    # Doors, puzzles, services, and world feedback -----------------------
    specs += [
        cue("world.door_open", "sfx/world", "Ordinary door opens.",
            layer("rpg", "door_open", theme="fantasy", intensity=0.74),
            variations=3, priority=65, max_instances=2, peak_db=-5.0),
        cue("world.door_close", "sfx/world", "Ordinary or combat door closes.",
            layer("ninja", "sliding_door", style="cinematic", intensity=0.72,
                  foley_mix=0.92),
            variations=3, priority=68, max_instances=2, peak_db=-5.0),
        cue("world.door_locked", "sfx/world", "Locked door rejects interaction.",
            layer("rpg", "menu_error", 0.48, theme="dark", intensity=0.64),
            layer("ninja", "secret_panel", 0.62, 0.01, style="shadow",
                  intensity=0.52, foley_mix=0.82),
            variations=2, priority=66, max_instances=1, cooldown_ms=180,
            peak_db=-6.0),
        cue("world.switch_toggle", "sfx/world", "Lever or wall switch toggles.",
            layer("rpg", "switch_toggle", theme="retro", intensity=0.72),
            variations=3, priority=68, peak_db=-5.0),
        cue("world.pressure_plate", "sfx/world", "Pressure plate settles into place.",
            layer("ninja", "secret_panel", style="cinematic", intensity=0.62,
                  foley_mix=0.88),
            variations=3, priority=65, peak_db=-5.0),
        cue("world.puzzle_solve", "sfx/world", "Room puzzle reaches a valid solved state.",
            layer("rpg", "puzzle_solve", theme="fantasy", intensity=0.86),
            variations=2, priority=86, max_instances=1, peak_db=-3.0),
        cue("world.stone_push", "sfx/world", "Heavy stone or counterweight moves.",
            layer("ninja", "rope_tension", 0.55, style="cinematic", intensity=0.76,
                  foley_mix=0.86),
            layer("ninja", "kunai_impact_stone", 0.42, 0.22, style="shadow",
                  intensity=0.58, foley_mix=0.90),
            variations=3, priority=68, max_instances=2, peak_db=-5.0),
        cue("world.brittle_break", "sfx/world", "Cinder Charge breaks a brittle seam.",
            layer("ninja", "bamboo_break", style="cinematic", intensity=0.88,
                  foley_mix=0.94),
            variations=4, priority=84, max_instances=3, peak_db=-2.0),
        cue("world.terminal_open", "sfx/world", "Old terminal or circuit panel activates.",
            layer("cyber", "terminal_confirm", style="corporate", intensity=0.65),
            variations=2, priority=64, peak_db=-6.0),
        cue("world.beacon_ignite", "sfx/world", "Beacon hearth catches and stabilizes.",
            layer("fire", "ignite", 0.74, scale="bonfire", intensity=0.90),
            layer("magic", "shield", 0.62, 0.12, style="holy", intensity=0.84),
            priority=98, max_instances=1, peak_db=-1.5),
        cue("world.beacon_restored", "sfx/world", "Regional beacon restoration completes.",
            layer("rpg", "quest_complete", 0.74, theme="fantasy", intensity=0.94),
            layer("magic", "heal", 0.64, 0.16, style="holy", intensity=0.88),
            priority=100, max_instances=1, peak_db=-1.0),
        cue("world.hazard_hit", "sfx/world", "Environmental heat, current, or machinery hit.",
            layer("cyber", "emp_blast", 0.58, style="electric", intensity=0.70),
            layer("rpg", "player_hurt", 0.54, 0.02, theme="dark", intensity=0.62),
            variations=4, priority=88, max_instances=1, cooldown_ms=120,
            peak_db=-2.5),
        cue("service.interact", "sfx/service", "NPC or service interaction accepted.",
            layer("rpg", "dialogue_open", theme="retro", intensity=0.52),
            variations=2, priority=55, peak_db=-8.0),
        cue("service.purchase", "sfx/service", "Shop purchase succeeds.",
            layer("rpg", "purchase", theme="fantasy", intensity=0.72,
                  foley_mix=0.72),
            variations=2, priority=70, peak_db=-5.0),
        cue("service.purchase_denied", "sfx/service", "Insufficient Sparks or unavailable stock.",
            layer("quirky", "atm", style="lofi", intensity=0.58),
            variations=2, priority=65, peak_db=-7.0),
        cue("service.shop_open", "sfx/service", "Shop inventory opens.",
            layer("quirky", "shop", style="suburban", intensity=0.66),
            priority=65, max_instances=1, peak_db=-6.0),
        cue("service.inn_rest", "sfx/service", "Rest service restores Kilix.",
            layer("rpg", "rest", theme="fantasy", intensity=0.70),
            priority=80, max_instances=1, peak_db=-5.0),
        cue("service.quest_accept", "sfx/service", "Optional quest accepted.",
            layer("rpg", "quest_accept", theme="retro", intensity=0.66),
            priority=72, max_instances=1, peak_db=-5.0),
        cue("service.quest_complete", "sfx/service", "Optional quest completed.",
            layer("rpg", "quest_complete", theme="fantasy", intensity=0.78),
            priority=82, max_instances=1, peak_db=-3.5),
    ]

    # Shared and game-specific minigame language -------------------------
    specs += [
        cue("minigame.countdown_tick", "sfx/minigame", "Countdown beat.",
            layer("cyber", "terminal_key", style="electric", intensity=0.64,
                  foley_mix=0.32),
            variations=3, priority=72, max_instances=1, cooldown_ms=120,
            peak_db=-6.0),
        cue("minigame.start", "sfx/minigame", "Challenge begins.",
            layer("quirky", "battle_start", style="psychedelic", intensity=0.78),
            priority=86, max_instances=1, peak_db=-3.0),
        cue("minigame.score", "sfx/minigame", "Ordinary score increment.",
            layer("quirky", "item_get", style="lofi", intensity=0.55),
            variations=4, priority=60, max_instances=4, cooldown_ms=28,
            peak_db=-7.0),
        cue("minigame.miss", "sfx/minigame", "Miss, collision, or invalid move.",
            layer("quirky", "gadget_break", style="lofi", intensity=0.58),
            variations=3, priority=72, max_instances=2, cooldown_ms=80,
            peak_db=-6.0),
        cue("minigame.medal_bronze", "sfx/minigame", "Bronze threshold reached.",
            layer("rpg", "experience_gain", theme="retro", intensity=0.62),
            priority=78, max_instances=1, peak_db=-5.0),
        cue("minigame.medal_silver", "sfx/minigame", "Silver threshold reached.",
            layer("rpg", "level_up", theme="retro", intensity=0.70),
            priority=82, max_instances=1, peak_db=-4.0),
        cue("minigame.medal_gold", "sfx/minigame", "Gold threshold reached.",
            layer("quirky", "victory", 0.64, style="psychedelic", intensity=0.86),
            layer("rpg", "level_up", 0.55, 0.05, theme="fantasy", intensity=0.82),
            priority=92, max_instances=1, peak_db=-2.0),
        cue("minigame.fail", "sfx/minigame", "Challenge result is below bronze.",
            layer("quirky", "surrender", style="lofi", intensity=0.62),
            priority=80, max_instances=1, peak_db=-5.0),
        cue("minigame.personal_best", "sfx/minigame", "A stored record improves.",
            layer("quirky", "inspire", 0.66, style="psychedelic", intensity=0.82),
            layer("rpg", "secret_found", 0.48, 0.04, theme="fantasy", intensity=0.72),
            priority=90, max_instances=1, peak_db=-2.5),
        cue("minigame.range_target", "sfx/minigame", "Ember Range target breaks.",
            layer("cyber", "ricochet", 0.62, style="electric", intensity=0.70),
            layer("quirky", "enemy_hit", 0.48, 0.012, style="lofi", intensity=0.62),
            variations=4, priority=68, max_instances=5, cooldown_ms=25,
            peak_db=-5.0),
        cue("minigame.range_bullseye", "sfx/minigame", "Valuable range sequence or bullseye.",
            layer("rpg", "critical_hit", theme="retro", intensity=0.82),
            variations=3, priority=78, max_instances=3, peak_db=-3.5),
        cue("minigame.range_no_miss", "sfx/minigame", "Ember Range no-miss bonus.",
            layer("quirky", "instant_win", style="psychedelic", intensity=0.82),
            priority=88, max_instances=1, peak_db=-2.5),
        cue("minigame.relay_checkpoint", "sfx/minigame", "Relay Run checkpoint or route token.",
            layer("cyber", "data_upload", style="electric", intensity=0.68),
            variations=3, priority=68, max_instances=2, peak_db=-5.0),
        cue("minigame.relay_collision", "sfx/minigame", "Signal ember loses stability.",
            layer("cyber", "implant_malfunction", style="noir", intensity=0.70),
            variations=3, priority=76, max_instances=1, cooldown_ms=100,
            peak_db=-5.0),
        cue("minigame.relay_delivery", "sfx/minigame", "Signal ember delivered.",
            layer("rpg", "vehicle_land", 0.58, theme="retro", intensity=0.72),
            layer("quirky", "victory", 0.62, 0.07, style="suburban", intensity=0.76),
            priority=88, max_instances=1, peak_db=-2.5),
        cue("minigame.circuit_rotate", "sfx/minigame", "Circuit Weave piece rotates.",
            layer("cyber", "terminal_key", style="corporate", intensity=0.56,
                  foley_mix=0.36),
            variations=4, priority=58, max_instances=2, cooldown_ms=35,
            peak_db=-8.0),
        cue("minigame.circuit_connect", "sfx/minigame", "A valid signal segment connects.",
            layer("cyber", "hack_progress", style="electric", intensity=0.62),
            variations=4, priority=65, max_instances=3, cooldown_ms=35,
            peak_db=-6.0),
        cue("minigame.circuit_overheat", "sfx/minigame", "Overheating node or invalid chain.",
            layer("cyber", "trace_warning", style="noir", intensity=0.74),
            variations=3, priority=78, max_instances=1, cooldown_ms=100,
            peak_db=-5.0),
        cue("minigame.circuit_complete", "sfx/minigame", "Circuit Weave board completes.",
            layer("cyber", "hack_success", 0.64, style="electric", intensity=0.82),
            layer("rpg", "puzzle_solve", 0.58, 0.08, theme="retro", intensity=0.78),
            priority=88, max_instances=1, peak_db=-2.5),
    ]

    # Seamless regional and gameplay beds. Every layer receives the same
    # requested length, so their shared wrap remains valid after mixing.
    seconds = 8.0
    specs += [
        cue("ambience.embercross", "ambience", "Warm basin wind, leaves, and a distant hearth.",
            layer("ambience", "forest", 0.72, seconds=seconds, intensity=0.45,
                  foliage=0.65),
            layer("fire", "burning", 0.25, scale="campfire", seconds=seconds),
            variations=2, loop=True, bus="ambience", gain=0.72, priority=20,
            max_instances=1, peak_db=-15.0),
        cue("ambience.sootbloom", "ambience", "Dense wet growth over a hollow cave breath.",
            layer("ambience", "forest", 0.72, seconds=seconds, intensity=0.68,
                  foliage=0.95),
            layer("ambience", "cave", 0.28, seconds=seconds, intensity=0.34),
            variations=2, loop=True, bus="ambience", gain=0.70, priority=20,
            max_instances=1, peak_db=-15.0),
        cue("ambience.copperwash", "ambience", "Canal pumps, water body, and old machinery.",
            layer("water", "aquarium", 0.72, mass="body", seconds=seconds,
                  intensity=0.66),
            layer("ambience", "mechanical", 0.30, seconds=seconds, intensity=0.46),
            variations=2, loop=True, bus="ambience", gain=0.70, priority=20,
            max_instances=1, peak_db=-16.0),
        cue("ambience.glasswind", "ambience", "Exposed mesa wind through singing hardware.",
            layer("ambience", "wind", 0.82, seconds=seconds, intensity=0.78,
                  foliage=0.05),
            layer("ambience", "mechanical", 0.20, seconds=seconds, intensity=0.30),
            variations=2, loop=True, bus="ambience", gain=0.68, priority=20,
            max_instances=1, peak_db=-15.0),
        cue("ambience.cinderrail", "ambience", "Loaded rail machinery above furnace fire.",
            layer("ambience", "mechanical", 0.76, seconds=seconds, intensity=0.72),
            layer("fire", "burning", 0.34, scale="bonfire", seconds=seconds),
            variations=2, loop=True, bus="ambience", gain=0.68, priority=20,
            max_instances=1, peak_db=-15.0),
        cue("ambience.frostline", "ambience", "Thin crown wind and a low antenna resonance.",
            layer("ambience", "wind", 0.82, seconds=seconds, intensity=0.88,
                  foliage=0.0),
            layer("ambience", "space", 0.24, seconds=seconds, intensity=0.28),
            variations=2, loop=True, bus="ambience", gain=0.66, priority=20,
            max_instances=1, peak_db=-16.0),
        cue("ambience.echo_layer", "ambience", "Hollow alternate-layer air and unstable signal hum.",
            layer("ambience", "space", 0.72, seconds=seconds, intensity=0.62),
            layer("magic", "shield_loop", 0.28, style="shadow", seconds=seconds,
                  intensity=0.58),
            variations=2, loop=True, bus="ambience", gain=0.66, priority=24,
            max_instances=1, peak_db=-16.0),
        cue("ambience.settlement", "ambience", "Indistinct town activity around a public hearth.",
            layer("ambience", "crowd", 0.76, seconds=seconds, intensity=0.46),
            layer("fire", "burning", 0.24, scale="campfire", seconds=seconds),
            variations=2, loop=True, bus="ambience", gain=0.64, priority=20,
            max_instances=1, peak_db=-16.0),
        cue("ambience.lair", "ambience", "Ancient built chamber with active machinery.",
            layer("ambience", "dungeon", 0.72, seconds=seconds, intensity=0.56),
            layer("ambience", "mechanical", 0.26, seconds=seconds, intensity=0.42),
            variations=2, loop=True, bus="ambience", gain=0.68, priority=20,
            max_instances=1, peak_db=-16.0),
        cue("ambience.boss_arena", "ambience", "Loaded machinery and subharmonic arena pressure.",
            layer("ambience", "mechanical", 0.70, seconds=seconds, intensity=0.92),
            layer("ambience", "space", 0.34, seconds=seconds, intensity=0.72),
            variations=2, loop=True, bus="ambience", gain=0.70, priority=26,
            max_instances=1, peak_db=-14.0),
        cue("ambience.beacon_hearth", "ambience", "Stable restored beacon fire and harmonic field.",
            layer("fire", "burning", 0.70, scale="bonfire", seconds=seconds),
            layer("magic", "shield_loop", 0.28, style="holy", seconds=seconds,
                  intensity=0.52),
            variations=2, loop=True, bus="ambience", gain=0.66, priority=20,
            max_instances=1, peak_db=-16.0),
    ]

    # MiniMax produced one original four-minute suite from the project prompt.
    # Phrase-aligned passages are mastered into distinct seamless scene loops.
    loop_seconds = 36.923077
    crossfade_seconds = 2.307692
    for mood, description, gain, start_seconds in (
        ("title", "Title and save-select loop.", 0.58, 0.0),
        ("settlement", "Playful settlement loop.", 0.58, 36.923077),
        ("echo", "Echo Layer exploration loop.", 0.56, 71.538462),
        ("lair", "Puzzle-lair loop.", 0.60, 110.769231),
        ("overworld", "Exploration loop for Hearthside routes.",
         0.62, 147.692308),
        ("boss", "Boss battle loop.", 0.66, 184.615385),
        ("minigame", "Fast minigame loop.", 0.62, 212.307692),
    ):
        specs.append(cue(
            f"music.{mood}", "music", description,
            layer(
                "minimax_music", "common-roads",
                start_seconds=start_seconds,
                seconds=loop_seconds,
                crossfade_seconds=crossfade_seconds,
            ),
            loop=True, bus="music", gain=gain, priority=10,
            max_instances=1, peak_db=-14.0,
        ))
    specs += [
        cue("music.defeat", "music", "Defeat scene sting.",
            layer("rpg", "defeat", theme="dark", intensity=0.84),
            bus="music", gain=0.72, priority=100, max_instances=1,
            peak_db=-5.0),
        cue("music.victory", "music", "Boss/finale victory scene sting.",
            layer("rpg", "victory", 0.72, theme="fantasy", intensity=0.92),
            layer("quirky", "victory", 0.44, 0.08, style="psychedelic",
                  intensity=0.78),
            bus="music", gain=0.72, priority=100, max_instances=1,
            peak_db=-3.0),
    ]

    return tuple(specs)


REQUIRED_COVERAGE: dict[str, tuple[str, ...]] = {
    "scope_minimum": (
        "ui.confirm", "movement.step_grass", "combat.rifle_butt_swing",
        "combat.rifle_butt_hit_enemy", "combat.dry_disabled_shot",
        "combat.laser_launch", "combat.laser_impact_enemy", "combat.enemy_hit",
        "combat.enemy_defeat", "combat.kilix_hurt", "combat.kilix_defeat",
        "pickup.spark", "pickup.charge", "pickup.circuit_key",
        "world.door_open", "pickup.secret_found", "pickup.tool_acquired",
        "combat.boss_warning", "combat.boss_defeat",
    ),
    "six_tools": (
        "tool.scanner_ping", "tool.scanner_reveal", "tool.cinder_place",
        "tool.cinder_explode", "tool.forge_push", "tool.forge_slam",
        "tool.magline_fire", "tool.magline_latch", "tool.prism_cast",
        "tool.prism_ignite", "movement.arcstep", "movement.arcstep_impact",
    ),
    "three_minigames": (
        "minigame.range_target", "minigame.range_bullseye",
        "minigame.relay_checkpoint", "minigame.relay_delivery",
        "minigame.circuit_rotate", "minigame.circuit_complete",
    ),
    "required_music_scenes": (
        "music.title", "music.overworld", "music.settlement", "music.lair",
        "music.boss", "music.defeat", "music.victory",
    ),
    "regions_and_layers": (
        "ambience.embercross", "ambience.sootbloom", "ambience.copperwash",
        "ambience.glasswind", "ambience.cinderrail", "ambience.frostline",
        "ambience.echo_layer", "ambience.settlement", "ambience.lair",
        "ambience.boss_arena", "ambience.beacon_hearth",
    ),
}


class SoundGenerator:
    def __init__(self, root: Path) -> None:
        self.root = root.resolve()
        if not (self.root / "python_sound_generator" / "__init__.py").is_file():
            raise ValueError(f"not a python_sound_generator checkout: {self.root}")
        sys.path.insert(0, str(self.root))

        from python_sound_generator._audio import dsp, loops, runtime
        from python_sound_generator.generators import cyberpunk_sound_generator
        from python_sound_generator.generators import fire_sound_generator
        from python_sound_generator.generators import footstep_generator
        from python_sound_generator.generators import magic_sound_generator
        from python_sound_generator.generators import ninja_sound_generator
        from python_sound_generator.generators import quirky_rpg_sound_generator
        from python_sound_generator.generators import rpg_sound_generator
        from python_sound_generator.generators import water_sounds_generator
        from python_sound_generator.generators import weapons_destruction_generator
        from python_sound_generator.generators.environment_ambience_generator import (
            Options as AmbienceOptions,
            render as render_ambience,
        )

        self.dsp = dsp
        self.loops = loops
        self.runtime = runtime
        self.rpg = rpg_sound_generator
        self.cyber = cyberpunk_sound_generator
        self.quirky = quirky_rpg_sound_generator
        self.ninja = ninja_sound_generator
        self.magic = magic_sound_generator
        self.fire = fire_sound_generator
        self.water = water_sounds_generator
        self.weapons = weapons_destruction_generator
        self.footsteps = footstep_generator
        self.AmbienceOptions = AmbienceOptions
        self.render_ambience = render_ambience

    def revision(self) -> str:
        result = subprocess.run(
            ["git", "rev-parse", "HEAD"], cwd=self.root,
            check=True, capture_output=True, text=True,
        )
        return result.stdout.strip()

    @staticmethod
    def _as_list(samples: Sequence[float]) -> list[float]:
        return [float(value) for value in samples]

    def render_layer(self, item: Layer, seed: int) -> tuple[list[float], tuple[str, ...]]:
        options = dict(item.options)
        provider = item.provider
        if provider == "rpg":
            result = self.rpg.generate_with_sources(item.cue, seed=seed, **options)
        elif provider == "cyber":
            result = self.cyber.generate_with_sources(item.cue, seed=seed, **options)
        elif provider == "quirky":
            result = self.quirky.generate_with_sources(item.cue, seed=seed, **options)
        elif provider == "ninja":
            result = self.ninja.generate_with_sources(item.cue, seed=seed, **options)
        elif provider == "weapons":
            weapon_options = self.weapons.Options(
                intensity=float(options.pop("intensity", 0.85)),
            )
            if options:
                raise ValueError(f"unused weapons options: {sorted(options)}")
            samples = self.weapons.render(
                item.cue, weapon_options, random.Random(seed)
            )
            return self._as_list(samples), ()
        elif provider == "magic":
            magic_options = self.magic.Options(
                style=self.magic.STYLES[options.pop("style", "arcane")],
                intensity=float(options.pop("intensity", 0.85)),
                seconds=options.pop("seconds", None),
            )
            if options:
                raise ValueError(f"unused magic options: {sorted(options)}")
            samples = self.magic.render(item.cue, magic_options, random.Random(seed))
            return self._as_list(samples), ()
        elif provider == "ambience":
            ambience_options = self.AmbienceOptions(**options)
            samples = self.render_ambience(
                item.cue, ambience_options, random.Random(seed)
            )
            return self._as_list(samples), ()
        elif provider == "fire":
            fire_options = self.fire.Options(
                scale=self.fire.SCALES[options.pop("scale", "campfire")],
                intensity=float(options.pop("intensity", 0.9)),
                seconds=options.pop("seconds", None),
            )
            if options:
                raise ValueError(f"unused fire options: {sorted(options)}")
            result = self.fire.render(
                item.cue, fire_options, __import__("numpy").random.default_rng(seed)
            )
        elif provider == "water":
            water_options = self.water.Options(
                mass=self.water.engine.MASSES[options.pop("mass", "body")],
                intensity=float(options.pop("intensity", 0.8)),
                seconds=options.pop("seconds", None),
            )
            if options:
                raise ValueError(f"unused water options: {sorted(options)}")
            result = self.water.render(
                item.cue, water_options, __import__("numpy").random.default_rng(seed)
            )
        elif provider == "footsteps":
            audio = self.footsteps.generate_footsteps(
                surface=item.cue,
                footwear=str(options.pop("footwear", "barefoot")),
                steps=1,
                tempo=112.0,
                intensity=float(options.pop("intensity", 0.68)),
                variation=float(options.pop("variation", 0.8)),
                stereo_width=0.0,
                sample_rate=SAMPLE_RATE,
                seed=seed,
                mono=True,
            )
            if options:
                raise ValueError(f"unused footstep options: {sorted(options)}")
            return self._as_list(audio.channels[0]), ()
        elif provider == "minimax_music":
            start_seconds = float(options.pop("start_seconds"))
            seconds = float(options.pop("seconds"))
            crossfade_seconds = float(options.pop("crossfade_seconds"))
            if options:
                raise ValueError(
                    f"unused MiniMax music options: {sorted(options)}"
                )
            return self.render_minimax_music(
                item.cue, start_seconds, seconds, crossfade_seconds
            ), ()
        else:
            raise ValueError(f"unknown audio provider {provider!r}")

        return self._as_list(result.samples), tuple(result.sources)

    def render_minimax_music(
        self,
        cue_name: str,
        start_seconds: float,
        seconds: float,
        crossfade_seconds: float,
    ) -> list[float]:
        if cue_name != "common-roads":
            raise ValueError(f"unknown MiniMax score source {cue_name!r}")
        if (
            start_seconds < 0.0 or seconds <= 0.0 or
            crossfade_seconds <= 0.0 or crossfade_seconds >= seconds
        ):
            raise ValueError("invalid MiniMax score window")
        source = GAME_ROOT / MINIMAX_MUSIC_SOURCE
        if not source.is_file():
            raise ValueError(
                f"missing project music source: {MINIMAX_MUSIC_SOURCE}"
            )
        frame_count = round(seconds * SAMPLE_RATE)
        fade_frames = round(crossfade_seconds * SAMPLE_RATE)
        decode_seconds = seconds + crossfade_seconds
        result = subprocess.run(
            [
                "ffmpeg", "-v", "error", "-nostdin",
                "-i", str(source),
                "-ss", f"{start_seconds:.6f}",
                "-t", f"{decode_seconds:.6f}",
                "-map", "0:a:0", "-ac", "1", "-ar", str(SAMPLE_RATE),
                "-f", "f32le", "-c:a", "pcm_f32le", "pipe:1",
            ],
            check=True,
            capture_output=True,
        )
        decoded = array.array("f")
        decoded.frombytes(result.stdout)
        if sys.byteorder != "little":
            decoded.byteswap()
        required_frames = frame_count + fade_frames
        if len(decoded) < required_frames:
            raise ValueError(
                f"MiniMax score window is short: wanted {required_frames}, "
                f"decoded {len(decoded)} frames"
            )

        # The material immediately after the loop boundary becomes the head.
        # Over one four-beat phrase it yields to the original opening, making
        # the wrap sample-continuous without a synthetic fade to silence.
        output = list(decoded[:frame_count])
        for index in range(fade_frames):
            ratio = index / max(1, fade_frames - 1)
            output[index] = (
                output[index] * ratio ** 0.5 +
                decoded[frame_count + index] * (1.0 - ratio) ** 0.5
            )
        # Interlocking tuned-metal ostinato. Wrap note tails into the next phrase.
        phrase = np.asarray(output)
        beat = 60 / 104
        motif = (0, 7, 10, 5, 3, 12, 7, 5)
        voice = round(start_seconds / beat) % len(motif)
        t = np.arange(round(beat * SAMPLE_RATE)) / SAMPLE_RATE
        for pulse in range(round(seconds / beat) * 2):
            if (pulse + voice) % 8 in (3, 6):
                continue
            pitch = 146.832 * 2 ** (motif[(pulse + voice) % 8] / 12)
            phase = 2 * np.pi * pitch * t
            strike = np.sin(phase + 1.6 * np.sin(2.01 * phase) * np.exp(-23 * t))
            envelope = (1 - np.exp(-350 * t)) * np.exp(-11 * t)
            at = round(pulse * beat * SAMPLE_RATE / 2)
            phrase[(at + np.arange(len(t))) % frame_count] += 0.08 * strike * envelope
        return phrase.tolist()


def _filename(spec: CueSpec, variation: int) -> Path:
    stem = spec.cue_id.rsplit(".", 1)[-1]
    suffix = f"_{variation:02d}" if spec.variations > 1 else ""
    return Path(spec.folder) / f"{stem}{suffix}.wav"


def _mix(
    generator: SoundGenerator,
    rendered: list[tuple[Layer, list[float]]],
    peak_db: float,
    loop: bool,
) -> list[float]:
    length = max(
        round(item.offset * SAMPLE_RATE) + len(samples)
        for item, samples in rendered
    )
    output = [0.0] * length
    for item, samples in rendered:
        generator.dsp.add_at(output, item.offset, samples, item.gain)
    if loop:
        return generator.loops.master(output, peak_db, drive=1.12)
    # A short resonant body follows the source transient, like a struck shell.
    # Two damped reflections give the bank a shared acoustic space.
    body = np.asarray(output)
    for delay, gain in ((0.008, 0.24), (0.019, 0.13)):
        offset = round(SAMPLE_RATE * delay)
        if len(body) > offset:
            body[offset:] += gain * body[:-offset].copy()
    mastered = np.asarray(generator.dsp.master(
        body.tolist(), peak_db, drive=1.4, fade_in_ms=1.0, fade_out_ms=28.0
    ))
    active = mastered[np.abs(mastered) > np.max(np.abs(mastered)) * 0.08]
    if len(active):
        target = 0.31 * 10 ** (peak_db / 20)
        mastered *= min(1.0, target / np.sqrt(np.mean(active ** 2)))
    return mastered.tolist()


def _normalise_source(provider: str, source: str) -> str | None:
    if source.startswith(
        ("generator:", "generated-space:", "suppression-balance:")
    ):
        return None
    if "/" in source:
        return source
    names = {
        "fire": "fire_sound_generator",
        "water": "water_sounds_generator",
        "rpg": "rpg_sound_generator",
        "cyber": "cyberpunk_sound_generator",
        "quirky": "quirky_rpg_sound_generator",
        "ninja": "ninja_sound_generator",
    }
    owner = names.get(provider)
    return f"{owner}/sources/{source}" if owner else source


def _seam_dict(generator: SoundGenerator, target: Path) -> dict[str, Any]:
    # The delivered 16-bit waveform defines the wrap, including rounding at
    # both ends of very quiet ambience loops.
    with wave.open(str(target), "rb") as wav:
        pcm = np.frombuffer(wav.readframes(wav.getnframes()), dtype="<i2")
    measured = generator.loops.seam((pcm.astype(float) / 32767).tolist())
    return {
        "step_ratio": round(measured.step_ratio, 6),
        "level_ratio": round(measured.level_ratio, 6),
        "seamless": measured.is_seamless(),
    }


def _provenance(
    generator: SoundGenerator,
    revision: str,
    used_sources: set[str],
) -> dict[str, Any]:
    catalog_path = generator.root / "python_sound_generator/assets/catalog.json"
    catalog = json.loads(catalog_path.read_text(encoding="utf-8"))
    aliases = catalog["aliases"]
    source_rows: dict[str, Any] = {}
    ledgers: dict[str, Any] = {}
    music_source = GAME_ROOT / MINIMAX_MUSIC_SOURCE
    if not music_source.is_file():
        raise ValueError(
            f"missing project music source: {MINIMAX_MUSIC_SOURCE}"
        )
    for source in sorted(used_sources):
        catalog_row = aliases.get(source)
        if catalog_row is not None:
            ledger_path = str(catalog_row["provenance"])
            source_rows[source] = {
                "sha256": catalog_row["sha256"],
                "bytes": catalog_row["bytes"],
                "storage": "shared content-addressed asset catalog",
                "provenance_ledger": ledger_path,
            }
        else:
            # Provider-unique recordings remain beside their provider and do
            # not need a shared-catalog alias. They still have an owning
            # ledger and are checksum-pinned here from the exact consumed file.
            relative = Path(source)
            if relative.is_absolute() or ".." in relative.parts or len(relative.parts) < 3:
                raise ValueError(f"unsafe or unowned recording source: {source}")
            local = generator.root / "python_sound_generator/generators" / relative
            if not local.is_file():
                # A few material providers consume an existing sibling bank
                # without duplicating its WAV. Their render result reports the
                # consumer's logical name, while the unique physical file and
                # authoritative ledger remain with the owning provider.
                candidates = list(
                    (generator.root / "python_sound_generator/generators").glob(
                        f"*/sources/{relative.name}"
                    )
                )
                if len(candidates) != 1:
                    raise ValueError(
                        "recording source is in neither catalog nor a unique "
                        f"provider bank: {source}"
                    )
                local = candidates[0]
                owner = local.parent.parent.name
                storage = f"shared from {owner}/sources/{relative.name}"
            else:
                owner = relative.parts[0]
                storage = "provider-owned source file"
            ledger_path = (
                Path("generators") / owner / "sources/provenance.json"
            ).as_posix()
            source_rows[source] = {
                "sha256": hashlib.sha256(local.read_bytes()).hexdigest(),
                "bytes": local.stat().st_size,
                "storage": storage,
                "provenance_ledger": ledger_path,
            }
        if ledger_path not in ledgers:
            full = generator.root / "python_sound_generator" / ledger_path
            ledgers[ledger_path] = json.loads(full.read_text(encoding="utf-8"))
    return {
        "schema_version": 1,
        "game": "Legend of Kilix",
        "generator": {
            "name": "python-sound-generator",
            "repository": "https://github.com/itsmygithubacct/python-sound-generator",
            "revision": revision,
            "code_license": "MIT",
        },
        "policy": (
            "Production audio uses an original MiniMax-generated instrumental "
            "suite, original procedural synthesis, and only the generator's "
            "catalogued CC0/public-domain recording inputs. No commercial "
            "reference-game audio is an input."
        ),
        "rendered_output_licensing": (
            "Provider-defined procedural output follows the generator author's "
            "CC0 dedication to the extent applicable. The Kilix instrumental "
            "suite was generated from the original project prompt recorded "
            "here, with no reference audio, under the production account's "
            "applicable MiniMax terms. Hybrid procedural renders contain only "
            "the CC0/public-domain recordings enumerated below."
        ),
        "generated_music_source": {
            "provider": "MiniMax Music",
            "model": MINIMAX_MUSIC_MODEL,
            "generated_on": "2026-07-26",
            "source": MINIMAX_MUSIC_SOURCE.as_posix(),
            "sha256": hashlib.sha256(music_source.read_bytes()).hexdigest(),
            "bytes": music_source.stat().st_size,
            "prompt": MINIMAX_MUSIC_PROMPT,
            "reference_audio_used": False,
            "vocals_requested": False,
        },
        "recording_sources": source_rows,
        "authoritative_ledgers": ledgers,
    }


def build(
    generator_root: Path,
    output: Path,
    base_seed: int,
    *,
    verbose: bool = True,
) -> None:
    generator = SoundGenerator(generator_root)
    specs = _specs()
    ids = [item.cue_id for item in specs]
    if len(ids) != len(set(ids)):
        duplicates = sorted({name for name in ids if ids.count(name) > 1})
        raise ValueError(f"duplicate cue ids: {duplicates}")
    known = set(ids)
    for domain, required in REQUIRED_COVERAGE.items():
        missing = sorted(set(required) - known)
        if missing:
            raise ValueError(f"coverage domain {domain!r} is missing {missing}")

    output = output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    artifacts: list[dict[str, Any]] = []
    cue_index: dict[str, Any] = {}
    used_sources: set[str] = set()
    expected_files: set[Path] = set()

    total = sum(item.variations for item in specs)
    completed = 0
    for spec in specs:
        files: list[str] = []
        for variation in range(1, spec.variations + 1):
            relative = _filename(spec, variation)
            target = output / relative
            expected_files.add(target)
            layers_rendered: list[tuple[Layer, list[float]]] = []
            layer_rows: list[dict[str, Any]] = []
            recording_sources: list[str] = []
            for layer_index, item in enumerate(spec.layers, start=1):
                seed = generator.runtime.derive_seed(
                    base_seed,
                    provider=item.provider,
                    cue=item.cue,
                    filename=f"{spec.cue_id}/layer-{layer_index}",
                    variation=variation,
                )
                samples, sources = generator.render_layer(item, seed)
                procedural_sources = [
                    source for source in sources
                    if source.startswith(
                        ("generator:", "generated-space:",
                         "suppression-balance:")
                    )
                ]
                normalised = [
                    value for source in sources
                    if (value := _normalise_source(
                        item.provider, source
                    )) is not None
                ]
                recording_sources.extend(normalised)
                used_sources.update(normalised)
                layers_rendered.append((item, samples))
                layer_rows.append({
                    "provider": item.provider,
                    "source_cue": item.cue,
                    "seed": seed,
                    "gain": item.gain,
                    "offset_seconds": item.offset,
                    "options": item.options,
                    "recording_sources": normalised,
                    "procedural_sources": procedural_sources,
                })
            samples = _mix(generator, layers_rendered, spec.peak_db, spec.loop)
            generator.dsp.write_wav(target, samples)
            scanner_safe.scrub_file(target)
            stats = generator.runtime.audio_stats(samples)
            row: dict[str, Any] = {
                "cue_id": spec.cue_id,
                "file": relative.as_posix(),
                "variation": variation,
                "duration_seconds": round(stats.duration_seconds, 6),
                "peak": round(stats.peak, 8),
                "rms": round(stats.rms, 8),
                "sha256": generator.runtime.file_sha256(target),
                "loop": spec.loop,
                "recording_sources": list(dict.fromkeys(recording_sources)),
                "layers": layer_rows,
            }
            if spec.loop:
                row["seam"] = _seam_dict(generator, target)
                if not row["seam"]["seamless"]:
                    raise ValueError(
                        f"generated loop failed seam verification: {spec.cue_id}"
                    )
            artifacts.append(row)
            files.append(relative.as_posix())
            completed += 1
            if verbose:
                print(
                    f"[{completed:03d}/{total:03d}] {relative.as_posix()}",
                    flush=True,
                )
        cue_index[spec.cue_id] = {
            "description": spec.description,
            "files": files,
            "loop": spec.loop,
            "bus": spec.bus,
            "gain": spec.gain,
            "priority": spec.priority,
            "max_instances": spec.max_instances,
            "cooldown_ms": spec.cooldown_ms,
        }

    # Delete only stale generated WAVs below the exact audio output root.
    for stale in output.rglob("*.wav"):
        if stale not in expected_files:
            stale.unlink()

    revision = generator.revision()
    provenance = _provenance(generator, revision, used_sources)
    provenance_path = output / "provenance.json"
    provenance_path.write_text(
        json.dumps(provenance, indent=2, sort_keys=True) + "\n",
        encoding="utf-8",
    )
    manifest = {
        "schema_version": 1,
        "game": "Legend of Kilix",
        "generator": {
            "name": "python-sound-generator",
            "revision": revision,
            "base_seed": base_seed,
            "seed_scheme": "stable-v2",
            "rebuild": "make audio",
            "music_provider": "MiniMax Music",
            "music_model": MINIMAX_MUSIC_MODEL,
        },
        "format": {
            "container": "RIFF/WAVE",
            "encoding": "signed PCM",
            "sample_rate": SAMPLE_RATE,
            "channels": 1,
            "bits_per_sample": 16,
        },
        "source_policy": (
            "original MiniMax-generated score and procedural synthesis, plus "
            "catalogued CC0/public-domain Foley only"
        ),
        "commercial_reference_audio_used": False,
        "freesound_download_required": False,
        "coverage": {key: list(value) for key, value in REQUIRED_COVERAGE.items()},
        "counts": {
            "logical_cues": len(specs),
            "wav_files": len(artifacts),
            "seamless_loops": sum(1 for row in artifacts if row["loop"]),
            "recording_inputs": len(used_sources),
        },
        "buses": {
            "music": {"default_gain": 0.58},
            "ambience": {"default_gain": 0.66},
            "sfx": {"default_gain": 1.0},
        },
        "cues": cue_index,
        "artifacts": artifacts,
        "provenance": "provenance.json",
    }
    manifest_path = output / "manifest.json"
    manifest_path.write_text(
        json.dumps(manifest, indent=2, sort_keys=True) + "\n",
        encoding="utf-8",
    )

    # Hash the two indexes after they are final; these are useful release
    # records without introducing a nondeterministic generated timestamp.
    for path in (manifest_path, provenance_path):
        digest = hashlib.sha256(path.read_bytes()).hexdigest()
        print(f"sha256 {digest}  {path.relative_to(output)}")
    print(
        f"Generated {len(artifacts)} WAV files for {len(specs)} logical cues "
        f"using {len(used_sources)} vetted recording inputs."
    )


def parse_args() -> argparse.Namespace:
    game_root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--generator-root",
        type=Path,
        default=(
            game_root.parents[1]
            / "kilix-apps"
            / "python-sound-generator"
        ),
        help="python-sound-generator checkout",
    )
    parser.add_argument(
        "--out", type=Path, default=(game_root / "assets/audio"),
        help="production audio output directory",
    )
    parser.add_argument("--seed", type=int, default=BASE_SEED)
    parser.add_argument(
        "--quiet", action="store_true", help="suppress per-artifact progress"
    )
    return parser.parse_args()


def main() -> int:
    arguments = parse_args()
    try:
        build(
            arguments.generator_root,
            arguments.out,
            arguments.seed,
            verbose=not arguments.quiet,
        )
    except (OSError, RuntimeError, ValueError, subprocess.CalledProcessError) as error:
        print(f"generate_audio.py: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
