#include "world.h"

#include <ctype.h>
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
     (uint64_t)LOK_WORLD_FLAG_BEAM_EMITTER | \
     (uint64_t)LOK_WORLD_FLAG_HEARTHMARKET_CANISTER | \
     (uint64_t)LOK_WORLD_FLAG_CINDER_CHARGES | \
     (uint64_t)LOK_WORLD_FLAG_FORGE_PAWS | \
     (uint64_t)LOK_WORLD_FLAG_MAGLINE | \
     (uint64_t)LOK_WORLD_FLAG_LEAF_SIGIL | \
     (uint64_t)LOK_WORLD_FLAG_WAVE_SIGIL | \
     (uint64_t)LOK_WORLD_FLAG_PEAK_SIGIL | \
     (uint64_t)LOK_WORLD_FLAG_RELAY_ANY | \
     (uint64_t)LOK_WORLD_FLAG_ECHO_STABILIZER | \
     (uint64_t)LOK_WORLD_FLAG_PHASE_DIAL | \
     (uint64_t)LOK_WORLD_FLAG_TUNER_WHISTLE | \
     (uint64_t)LOK_WORLD_FLAG_HEARTH_PRISM | \
     (uint64_t)LOK_WORLD_FLAG_ARCSTEP_SOLES | \
     (uint64_t)LOK_WORLD_FLAG_CURRENT_PROOF | \
     (uint64_t)LOK_WORLD_FLAG_RAIL_CORE | \
     (uint64_t)LOK_WORLD_FLAG_CROWN_CORE | \
     (uint64_t)LOK_WORLD_FLAG_SOVEREIGN_DEFEATED | \
     (uint64_t)LOK_WORLD_FLAG_FOCUSING_COIL_1 | \
     (uint64_t)LOK_WORLD_FLAG_FOCUSING_COIL_2 | \
     (uint64_t)LOK_WORLD_FLAG_EMBERGUARD_1 | \
     (uint64_t)LOK_WORLD_FLAG_EMBERGUARD_2 | \
     (uint64_t)LOK_WORLD_FLAG_RANGE_MEDAL | \
     (uint64_t)LOK_WORLD_FLAG_CIRCUIT_MEDAL | \
     (uint64_t)LOK_WORLD_FLAG_RELAY_MEDAL | \
     (uint64_t)LOK_WORLD_FLAG_COMMON_HEARTH_LIT)
#define LOK_WORLD_REQUIRED_FLAGS \
    ((uint64_t)LOK_WORLD_FLAG_SALVAGED_RIFLE | \
     (uint64_t)LOK_WORLD_FLAG_ECHO_SCANNER | \
     (uint64_t)LOK_WORLD_FLAG_CIRCUIT_KEY | \
     (uint64_t)LOK_WORLD_FLAG_COLD_SPARK_CLEARED | \
     (uint64_t)LOK_WORLD_FLAG_BEAM_EMITTER | \
     (uint64_t)LOK_WORLD_FLAG_CINDER_CHARGES | \
     (uint64_t)LOK_WORLD_FLAG_FORGE_PAWS | \
     (uint64_t)LOK_WORLD_FLAG_MAGLINE | \
     (uint64_t)LOK_WORLD_FLAG_LEAF_SIGIL | \
     (uint64_t)LOK_WORLD_FLAG_WAVE_SIGIL | \
     (uint64_t)LOK_WORLD_FLAG_PEAK_SIGIL | \
     (uint64_t)LOK_WORLD_FLAG_RELAY_ANY | \
     (uint64_t)LOK_WORLD_FLAG_ECHO_STABILIZER | \
     (uint64_t)LOK_WORLD_FLAG_PHASE_DIAL | \
     (uint64_t)LOK_WORLD_FLAG_TUNER_WHISTLE | \
     (uint64_t)LOK_WORLD_FLAG_HEARTH_PRISM | \
     (uint64_t)LOK_WORLD_FLAG_ARCSTEP_SOLES | \
     (uint64_t)LOK_WORLD_FLAG_CURRENT_PROOF | \
     (uint64_t)LOK_WORLD_FLAG_RAIL_CORE | \
     (uint64_t)LOK_WORLD_FLAG_CROWN_CORE | \
     (uint64_t)LOK_WORLD_FLAG_SOVEREIGN_DEFEATED | \
     (uint64_t)LOK_WORLD_FLAG_COMMON_HEARTH_LIT)

#if defined(__GNUC__) || defined(__clang__)
__attribute__((format(printf, 3, 4)))
#endif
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

/*
 * Prop feet are shared by simulation and rendering.  The collision extents
 * describe only each object's solid base; the player footprint is added by
 * the movement system so Kilix can still walk behind tall art such as trees
 * and signal masts.
 */
const lok_world_prop *lok_world_room_props(
    const lok_world_room *room, size_t *prop_count)
{
    const lok_world_layers *layers = lok_world_room_layers(room);
    const lok_world_prop *props = NULL;
    size_t count = 0u;

    if (layers != NULL && layers->props != NULL) {
        props = layers->props;
        count = layers->prop_count;
    }
    if (prop_count != NULL) *prop_count = count;
    return props;
}

/*
 * Room identifiers are internal slugs.  The player-facing presentation only
 * ever shows this prettified form, as a brief arrival toast; the raw id must
 * never reach the playfield.
 */
void lok_world_room_display_name(const lok_world_room *room,
                                 char *output, size_t output_size)
{
    size_t index = 0u;

    if (output == NULL || output_size == 0u) return;
    if (room == NULL || room->id == NULL) {
        output[0] = '\0';
        return;
    }
    while (room->id[index] != '\0' && index + 1u < output_size) {
        unsigned char byte = (unsigned char)room->id[index];
        output[index] = byte == '-' ? ' ' : (char)toupper(byte);
        ++index;
    }
    output[index] = '\0';
}

const lok_world_layers *lok_world_room_layers(const lok_world_room *room)
{
    return room != NULL ? room->layers : NULL;
}

/*
 * Cells outside the room read as solid so callers never have to bounds check
 * before sampling.  A room whose layers have not been compiled yet reads as
 * open floor: the catalog validator rejects that state, but the movement
 * system must not trap Kilix while a partial world table is loaded.
 */
lok_world_surface lok_world_cell_surface(
    const lok_world_room *room, int column, int row)
{
    const lok_world_layers *layers;
    int slot;

    if (column < 0 || column >= LOK_WORLD_ROOM_COLUMNS ||
        row < 0 || row >= LOK_WORLD_ROOM_ROWS)
        return LOK_SURFACE_GROUND;
    layers = lok_world_room_layers(room);
    if (layers == NULL || layers->ground == NULL)
        return LOK_SURFACE_GROUND;
    slot = (int)layers->ground[
        (size_t)row * (size_t)LOK_WORLD_ROOM_COLUMNS + (size_t)column];
    if (slot < 0) return LOK_SURFACE_GROUND;
    slot %= LOK_WORLD_BAND_SLOTS;
    if (slot >= 16 && slot <= 17) return LOK_SURFACE_WOOD;
    if (slot == 18) return LOK_SURFACE_STONE;
    if (slot == 19) return LOK_SURFACE_WOOD;
    if (slot >= 12) return LOK_SURFACE_PAVED;
    if (slot >= 8) return LOK_SURFACE_ROAD;
    return LOK_SURFACE_GROUND;
}

lok_world_collision_class lok_world_cell_collision(
    const lok_world_room *room, int column, int row)
{
    const lok_world_layers *layers;
    uint8_t value;

    if (column < 0 || column >= LOK_WORLD_ROOM_COLUMNS ||
        row < 0 || row >= LOK_WORLD_ROOM_ROWS)
        return LOK_COLLISION_SOLID;
    layers = lok_world_room_layers(room);
    if (layers == NULL || layers->collision == NULL)
        return LOK_COLLISION_WALKABLE;
    value = layers->collision[
        (size_t)row * (size_t)LOK_WORLD_ROOM_COLUMNS + (size_t)column];
    return value <= (uint8_t)LOK_COLLISION_LEDGE ?
           (lok_world_collision_class)value : LOK_COLLISION_SOLID;
}

bool lok_world_cell_walkable(const lok_world_room *room, int column, int row,
                             uint64_t world_flags)
{
    switch (lok_world_cell_collision(room, column, row)) {
    case LOK_COLLISION_WALKABLE:
    case LOK_COLLISION_LEDGE:
        return true;
    case LOK_COLLISION_HAZARD:
        return (world_flags &
                (uint64_t)LOK_WORLD_FLAG_CURRENT_PROOF) != 0u;
    case LOK_COLLISION_SOLID:
    default:
        return false;
    }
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
    case LOK_PICKUP_CINDER_CHARGES:
        return LOK_WORLD_FLAG_CINDER_CHARGES;
    case LOK_PICKUP_FORGE_PAWS:
        return LOK_WORLD_FLAG_FORGE_PAWS;
    case LOK_PICKUP_MAGLINE:
        return LOK_WORLD_FLAG_MAGLINE;
    case LOK_PICKUP_HEARTH_PRISM:
        return LOK_WORLD_FLAG_HEARTH_PRISM;
    case LOK_PICKUP_ARCSTEP_SOLES:
        return LOK_WORLD_FLAG_ARCSTEP_SOLES;
    case LOK_PICKUP_ECHO_STABILIZER:
        return LOK_WORLD_FLAG_ECHO_STABILIZER;
    case LOK_PICKUP_CURRENT_PROOF:
        return LOK_WORLD_FLAG_CURRENT_PROOF;
    case LOK_PICKUP_PHASE_DIAL:
        return LOK_WORLD_FLAG_PHASE_DIAL;
    case LOK_PICKUP_TUNER_WHISTLE:
        return LOK_WORLD_FLAG_TUNER_WHISTLE;
    case LOK_PICKUP_LEAF_SIGIL:
        return LOK_WORLD_FLAG_LEAF_SIGIL;
    case LOK_PICKUP_WAVE_SIGIL:
        return LOK_WORLD_FLAG_WAVE_SIGIL;
    case LOK_PICKUP_PEAK_SIGIL:
        return LOK_WORLD_FLAG_PEAK_SIGIL;
    case LOK_PICKUP_RAIL_CORE:
        return LOK_WORLD_FLAG_RAIL_CORE;
    case LOK_PICKUP_CROWN_CORE:
        return LOK_WORLD_FLAG_CROWN_CORE;
    case LOK_PICKUP_HEARTH_CORE:
        return LOK_WORLD_FLAG_COMMON_HEARTH_LIT;
    case LOK_PICKUP_HEALTH:
    case LOK_PICKUP_CHARGE:
    case LOK_PICKUP_SPARKS:
    case LOK_PICKUP_CORE_FRAGMENT:
    case LOK_PICKUP_CAPACITOR_SHARD:
    case LOK_PICKUP_FOCUSING_COIL:
    case LOK_PICKUP_EMBERGUARD_PLATE:
    case LOK_PICKUP_SITE_SCHEMATIC:
    case LOK_PICKUP_PULSE_LOCATOR:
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

static bool lok_world_is_surface(const lok_world_room *room)
{
    return room != NULL &&
           (room->kind == LOK_WORLD_OVERWORLD ||
            room->kind == LOK_WORLD_SETTLEMENT);
}

size_t lok_world_find_corresponding(size_t room_index,
                                    const char *target_layer)
{
    const lok_world_room *source;
    size_t index;
    if (room_index >= lok_world_room_count || target_layer == NULL)
        return SIZE_MAX;
    source = &lok_world_rooms[room_index];
    if (!lok_world_is_surface(source)) return SIZE_MAX;
    for (index = 0u; index < lok_world_room_count; ++index) {
        const lok_world_room *candidate = &lok_world_rooms[index];
        if (index != room_index && lok_world_is_surface(candidate) &&
            candidate->address_x == source->address_x &&
            candidate->address_y == source->address_y &&
            strcmp(candidate->layer, target_layer) == 0)
            return index;
    }
    return SIZE_MAX;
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
                if (exit->circuit_lock &&
                    (flags &
                     (uint64_t)LOK_WORLD_FLAG_CIRCUIT_KEY) == 0u)
                    continue;
                if (lok_world_bit_set(reachable, exit->target_room))
                    changed = true;
            }
            if (room->phase_gate &&
                (flags &
                 ((uint64_t)LOK_WORLD_FLAG_PHASE_DIAL |
                  (uint64_t)LOK_WORLD_FLAG_ECHO_STABILIZER)) ==
                ((uint64_t)LOK_WORLD_FLAG_PHASE_DIAL |
                 (uint64_t)LOK_WORLD_FLAG_ECHO_STABILIZER)) {
                const char *target_layer =
                    strcmp(room->layer, "echo") == 0 ?
                    "hearthside" : "echo";
                size_t corresponding = lok_world_find_corresponding(
                    room_index, target_layer);
                if (corresponding < lok_world_room_count &&
                    lok_world_bit_set(reachable, corresponding))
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

/*
 * The compiled layer tables are the only description of a room's floor,
 * so a table that is missing, ragged, or out of range would silently turn
 * into open ground at runtime.  Every failure names the room and the cell
 * so tools/compile_world.py can be pointed at the offending source.
 */
static bool lok_world_validate_layers(const lok_world_room *room,
                                      char *error, size_t error_size)
{
    const lok_world_layers *layers = room->layers;
    int band_count;
    size_t index;

    if (layers == NULL)
        return lok_world_error(
            error, error_size, "room %s has no authored layers", room->id);
    if (layers->page < LOK_TILE_PAGE_HEARTHSIDE ||
        layers->page > LOK_TILE_PAGE_INTERIORS)
        return lok_world_error(
            error, error_size, "room %s has an unknown tile page", room->id);
    band_count = layers->page == LOK_TILE_PAGE_INTERIORS ? 9 : 6;
    if (layers->band < 0 || layers->band >= band_count)
        return lok_world_error(
            error, error_size, "room %s has band %d outside its page",
            room->id, layers->band);
    if (layers->ground == NULL || layers->structure == NULL ||
        layers->decoration_low == NULL ||
        layers->decoration_high == NULL || layers->collision == NULL ||
        layers->music_scene == NULL || layers->ambient_scene == NULL ||
        (layers->prop_count > 0u && layers->props == NULL) ||
        (layers->entry_safety_count > 0u && layers->entry_safety == NULL))
        return lok_world_error(
            error, error_size, "room %s has incomplete layer tables",
            room->id);
    for (index = 0u; index < (size_t)LOK_ROOM_CELL_COUNT; ++index) {
        size_t column = index % (size_t)LOK_WORLD_ROOM_COLUMNS;
        size_t row = index / (size_t)LOK_WORLD_ROOM_COLUMNS;
        if (layers->ground[index] < 0)
            return lok_world_error(
                error, error_size,
                "room %s has no ground cell at column %zu row %zu",
                room->id, column, row);
        if (layers->collision[index] > (uint8_t)LOK_COLLISION_LEDGE)
            return lok_world_error(
                error, error_size,
                "room %s has collision class %u at column %zu row %zu",
                room->id, (unsigned)layers->collision[index], column, row);
    }
    for (index = 0u; index < layers->entry_safety_count; ++index) {
        const lok_world_entry_safety *volume =
            &layers->entry_safety[index];
        if (volume->direction < LOK_WORLD_NORTH ||
            volume->direction > LOK_WORLD_EAST ||
            !(volume->radius > 0.0f) ||
            volume->x - volume->radius < 0.0f ||
            volume->y - volume->radius < 0.0f ||
            volume->x + volume->radius > LOK_WORLD_ROOM_WIDTH ||
            volume->y + volume->radius > LOK_WORLD_ROOM_HEIGHT)
            return lok_world_error(
                error, error_size,
                "room %s entry safety volume %zu leaves the room",
                room->id, index);
    }
    for (index = 0u; index < layers->prop_count; ++index) {
        const lok_world_prop *prop = &layers->props[index];
        if (prop->collision_half_width < 0.0f ||
            prop->collision_height < 0.0f)
            return lok_world_error(
                error, error_size,
                "room %s prop %zu has a negative footprint",
                room->id, index);
    }
    return true;
}

bool lok_world_catalog_validate(char *error, size_t error_size)
{
    uint64_t visited[(256u + 63u) / 64u] = {0};
    uint64_t final_flags = 0u;
    bool site_has_key[7] = {false, false, false, false,
                            false, false, false};
    bool site_has_lock[7] = {false, false, false, false,
                             false, false, false};
    size_t room_index;
    if (lok_world_room_count == 0u ||
        lok_world_room_count > 256u ||
        lok_world_pickup_count > 512u ||
        lok_world_exit_count > 512u)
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
            room->theme == NULL ||
            ((room->site == NULL) != (room->site_index < 0)) ||
            room->site_index < -1 || room->site_index >= 7 ||
            (room->kind == LOK_WORLD_LAIR && room->site == NULL))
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
        if (!lok_world_validate_layers(room, error, error_size))
            return false;
        for (other_index = room_index + 1u;
             other_index < lok_world_room_count; ++other_index) {
            const lok_world_room *other =
                &lok_world_rooms[other_index];
            if (strcmp(room->id, other->id) == 0)
                return lok_world_error(
                    error, error_size, "duplicate room id %s",
                    room->id);
            if (lok_world_is_surface(room) &&
                lok_world_is_surface(other) &&
                room->address_x == other->address_x &&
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
                exit->state_index >= lok_world_exit_count ||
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
                return_exit->target_room != room_index ||
                (exit->circuit_lock &&
                 (!return_exit->circuit_lock ||
                  return_exit->state_index != exit->state_index)))
                return lok_world_error(
                    error, error_size,
                    "exit %s -> %s is not reciprocal",
                    room->id, target->id);
            if (exit->circuit_lock) {
                if (room->site_index < 0)
                    return lok_world_error(
                        error, error_size,
                        "key door in %s has no lair site", room->id);
                site_has_lock[room->site_index] = true;
            }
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
                enemy->atlas_index < 0 ||
                enemy->atlas_index >= 24 ||
                enemy->boss_atlas_index < -1 ||
                enemy->boss_atlas_index >= 6)
                return lok_world_error(
                    error, error_size,
                    "room %s has invalid enemy %zu",
                    room->id, enemy_index);
            has_boss = has_boss || enemy->boss;
        }
        {
            size_t pickup_index;
            for (pickup_index = 0u;
                 pickup_index < room->pickup_count; ++pickup_index) {
                const lok_world_pickup *pickup =
                    &room->pickups[pickup_index];
                if (pickup->state_index >= lok_world_pickup_count ||
                    pickup->kind < LOK_PICKUP_SALVAGED_RIFLE ||
                    pickup->kind > LOK_PICKUP_PULSE_LOCATOR)
                    return lok_world_error(
                        error, error_size,
                        "room %s has invalid pickup %zu",
                        room->id, pickup_index);
                if (pickup->kind == LOK_PICKUP_CIRCUIT_KEY &&
                    room->site_index >= 0)
                    site_has_key[room->site_index] = true;
            }
        }
        if (room->boss != has_boss)
            return lok_world_error(
                error, error_size,
                "room %s boss metadata disagrees", room->id);
        if (room->phase_gate &&
            lok_world_find_corresponding(
                room_index,
                strcmp(room->layer, "echo") == 0 ?
                "hearthside" : "echo") == SIZE_MAX)
            return lok_world_error(
                error, error_size,
                "phase gate %s has no corresponding room", room->id);
    }
    for (room_index = 0u; room_index < 7u; ++room_index) {
        if (site_has_lock[room_index] && !site_has_key[room_index])
            return lok_world_error(
                error, error_size,
                "lair site %zu has a lock but no key", room_index);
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
    if ((final_flags & LOK_WORLD_REQUIRED_FLAGS) !=
        LOK_WORLD_REQUIRED_FLAGS)
        return lok_world_error(
            error, error_size,
            "world progression cannot collect every campaign flag");
    if (error != NULL && error_size > 0u) error[0] = '\0';
    return true;
}
