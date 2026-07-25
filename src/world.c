#include "world.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LOK_WORLD_ROOM_WIDTH 512.0f
#define LOK_WORLD_ROOM_HEIGHT 352.0f
#define LOK_WORLD_KNOWN_FLAGS \
    ((uint64_t)LOK_WORLD_FLAG_SALVAGED_RIFLE | \
     (uint64_t)LOK_WORLD_FLAG_ECHO_SCANNER | \
     (uint64_t)LOK_WORLD_FLAG_CIRCUIT_KEY | \
     (uint64_t)LOK_WORLD_FLAG_COLD_SPARK_CLEARED | \
     (uint64_t)LOK_WORLD_FLAG_BEAM_EMITTER)

static bool lok_world_error(char *error, size_t error_size,
                            const char *format, ...)
{
    va_list arguments;
    if (error != NULL && error_size > 0u) {
        va_start(arguments, format);
        (void)vsnprintf(error, error_size, format, arguments);
        va_end(arguments);
    }
    return false;
}

const lok_world_room *lok_world_room_at(size_t room_index)
{
    return room_index < lok_world_room_count ?
           &lok_world_rooms[room_index] : NULL;
}

size_t lok_world_find_room(const char *room_id)
{
    size_t index;
    if (room_id == NULL || room_id[0] == '\0')
        return SIZE_MAX;
    for (index = 0u; index < lok_world_room_count; ++index) {
        if (strcmp(lok_world_rooms[index].id, room_id) == 0)
            return index;
    }
    return SIZE_MAX;
}

const lok_world_exit *lok_world_find_exit(
    const lok_world_room *room, lok_world_direction direction)
{
    size_t index;
    if (room == NULL) return NULL;
    for (index = 0u; index < room->exit_count; ++index) {
        if (room->exits[index].direction == direction)
            return &room->exits[index];
    }
    return NULL;
}

lok_world_direction lok_world_opposite_direction(
    lok_world_direction direction)
{
    switch (direction) {
    case LOK_WORLD_NORTH:
        return LOK_WORLD_SOUTH;
    case LOK_WORLD_SOUTH:
        return LOK_WORLD_NORTH;
    case LOK_WORLD_WEST:
        return LOK_WORLD_EAST;
    case LOK_WORLD_EAST:
    default:
        return LOK_WORLD_WEST;
    }
}

uint64_t lok_world_pickup_flag(lok_world_pickup_kind kind)
{
    switch (kind) {
    case LOK_PICKUP_SALVAGED_RIFLE:
        return LOK_WORLD_FLAG_SALVAGED_RIFLE;
    case LOK_PICKUP_ECHO_SCANNER:
        return LOK_WORLD_FLAG_ECHO_SCANNER;
    case LOK_PICKUP_CIRCUIT_KEY:
        return LOK_WORLD_FLAG_CIRCUIT_KEY;
    case LOK_PICKUP_BEAM_EMITTER:
        return LOK_WORLD_FLAG_BEAM_EMITTER;
    case LOK_PICKUP_HEALTH:
    case LOK_PICKUP_CHARGE:
    case LOK_PICKUP_SPARKS:
    default:
        return LOK_WORLD_FLAG_NONE;
    }
}

uint64_t lok_world_room_progress_flags(const lok_world_room *room)
{
    uint64_t flags;
    size_t index;
    if (room == NULL) return LOK_WORLD_FLAG_NONE;
    flags = room->grant_flags;
    for (index = 0u; index < room->pickup_count; ++index)
        flags |= lok_world_pickup_flag(room->pickups[index].kind);
    return flags;
}

static bool lok_world_bit_get(const uint64_t *words, size_t index)
{
    return (words[index / 64u] &
            (UINT64_C(1) << (index % 64u))) != 0u;
}

static bool lok_world_bit_set(uint64_t *words, size_t index)
{
    uint64_t mask = UINT64_C(1) << (index % 64u);
    uint64_t *word = &words[index / 64u];
    bool changed = (*word & mask) == 0u;
    *word |= mask;
    return changed;
}

bool lok_world_progression_reachable(uint64_t initial_flags,
                                     uint64_t *visited_rooms,
                                     size_t visited_word_count,
                                     uint64_t *final_flags)
{
    size_t words =
        (lok_world_room_count + 63u) / 64u;
    uint64_t *reachable;
    uint64_t flags = initial_flags;
    bool changed = true;
    size_t room_index;
    if (lok_world_room_count == 0u ||
        lok_world_start_room >= lok_world_room_count ||
        (visited_rooms != NULL && visited_word_count < words))
        return false;
    reachable = calloc(words, sizeof *reachable);
    if (reachable == NULL) return false;
    (void)lok_world_bit_set(reachable, lok_world_start_room);
    while (changed) {
        changed = false;
        for (room_index = 0u;
             room_index < lok_world_room_count; ++room_index) {
            const lok_world_room *room;
            size_t exit_index;
            uint64_t acquired;
            if (!lok_world_bit_get(reachable, room_index)) continue;
            room = &lok_world_rooms[room_index];
            acquired = lok_world_room_progress_flags(room);
            if ((flags | acquired) != flags) {
                flags |= acquired;
                changed = true;
            }
            for (exit_index = 0u;
                 exit_index < room->exit_count; ++exit_index) {
                const lok_world_exit *exit = &room->exits[exit_index];
                if ((exit->required_flags & flags) !=
                    exit->required_flags)
                    continue;
                if (lok_world_bit_set(reachable, exit->target_room))
                    changed = true;
            }
        }
    }
    if (visited_rooms != NULL)
        (void)memcpy(visited_rooms, reachable,
                     words * sizeof *reachable);
    if (final_flags != NULL) *final_flags = flags;
    free(reachable);
    return true;
}

bool lok_world_catalog_validate(char *error, size_t error_size)
{
    uint64_t visited[(256u + 63u) / 64u] = {0};
    uint64_t final_flags = 0u;
    size_t room_index;
    if (lok_world_room_count == 0u ||
        lok_world_room_count > 256u)
        return lok_world_error(
            error, error_size, "world room count is unsupported");
    if (lok_world_start_room >= lok_world_room_count ||
        lok_world_start_x <= 0.0f ||
        lok_world_start_x >= LOK_WORLD_ROOM_WIDTH ||
        lok_world_start_y <= 0.0f ||
        lok_world_start_y >= LOK_WORLD_ROOM_HEIGHT)
        return lok_world_error(
            error, error_size, "world start is invalid");
    if (strlen(lok_world_source_sha256) != 64u)
        return lok_world_error(
            error, error_size, "world source hash is invalid");
    for (room_index = 0u;
         room_index < lok_world_room_count; ++room_index) {
        const lok_world_room *room = &lok_world_rooms[room_index];
        size_t other_index;
        size_t exit_index;
        size_t enemy_index;
        bool directions[4] = {false, false, false, false};
        bool has_boss = false;
        if (room->id == NULL || room->id[0] == '\0' ||
            room->layer == NULL || room->region == NULL ||
            room->theme == NULL)
            return lok_world_error(
                error, error_size, "room %zu has missing identity",
                room_index);
        if (room->kind < LOK_WORLD_OVERWORLD ||
            room->kind > LOK_WORLD_LAIR ||
            room->address_x < 0 || room->address_x >= 16 ||
            room->address_y < 0 || room->address_y >= 8 ||
            room->exit_count > 4u ||
            room->enemy_count > 16u)
            return lok_world_error(
                error, error_size, "room %s has invalid bounds",
                room->id);
        if ((room->exit_count > 0u && room->exits == NULL) ||
            (room->enemy_count > 0u && room->enemies == NULL) ||
            (room->npc_count > 0u && room->npcs == NULL) ||
            (room->pickup_count > 0u && room->pickups == NULL) ||
            (room->grant_flags & ~LOK_WORLD_KNOWN_FLAGS) != 0u)
            return lok_world_error(
                error, error_size, "room %s has invalid data",
                room->id);
        for (other_index = room_index + 1u;
             other_index < lok_world_room_count; ++other_index) {
            const lok_world_room *other =
                &lok_world_rooms[other_index];
            if (strcmp(room->id, other->id) == 0)
                return lok_world_error(
                    error, error_size, "duplicate room id %s",
                    room->id);
            if (room->address_x == other->address_x &&
                room->address_y == other->address_y &&
                strcmp(room->layer, other->layer) == 0)
                return lok_world_error(
                    error, error_size,
                    "duplicate address for %s and %s",
                    room->id, other->id);
        }
        for (exit_index = 0u;
             exit_index < room->exit_count; ++exit_index) {
            const lok_world_exit *exit = &room->exits[exit_index];
            const lok_world_room *target;
            const lok_world_exit *return_exit;
            if (exit->direction < LOK_WORLD_NORTH ||
                exit->direction > LOK_WORLD_EAST ||
                directions[exit->direction] ||
                exit->target_room >= lok_world_room_count ||
                exit->spawn_x <= 0.0f ||
                exit->spawn_x >= LOK_WORLD_ROOM_WIDTH ||
                exit->spawn_y <= 0.0f ||
                exit->spawn_y >= LOK_WORLD_ROOM_HEIGHT ||
                (exit->required_flags & ~LOK_WORLD_KNOWN_FLAGS) != 0u)
                return lok_world_error(
                    error, error_size,
                    "room %s has invalid exit %zu",
                    room->id, exit_index);
            directions[exit->direction] = true;
            target = &lok_world_rooms[exit->target_room];
            return_exit = lok_world_find_exit(
                target,
                lok_world_opposite_direction(exit->direction));
            if (return_exit == NULL ||
                return_exit->target_room != room_index)
                return lok_world_error(
                    error, error_size,
                    "exit %s -> %s is not reciprocal",
                    room->id, target->id);
        }
        for (enemy_index = 0u;
             enemy_index < room->enemy_count; ++enemy_index) {
            const lok_world_enemy_spawn *enemy =
                &room->enemies[enemy_index];
            if (enemy->archetype == NULL ||
                enemy->archetype[0] == '\0' ||
                enemy->x <= 0.0f ||
                enemy->x >= LOK_WORLD_ROOM_WIDTH ||
                enemy->y <= 0.0f ||
                enemy->y >= LOK_WORLD_ROOM_HEIGHT ||
                enemy->vitality <= 0 ||
                enemy->atlas_index < 0)
                return lok_world_error(
                    error, error_size,
                    "room %s has invalid enemy %zu",
                    room->id, enemy_index);
            has_boss = has_boss || enemy->boss;
        }
        if (room->boss != has_boss)
            return lok_world_error(
                error, error_size,
                "room %s boss metadata disagrees", room->id);
    }
    if (!lok_world_progression_reachable(
            LOK_WORLD_FLAG_NONE, visited,
            sizeof visited / sizeof visited[0], &final_flags))
        return lok_world_error(
            error, error_size, "world reachability failed");
    for (room_index = 0u;
         room_index < lok_world_room_count; ++room_index) {
        if (!lok_world_bit_get(visited, room_index))
            return lok_world_error(
                error, error_size,
                "room %s is unreachable",
                lok_world_rooms[room_index].id);
    }
    if ((final_flags & LOK_WORLD_KNOWN_FLAGS) !=
        LOK_WORLD_KNOWN_FLAGS)
        return lok_world_error(
            error, error_size,
            "world progression cannot collect every slice flag");
    if (error != NULL && error_size > 0u) error[0] = '\0';
    return true;
}
