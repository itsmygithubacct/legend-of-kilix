#ifndef LEGEND_OF_KILIX_WORLD_H
#define LEGEND_OF_KILIX_WORLD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum lok_world_room_kind {
    LOK_WORLD_OVERWORLD = 0,
    LOK_WORLD_SETTLEMENT,
    LOK_WORLD_CAVE,
    LOK_WORLD_LAIR
} lok_world_room_kind;

typedef enum lok_world_direction {
    LOK_WORLD_NORTH = 0,
    LOK_WORLD_SOUTH,
    LOK_WORLD_WEST,
    LOK_WORLD_EAST
} lok_world_direction;

typedef enum lok_world_pickup_kind {
    LOK_PICKUP_SALVAGED_RIFLE = 0,
    LOK_PICKUP_HEALTH,
    LOK_PICKUP_CHARGE,
    LOK_PICKUP_SPARKS,
    LOK_PICKUP_ECHO_SCANNER,
    LOK_PICKUP_CIRCUIT_KEY,
    LOK_PICKUP_BEAM_EMITTER,
    LOK_PICKUP_CINDER_CHARGES,
    LOK_PICKUP_FORGE_PAWS,
    LOK_PICKUP_MAGLINE,
    LOK_PICKUP_HEARTH_PRISM,
    LOK_PICKUP_ARCSTEP_SOLES,
    LOK_PICKUP_ECHO_STABILIZER,
    LOK_PICKUP_CURRENT_PROOF,
    LOK_PICKUP_PHASE_DIAL,
    LOK_PICKUP_TUNER_WHISTLE,
    LOK_PICKUP_LEAF_SIGIL,
    LOK_PICKUP_WAVE_SIGIL,
    LOK_PICKUP_PEAK_SIGIL,
    LOK_PICKUP_RAIL_CORE,
    LOK_PICKUP_CROWN_CORE,
    LOK_PICKUP_HEARTH_CORE,
    LOK_PICKUP_CORE_FRAGMENT,
    LOK_PICKUP_CAPACITOR_SHARD,
    LOK_PICKUP_FOCUSING_COIL,
    LOK_PICKUP_EMBERGUARD_PLATE,
    LOK_PICKUP_SITE_SCHEMATIC,
    LOK_PICKUP_PULSE_LOCATOR
} lok_world_pickup_kind;

typedef enum lok_world_flag {
    LOK_WORLD_FLAG_NONE = 0,
    LOK_WORLD_FLAG_SALVAGED_RIFLE = UINT64_C(1) << 0,
    LOK_WORLD_FLAG_ECHO_SCANNER = UINT64_C(1) << 1,
    LOK_WORLD_FLAG_CIRCUIT_KEY = UINT64_C(1) << 2,
    LOK_WORLD_FLAG_COLD_SPARK_CLEARED = UINT64_C(1) << 3,
    LOK_WORLD_FLAG_BEAM_EMITTER = UINT64_C(1) << 4,
    LOK_WORLD_FLAG_HEARTHMARKET_CANISTER = UINT64_C(1) << 5,
    LOK_WORLD_FLAG_CINDER_CHARGES = UINT64_C(1) << 6,
    LOK_WORLD_FLAG_FORGE_PAWS = UINT64_C(1) << 7,
    LOK_WORLD_FLAG_MAGLINE = UINT64_C(1) << 8,
    LOK_WORLD_FLAG_LEAF_SIGIL = UINT64_C(1) << 9,
    LOK_WORLD_FLAG_WAVE_SIGIL = UINT64_C(1) << 10,
    LOK_WORLD_FLAG_PEAK_SIGIL = UINT64_C(1) << 11,
    LOK_WORLD_FLAG_RELAY_ANY = UINT64_C(1) << 12,
    LOK_WORLD_FLAG_ECHO_STABILIZER = UINT64_C(1) << 13,
    LOK_WORLD_FLAG_PHASE_DIAL = UINT64_C(1) << 14,
    LOK_WORLD_FLAG_TUNER_WHISTLE = UINT64_C(1) << 15,
    LOK_WORLD_FLAG_HEARTH_PRISM = UINT64_C(1) << 16,
    LOK_WORLD_FLAG_ARCSTEP_SOLES = UINT64_C(1) << 17,
    LOK_WORLD_FLAG_CURRENT_PROOF = UINT64_C(1) << 18,
    LOK_WORLD_FLAG_RAIL_CORE = UINT64_C(1) << 19,
    LOK_WORLD_FLAG_CROWN_CORE = UINT64_C(1) << 20,
    LOK_WORLD_FLAG_SOVEREIGN_DEFEATED = UINT64_C(1) << 21,
    LOK_WORLD_FLAG_FOCUSING_COIL_1 = UINT64_C(1) << 22,
    LOK_WORLD_FLAG_FOCUSING_COIL_2 = UINT64_C(1) << 23,
    LOK_WORLD_FLAG_EMBERGUARD_1 = UINT64_C(1) << 24,
    LOK_WORLD_FLAG_EMBERGUARD_2 = UINT64_C(1) << 25,
    LOK_WORLD_FLAG_RANGE_MEDAL = UINT64_C(1) << 26,
    LOK_WORLD_FLAG_CIRCUIT_MEDAL = UINT64_C(1) << 27,
    LOK_WORLD_FLAG_RELAY_MEDAL = UINT64_C(1) << 28,
    LOK_WORLD_FLAG_COMMON_HEARTH_LIT = UINT64_C(1) << 29
} lok_world_flag;

typedef struct lok_world_exit {
    lok_world_direction direction;
    size_t target_room;
    float spawn_x;
    float spawn_y;
    uint64_t required_flags;
    size_t state_index;
    bool circuit_lock;
} lok_world_exit;

typedef struct lok_world_enemy_spawn {
    const char *archetype;
    float x;
    float y;
    int vitality;
    int atlas_index;
    int boss_atlas_index;
    bool ranged;
    bool boss;
} lok_world_enemy_spawn;

typedef struct lok_world_npc_spawn {
    const char *id;
    float x;
    float y;
    int atlas_index;
} lok_world_npc_spawn;

typedef struct lok_world_prop_spawn {
    int atlas_index;
    float x;
    float y;
    float collision_half_width;
    float collision_height;
    uint64_t stable_key;
} lok_world_prop_spawn;

typedef struct lok_world_pickup {
    const char *id;
    lok_world_pickup_kind kind;
    float x;
    float y;
    size_t state_index;
} lok_world_pickup;

typedef struct lok_world_room {
    const char *id;
    lok_world_room_kind kind;
    const char *layer;
    int address_x;
    int address_y;
    const char *region;
    const char *theme;
    const char *site;
    int site_index;
    const lok_world_exit *exits;
    size_t exit_count;
    const lok_world_enemy_spawn *enemies;
    size_t enemy_count;
    const lok_world_npc_spawn *npcs;
    size_t npc_count;
    const lok_world_pickup *pickups;
    size_t pickup_count;
    uint64_t grant_flags;
    bool shop;
    bool boss;
    bool phase_gate;
    const char *minigame;
} lok_world_room;

extern const lok_world_room lok_world_rooms[];
extern const size_t lok_world_room_count;
extern const size_t lok_world_pickup_count;
extern const size_t lok_world_exit_count;
extern const size_t lok_world_start_room;
extern const float lok_world_start_x;
extern const float lok_world_start_y;
extern const char lok_world_source_sha256[];

const lok_world_room *lok_world_room_at(size_t room_index);
const lok_world_prop_spawn *lok_world_room_props(
    const lok_world_room *room, size_t *prop_count);
size_t lok_world_find_room(const char *room_id);
const lok_world_exit *lok_world_find_exit(
    const lok_world_room *room, lok_world_direction direction);
lok_world_direction lok_world_opposite_direction(
    lok_world_direction direction);
uint64_t lok_world_pickup_flag(lok_world_pickup_kind kind);
uint64_t lok_world_room_progress_flags(const lok_world_room *room);
size_t lok_world_find_corresponding(size_t room_index,
                                    const char *target_layer);
bool lok_world_catalog_validate(char *error, size_t error_size);
bool lok_world_progression_reachable(uint64_t initial_flags,
                                     uint64_t *visited_rooms,
                                     size_t visited_word_count,
                                     uint64_t *final_flags);

#endif
