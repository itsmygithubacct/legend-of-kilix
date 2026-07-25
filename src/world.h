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
    LOK_PICKUP_BEAM_EMITTER
} lok_world_pickup_kind;

typedef enum lok_world_flag {
    LOK_WORLD_FLAG_NONE = 0,
    LOK_WORLD_FLAG_SALVAGED_RIFLE = UINT64_C(1) << 0,
    LOK_WORLD_FLAG_ECHO_SCANNER = UINT64_C(1) << 1,
    LOK_WORLD_FLAG_CIRCUIT_KEY = UINT64_C(1) << 2,
    LOK_WORLD_FLAG_COLD_SPARK_CLEARED = UINT64_C(1) << 3,
    LOK_WORLD_FLAG_BEAM_EMITTER = UINT64_C(1) << 4,
    LOK_WORLD_FLAG_HEARTHMARKET_CANISTER = UINT64_C(1) << 5
} lok_world_flag;

typedef struct lok_world_exit {
    lok_world_direction direction;
    size_t target_room;
    float spawn_x;
    float spawn_y;
    uint64_t required_flags;
} lok_world_exit;

typedef struct lok_world_enemy_spawn {
    const char *archetype;
    float x;
    float y;
    int vitality;
    int atlas_index;
    bool ranged;
    bool boss;
} lok_world_enemy_spawn;

typedef struct lok_world_npc_spawn {
    const char *id;
    float x;
    float y;
    int atlas_index;
} lok_world_npc_spawn;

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
} lok_world_room;

extern const lok_world_room lok_world_rooms[];
extern const size_t lok_world_room_count;
extern const size_t lok_world_pickup_count;
extern const size_t lok_world_start_room;
extern const float lok_world_start_x;
extern const float lok_world_start_y;
extern const char lok_world_source_sha256[];

const lok_world_room *lok_world_room_at(size_t room_index);
size_t lok_world_find_room(const char *room_id);
const lok_world_exit *lok_world_find_exit(
    const lok_world_room *room, lok_world_direction direction);
lok_world_direction lok_world_opposite_direction(
    lok_world_direction direction);
uint64_t lok_world_pickup_flag(lok_world_pickup_kind kind);
uint64_t lok_world_room_progress_flags(const lok_world_room *room);
bool lok_world_catalog_validate(char *error, size_t error_size);
bool lok_world_progression_reachable(uint64_t initial_flags,
                                     uint64_t *visited_rooms,
                                     size_t visited_word_count,
                                     uint64_t *final_flags);

#endif
