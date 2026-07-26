#include "legend_of_kilix.h"

#include "kilix_state.h"
#include "kilix_state_codec.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define LOK_SAVE_APP_ID "legend-of-kilix"
#define LOK_SAVE_SCHEMA_VERSION UINT32_C(3)
#define LOK_SAVE_MAX_PAYLOAD 4096u
#define LOK_SAVE_POSITION_SCALE 256.0f
#define LOK_SAVE_V1_ROOM_WORDS 2u
#define LOK_SAVE_V1_PICKUP_WORDS 8u

typedef struct lok_save_decode_context {
    lok_game game;
} lok_save_decode_context;

#if defined(__GNUC__) || defined(__clang__)
__attribute__((format(printf, 3, 4)))
#endif
static void lok_save_error(char *error, size_t error_size,
                           const char *format, ...)
{
    va_list arguments;
    if (error == NULL || error_size == 0u) return;
    va_start(arguments, format);
    (void)vsnprintf(error, error_size, format, arguments);
    va_end(arguments);
}

static bool lok_save_filename(unsigned int slot, char *filename,
                              size_t filename_size)
{
    int length;
    if (slot < 1u || slot > 3u || filename == NULL ||
        filename_size == 0u)
        return false;
    length = snprintf(filename, filename_size, "slot-%u.sav", slot);
    return length >= 0 && (size_t)length < filename_size;
}

static lok_save_status lok_save_map_store_result(
    kilixstate_result result)
{
    switch (result) {
    case KILIXSTATE_OK:
        return LOK_SAVE_OK;
    case KILIXSTATE_NOT_FOUND:
        return LOK_SAVE_NOT_FOUND;
    case KILIXSTATE_CORRUPT:
        return LOK_SAVE_CORRUPT;
    case KILIXSTATE_INVALID:
    case KILIXSTATE_TOO_LARGE:
    case KILIXSTATE_BUFFER_TOO_SMALL:
    case KILIXSTATE_SECURITY:
        return LOK_SAVE_INVALID;
    case KILIXSTATE_IO_ERROR:
    case KILIXSTATE_NOT_INITIALIZED:
    default:
        return LOK_SAVE_IO_ERROR;
    }
}

static bool lok_save_store_open(kilixstate_store *store,
                                unsigned int slot,
                                const char *base_directory,
                                char *error, size_t error_size)
{
    kilixstate_options options;
    kilixstate_result result;
    char filename[32];
    if (store == NULL ||
        !lok_save_filename(slot, filename, sizeof filename)) {
        lok_save_error(error, error_size, "save slot must be 1, 2, or 3");
        return false;
    }
    kilixstate_options_init(&options);
    options.app_id = LOK_SAVE_APP_ID;
    options.filename = filename;
    options.base_directory = base_directory;
    options.max_payload = LOK_SAVE_MAX_PAYLOAD;
    options.format = KILIXSTATE_FORMAT_CRC32;
    result = kilixstate_store_init(store, &options);
    if (result != KILIXSTATE_OK) {
        lok_save_error(error, error_size, "cannot open save slot %u: %s",
                       slot, kilixstate_result_name(result));
        return false;
    }
    return true;
}

static bool lok_save_write_game(kilixstate_writer *writer,
                                const lok_game *game)
{
    size_t index;
    if (!kilixstate_write_u32(writer, LOK_SAVE_SCHEMA_VERSION) ||
        !kilixstate_write_u32(writer, (uint32_t)game->current_room) ||
        !kilixstate_write_i32(
            writer, (int32_t)lroundf(
                        game->player_x * LOK_SAVE_POSITION_SCALE)) ||
        !kilixstate_write_i32(
            writer, (int32_t)lroundf(
                        game->player_y * LOK_SAVE_POSITION_SCALE)) ||
        !kilixstate_write_i32(writer, (int32_t)game->vitality) ||
        !kilixstate_write_i32(
            writer, (int32_t)game->maximum_vitality) ||
        !kilixstate_write_i32(writer, (int32_t)game->rifle_charge) ||
        !kilixstate_write_i32(
            writer, (int32_t)game->maximum_rifle_charge) ||
        !kilixstate_write_u8(writer, (uint8_t)game->facing) ||
        !kilixstate_write_i32(writer, (int32_t)game->sparks) ||
        !kilixstate_write_i32(writer, (int32_t)game->circuit_keys) ||
        !kilixstate_write_u64(writer, game->world_flags) ||
        !kilixstate_write_u64(writer, game->play_time_ticks))
        return false;
    for (index = 0u; index < LOK_WORLD_ROOM_WORDS; ++index)
        if (!kilixstate_write_u64(writer, game->visited_rooms[index]))
            return false;
    for (index = 0u; index < LOK_WORLD_ROOM_WORDS; ++index)
        if (!kilixstate_write_u64(writer, game->cleared_rooms[index]))
            return false;
    for (index = 0u; index < LOK_WORLD_PICKUP_WORDS; ++index)
        if (!kilixstate_write_u64(writer, game->collected_pickups[index]))
            return false;
    for (index = 0u; index < LOK_WORLD_EXIT_WORDS; ++index)
        if (!kilixstate_write_u64(writer, game->opened_exits[index]))
            return false;
    for (index = 0u; index < LOK_WORLD_EXIT_WORDS; ++index)
        if (!kilixstate_write_u64(writer, game->inspected_exits[index]))
            return false;
    for (index = 0u; index < LOK_LAIR_SITE_COUNT; ++index)
        if (!kilixstate_write_u8(writer, game->lair_keys[index]))
            return false;
    if (!kilixstate_write_u8(writer, game->site_schematics) ||
        !kilixstate_write_u8(writer, game->pulse_locators) ||
        !kilixstate_write_u8(writer, (uint8_t)game->selected_tool) ||
        !kilixstate_write_u16(writer, game->story_events) ||
        !kilixstate_write_u8(writer, game->canister_slots))
        return false;
    for (index = 0u; index < LOK_MAX_CANISTERS; ++index)
        if (!kilixstate_write_u8(
                writer, game->canister_contents[index]))
            return false;
    for (index = 0u;
         index < LOK_MINIGAME_COUNT - 1u; ++index)
        if (!kilixstate_write_u32(
                writer, game->minigame_records[index]))
            return false;
    return true;
}

static bool lok_save_read_core(kilixstate_reader *reader,
                               lok_game *candidate,
                               uint32_t *room_index,
                               int32_t *player_x,
                               int32_t *player_y)
{
    int32_t value;
    uint8_t facing;
    if (!kilixstate_read_u32(reader, room_index) ||
        !kilixstate_read_i32(reader, player_x) ||
        !kilixstate_read_i32(reader, player_y) ||
        !kilixstate_read_i32(reader, &value))
        return false;
    candidate->vitality = (int)value;
    if (!kilixstate_read_i32(reader, &value)) return false;
    candidate->maximum_vitality = (int)value;
    if (!kilixstate_read_i32(reader, &value)) return false;
    candidate->rifle_charge = (int)value;
    if (!kilixstate_read_i32(reader, &value)) return false;
    candidate->maximum_rifle_charge = (int)value;
    if (!kilixstate_read_u8(reader, &facing) ||
        !kilixstate_read_i32(reader, &value))
        return false;
    candidate->facing = (lok_direction)facing;
    candidate->sparks = (int)value;
    if (!kilixstate_read_i32(reader, &value)) return false;
    candidate->circuit_keys = (int)value;
    return kilixstate_read_u64(reader, &candidate->world_flags) &&
           kilixstate_read_u64(reader, &candidate->play_time_ticks);
}

static bool lok_save_finish_decode(lok_save_decode_context *decoded,
                                   lok_game *candidate,
                                   uint32_t room_index,
                                   int32_t player_x,
                                   int32_t player_y,
                                   uint8_t facing)
{
    char validation_error[128];
    if (decoded == NULL || room_index >= lok_world_room_count ||
        facing > (uint8_t)LOK_DIRECTION_UP)
        return false;
    candidate->beam_emitter_unlocked =
        (candidate->world_flags &
         (uint64_t)LOK_WORLD_FLAG_BEAM_EMITTER) != 0u;
    candidate->current_room = (size_t)room_index;
    candidate->player_x =
        (float)player_x / LOK_SAVE_POSITION_SCALE;
    candidate->player_y =
        (float)player_y / LOK_SAVE_POSITION_SCALE;
    candidate->notice_timer = 0.0f;
    candidate->notice[0] = '\0';
    candidate->item_raise_timer = 0.0f;
    candidate->movement_lock_timer = 0.0f;
    candidate->tool_cooldown = 0.0f;
    candidate->tool_effect_timer = 0.0f;
    candidate->scanner_timer = 0.0f;
    candidate->inventory_active = false;
    candidate->inventory_cursor = (int)candidate->selected_tool;
    candidate->transit_active = false;
    candidate->transit_selection = 0;
    candidate->minigame_kind = LOK_MINIGAME_NONE;
    candidate->minigame_phase = LOK_MINIGAME_PHASE_NONE;
    candidate->minigame_timer = 0.0f;
    candidate->minigame_practice = false;
    candidate->minigame_result_medal = false;
    if (!lok_game_enter_room(
            candidate, (size_t)room_index,
            candidate->player_x, candidate->player_y))
        return false;
    candidate->notice_timer = 0.0f;
    candidate->notice[0] = '\0';
    if (!lok_game_validate(
            candidate, validation_error, sizeof validation_error))
        return false;
    decoded->game = *candidate;
    return true;
}

static bool lok_save_read_v1(kilixstate_reader *reader, void *context)
{
    lok_save_decode_context *decoded = context;
    lok_game candidate;
    uint32_t room_index;
    int32_t player_x;
    int32_t player_y;
    size_t index;
    if (decoded == NULL) return false;
    lok_game_init(&candidate);
    if (!lok_save_read_core(
            reader, &candidate, &room_index, &player_x, &player_y))
        return false;
    for (index = 0u; index < LOK_SAVE_V1_ROOM_WORDS; ++index)
        if (!kilixstate_read_u64(
                reader, &candidate.visited_rooms[index]))
            return false;
    for (index = 0u; index < LOK_SAVE_V1_ROOM_WORDS; ++index)
        if (!kilixstate_read_u64(
                reader, &candidate.cleared_rooms[index]))
            return false;
    for (index = 0u; index < LOK_SAVE_V1_PICKUP_WORDS; ++index)
        if (!kilixstate_read_u64(
                reader, &candidate.collected_pickups[index]))
            return false;
    if (!kilixstate_reader_require_finished(reader))
        return false;
    if (candidate.circuit_keys > 0)
        candidate.lair_keys[0] =
            (uint8_t)(candidate.circuit_keys > (int)UINT8_MAX ?
                      UINT8_MAX : candidate.circuit_keys);
    candidate.selected_tool = LOK_TOOL_ECHO_SCANNER;
    if ((candidate.world_flags &
         (uint64_t)LOK_WORLD_FLAG_HEARTHMARKET_CANISTER) != 0u) {
        candidate.canister_slots = 1u;
        candidate.canister_contents[0] =
            (uint8_t)LOK_CANISTER_EMBER_GEL;
    }
    return lok_save_finish_decode(
        decoded, &candidate, room_index, player_x, player_y,
        (uint8_t)candidate.facing);
}

static bool lok_save_read_campaign(kilixstate_reader *reader,
                                   void *context,
                                   bool has_inspected_exits)
{
    lok_save_decode_context *decoded = context;
    lok_game candidate;
    uint32_t room_index;
    int32_t player_x;
    int32_t player_y;
    uint8_t selected_tool;
    size_t index;
    if (decoded == NULL) return false;
    lok_game_init(&candidate);
    if (!lok_save_read_core(
            reader, &candidate, &room_index, &player_x, &player_y))
        return false;
    for (index = 0u; index < LOK_WORLD_ROOM_WORDS; ++index)
        if (!kilixstate_read_u64(
                reader, &candidate.visited_rooms[index]))
            return false;
    for (index = 0u; index < LOK_WORLD_ROOM_WORDS; ++index)
        if (!kilixstate_read_u64(
                reader, &candidate.cleared_rooms[index]))
            return false;
    for (index = 0u; index < LOK_WORLD_PICKUP_WORDS; ++index)
        if (!kilixstate_read_u64(
                reader, &candidate.collected_pickups[index]))
            return false;
    for (index = 0u; index < LOK_WORLD_EXIT_WORDS; ++index)
        if (!kilixstate_read_u64(
                reader, &candidate.opened_exits[index]))
            return false;
    if (has_inspected_exits) {
        for (index = 0u; index < LOK_WORLD_EXIT_WORDS; ++index)
            if (!kilixstate_read_u64(
                    reader, &candidate.inspected_exits[index]))
                return false;
    }
    for (index = 0u; index < LOK_LAIR_SITE_COUNT; ++index)
        if (!kilixstate_read_u8(reader, &candidate.lair_keys[index]))
            return false;
    if (!kilixstate_read_u8(reader, &candidate.site_schematics) ||
        !kilixstate_read_u8(reader, &candidate.pulse_locators) ||
        !kilixstate_read_u8(reader, &selected_tool) ||
        !kilixstate_read_u16(reader, &candidate.story_events) ||
        !kilixstate_read_u8(reader, &candidate.canister_slots))
        return false;
    candidate.selected_tool = (lok_tool)selected_tool;
    for (index = 0u; index < LOK_MAX_CANISTERS; ++index)
        if (!kilixstate_read_u8(
                reader, &candidate.canister_contents[index]))
            return false;
    for (index = 0u;
         index < LOK_MINIGAME_COUNT - 1u; ++index)
        if (!kilixstate_read_u32(
                reader, &candidate.minigame_records[index]))
            return false;
    if (!kilixstate_reader_require_finished(reader))
        return false;
    return lok_save_finish_decode(
        decoded, &candidate, room_index, player_x, player_y,
        (uint8_t)candidate.facing);
}

static bool lok_save_read_v2(kilixstate_reader *reader, void *context)
{
    return lok_save_read_campaign(reader, context, false);
}

static bool lok_save_read_v3(kilixstate_reader *reader, void *context)
{
    return lok_save_read_campaign(reader, context, true);
}

lok_save_status lok_game_save_slot(const lok_game *game, unsigned int slot,
                                   const char *base_directory, char *error,
                                   size_t error_size)
{
    kilixstate_store store;
    kilixstate_writer writer;
    kilixstate_result result;
    uint8_t payload[LOK_SAVE_MAX_PAYLOAD];
    char validation_error[128];
    size_t payload_size;

    if (error != NULL && error_size > 0u) error[0] = '\0';
    if (game == NULL ||
        !lok_game_validate(
            game, validation_error, sizeof validation_error)) {
        lok_save_error(error, error_size, "cannot save invalid game: %s",
                       game == NULL ? "null state" : validation_error);
        return LOK_SAVE_INVALID;
    }
    (void)memset(&store, 0, sizeof store);
    if (!lok_save_store_open(
            &store, slot, base_directory, error, error_size))
        return LOK_SAVE_INVALID;
    kilixstate_writer_init(&writer, payload, sizeof payload);
    if (!lok_save_write_game(&writer, game) ||
        kilixstate_writer_result(&writer) != KILIXSTATE_CODEC_OK) {
        kilixstate_store_close(&store);
        lok_save_error(error, error_size, "save payload is too large");
        return LOK_SAVE_INVALID;
    }
    payload_size = kilixstate_writer_size(&writer);
    result = kilixstate_save(&store, payload, payload_size);
    kilixstate_store_close(&store);
    if (result != KILIXSTATE_OK) {
        lok_save_error(error, error_size, "cannot write save slot %u: %s",
                       slot, kilixstate_result_name(result));
    }
    return lok_save_map_store_result(result);
}

lok_save_status lok_game_load_slot(lok_game *game, unsigned int slot,
                                   const char *base_directory, char *error,
                                   size_t error_size)
{
    static const kilixstate_migration migrations[] = {
        {UINT32_C(1), 0u, false, lok_save_read_v1},
        {UINT32_C(2), 0u, false, lok_save_read_v2},
        {LOK_SAVE_SCHEMA_VERSION, 0u, false, lok_save_read_v3}
    };
    kilixstate_store store;
    kilixstate_result result;
    kilixstate_codec_result codec_result;
    lok_save_decode_context decoded;
    uint8_t payload[LOK_SAVE_MAX_PAYLOAD];
    size_t payload_size = 0u;
    lok_save_status status;

    if (error != NULL && error_size > 0u) error[0] = '\0';
    if (game == NULL) {
        lok_save_error(error, error_size, "cannot load into null state");
        return LOK_SAVE_INVALID;
    }
    (void)memset(&store, 0, sizeof store);
    if (!lok_save_store_open(
            &store, slot, base_directory, error, error_size))
        return LOK_SAVE_INVALID;
    result = kilixstate_load(
        &store, payload, sizeof payload, &payload_size);
    kilixstate_store_close(&store);
    if (result != KILIXSTATE_OK) {
        status = lok_save_map_store_result(result);
        lok_save_error(error, error_size, "cannot load save slot %u: %s",
                       slot, kilixstate_result_name(result));
        return status;
    }
    (void)memset(&decoded, 0, sizeof decoded);
    codec_result = kilixstate_migrate(
        payload, payload_size, migrations,
        sizeof migrations / sizeof migrations[0],
        &decoded, NULL);
    if (codec_result != KILIXSTATE_CODEC_OK) {
        lok_save_error(error, error_size, "save slot %u is incompatible: %s",
                       slot, kilixstate_codec_result_name(codec_result));
        return LOK_SAVE_CORRUPT;
    }
    *game = decoded.game;
    return LOK_SAVE_OK;
}

lok_save_status lok_game_delete_slot(unsigned int slot,
                                     const char *base_directory,
                                     char *error, size_t error_size)
{
    kilixstate_store store;
    kilixstate_result result;
    if (error != NULL && error_size > 0u) error[0] = '\0';
    (void)memset(&store, 0, sizeof store);
    if (!lok_save_store_open(
            &store, slot, base_directory, error, error_size))
        return LOK_SAVE_INVALID;
    result = kilixstate_remove(&store);
    kilixstate_store_close(&store);
    if (result == KILIXSTATE_NOT_FOUND) return LOK_SAVE_OK;
    if (result != KILIXSTATE_OK)
        lok_save_error(error, error_size, "cannot delete save slot %u: %s",
                       slot, kilixstate_result_name(result));
    return lok_save_map_store_result(result);
}

bool lok_game_save_slot_exists(unsigned int slot,
                               const char *base_directory)
{
    lok_game game;
    return lok_game_load_slot(
               &game, slot, base_directory, NULL, 0u) == LOK_SAVE_OK;
}

const char *lok_save_status_name(lok_save_status status)
{
    switch (status) {
    case LOK_SAVE_OK: return "ok";
    case LOK_SAVE_NOT_FOUND: return "not-found";
    case LOK_SAVE_CORRUPT: return "corrupt";
    case LOK_SAVE_INVALID: return "invalid";
    case LOK_SAVE_IO_ERROR: return "io-error";
    default: return "unknown";
    }
}
