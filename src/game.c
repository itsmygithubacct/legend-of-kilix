#include "legend_of_kilix.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define LOK_PLAYER_MARGIN 20.0f
#define LOK_PLAYER_COLLISION_HALF_WIDTH 12.0f
#define LOK_PLAYER_COLLISION_HEIGHT 16.0f
#define LOK_CHARACTER_COLLISION_HALF_WIDTH 12.0f
#define LOK_CHARACTER_COLLISION_HEIGHT 16.0f
#define LOK_BOSS_COLLISION_HALF_WIDTH 30.0f
#define LOK_BOSS_COLLISION_HEIGHT 24.0f
#define LOK_PLAYER_SPEED 128.0f
#define LOK_LASER_SPEED 420.0f
#define LOK_LASER_HIT_RADIUS 25.0f
#define LOK_ATTACK_COOLDOWN 0.18f
#define LOK_RIFLE_BUTT_DURATION 0.13f
#define LOK_MUZZLE_FLASH_DURATION 0.07f
#define LOK_RIFLE_BUTT_REACH 58.0f
#define LOK_RIFLE_BUTT_HALF_WIDTH 32.0f
#define LOK_TILE_SWEEP_STEP 8.0f
#define LOK_ARCSTEP_REACH 92.0f
#define LOK_ENEMY_KNOCKBACK_SPEED 118.0f
#define LOK_PLAYER_KNOCKBACK_SPEED 148.0f
#define LOK_SCANNER_REVEAL_SECONDS 3.0f
#define LOK_MINIGAME_MAX_SECONDS 75.0f
#define LOK_GAME_KNOWN_WORLD_FLAGS \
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

static void lok_game_notice(lok_game *game, const char *text);

typedef struct lok_collision_box {
    float left;
    float top;
    float right;
    float bottom;
} lok_collision_box;

static const char *const LOK_TRANSIT_ROOM_IDS[LOK_TRANSIT_STOP_COUNT] = {
    "parallax-gate",
    "mosswire-square",
    "coilport-quay",
    "bellows-reach-observatory",
    "cinderrail-outpost",
    "frostline-refuge",
};

static const char *const LOK_TRANSIT_NAMES[LOK_TRANSIT_STOP_COUNT] = {
    "HEARTHMARKET PARALLAX",
    "MOSSWIRE SQUARE",
    "COILPORT QUAY",
    "BELLOWS REACH",
    "CINDERRAIL OUTPOST",
    "FROSTLINE REFUGE",
};

typedef struct lok_room_collision {
    const lok_world_room *room;
    uint64_t world_flags;
} lok_room_collision;

/*
 * The grid predicate keeps the room border closed - actors leave through an
 * exit trigger, never by walking off the map - and defers every interior
 * cell to the room's authored collision layer.  A NULL context, or a room
 * whose layers have not been compiled, leaves the interior open.
 */
static bool lok_demo_cell_walkable(void *context, kilix_world_cell cell)
{
    const lok_room_collision *collision =
        (const lok_room_collision *)context;

    if (cell.x <= 0 || cell.x >= LOK_ROOM_COLUMNS - 1 ||
        cell.y <= 0 || cell.y >= LOK_ROOM_ROWS - 1)
        return false;
    if (collision == NULL) return true;
    return lok_world_cell_walkable(
        collision->room, (int)cell.x, (int)cell.y,
        collision->world_flags);
}

static void lok_room_collision_init(lok_room_collision *collision,
                                    const lok_game *game)
{
    collision->room =
        game != NULL ? lok_world_room_at(game->current_room) : NULL;
    collision->world_flags = game != NULL ? game->world_flags : 0u;
}

/*
 * Cell holding a logical coordinate, saturated one cell outside the grid so
 * a wild coordinate can never index past the border.
 */
static int lok_room_cell_index(float value, int limit)
{
    float cell = floorf(value / (float)LOK_TILE_SIZE);
    if (!(cell >= 0.0f)) return -1;
    if (cell >= (float)limit) return limit;
    return (int)cell;
}

/*
 * Point test against the room's authored collision layer.  The border is
 * always closed - actors leave through an exit trigger, never by walking off
 * the map - and every interior cell defers to what the room author compiled.
 * Hazard cells depend on world flags, so proofing can open ground that was
 * previously refused.
 */
static bool lok_room_point_walkable(const lok_world_room *room,
                                    uint64_t world_flags, float x, float y)
{
    lok_room_collision collision;
    kilix_world_grid grid;
    kilix_world_td_layout layout;
    kilix_world_cell cell;

    collision.room = room;
    collision.world_flags = world_flags;
    if (kilix_world_grid_init(
            &grid, LOK_ROOM_COLUMNS, LOK_ROOM_ROWS, &collision,
            lok_demo_cell_walkable, NULL, NULL) != KILIX_WORLD_OK)
        return false;
    if (!kilix_world_td_layout_init(
            &layout, 0.0f, 0.0f,
            (float)LOK_TILE_SIZE, (float)LOK_TILE_SIZE))
        return false;
    if (kilix_world_td_point_cell(&grid, &layout, x, y, &cell) !=
        KILIX_WORLD_OK)
        return false;
    return kilix_world_cell_walkable(&grid, cell);
}

static lok_collision_box lok_feet_box(float x, float y,
                                      float half_width, float height)
{
    return (lok_collision_box){
        x - half_width, y - height, x + half_width, y
    };
}

static lok_collision_box lok_player_box(float x, float y)
{
    return lok_feet_box(x, y, LOK_PLAYER_COLLISION_HALF_WIDTH,
                        LOK_PLAYER_COLLISION_HEIGHT);
}

static lok_collision_box lok_enemy_box(const lok_enemy *enemy,
                                       float x, float y)
{
    bool boss = enemy != NULL && enemy->boss;
    return lok_feet_box(
        x, y,
        boss ? LOK_BOSS_COLLISION_HALF_WIDTH :
               LOK_CHARACTER_COLLISION_HALF_WIDTH,
        boss ? LOK_BOSS_COLLISION_HEIGHT :
               LOK_CHARACTER_COLLISION_HEIGHT);
}

static bool lok_collision_boxes_intersect(lok_collision_box first,
                                          lok_collision_box second)
{
    return first.left < second.right && first.right > second.left &&
           first.top < second.bottom && first.bottom > second.top;
}

static bool lok_room_box_walkable(const lok_world_room *room,
                                  uint64_t world_flags,
                                  lok_collision_box box)
{
    /* Feet boxes are half-open, just like actor/prop overlap tests. */
    box.right = nextafterf(box.right, box.left);
    box.bottom = nextafterf(box.bottom, box.top);
    float width = box.right - box.left;
    float height = box.bottom - box.top;
    if (!lok_room_point_walkable(room, world_flags, box.left, box.top) ||
        !lok_room_point_walkable(room, world_flags, box.right, box.top) ||
        !lok_room_point_walkable(room, world_flags, box.left, box.bottom) ||
        !lok_room_point_walkable(room, world_flags, box.right, box.bottom))
        return false;
    if (width > (float)LOK_TILE_SIZE &&
        (!lok_room_point_walkable(room, world_flags, (box.left + box.right) * 0.5f, box.top) ||
         !lok_room_point_walkable(room, world_flags, (box.left + box.right) * 0.5f, box.bottom)))
        return false;
    return height <= (float)LOK_TILE_SIZE ||
           (lok_room_point_walkable(room, world_flags, box.left, (box.top + box.bottom) * 0.5f) &&
            lok_room_point_walkable(room, world_flags, box.right, (box.top + box.bottom) * 0.5f));
}

static bool lok_box_clear_of_room(const lok_world_room *room,
                                  uint64_t world_flags,
                                  lok_collision_box box)
{
    const lok_world_prop *props;
    size_t prop_count;
    size_t index;
    if (room == NULL || !lok_room_box_walkable(room, world_flags, box))
        return false;
    props = lok_world_room_props(room, &prop_count);
    for (index = 0u; index < prop_count; ++index) {
        const lok_world_prop *prop = &props[index];
        lok_collision_box prop_box;
        if (prop->collision_half_width <= 0.0f ||
            prop->collision_height <= 0.0f)
            continue;
        prop_box = lok_feet_box(
            prop->x, prop->y, prop->collision_half_width,
            prop->collision_height);
        if (lok_collision_boxes_intersect(box, prop_box)) return false;
    }
    for (index = 0u; index < room->npc_count; ++index) {
        lok_collision_box npc_box = lok_feet_box(
            room->npcs[index].x, room->npcs[index].y,
            LOK_CHARACTER_COLLISION_HALF_WIDTH,
            LOK_CHARACTER_COLLISION_HEIGHT);
        if (lok_collision_boxes_intersect(box, npc_box)) return false;
    }
    return true;
}

/* Room rectangle only: the spawn gate, which must not consult geometry. */
static bool lok_room_bounds_contain(float x, float y)
{
    return x >= LOK_PLAYER_MARGIN &&
           x <= (float)LOK_ROOM_WIDTH - LOK_PLAYER_MARGIN &&
           y >= LOK_PLAYER_MARGIN &&
           y <= (float)LOK_ROOM_HEIGHT - LOK_PLAYER_MARGIN;
}

static bool lok_player_tile_position_walkable(const lok_game *game,
                                             float x, float y)
{
    lok_room_collision collision;
    lok_room_collision_init(&collision, game);
    return lok_room_box_walkable(collision.room, collision.world_flags,
                                 lok_player_box(x, y));
}

/* Both defined below; the escape and settle scans call them earlier. */
static bool lok_player_position_clear(const lok_game *game,
                                      float x, float y);
static bool lok_player_leap_path_clear(const lok_game *game,
                                       float from_x, float from_y,
                                       float to_x, float to_y);
static bool lok_room_nearest_open_position(
    const lok_game *game, float x, float y, float *out_x, float *out_y,
    float *out_distance_squared);

/*
 * Projectiles and knocked-back enemies are stopped by structure but not by
 * floor hazards: hazards gate Kilix alone, and only until he is proofed.
 */
static bool lok_room_point_open(const lok_game *game, float x, float y)
{
    const lok_world_room *room =
        game != NULL ? lok_world_room_at(game->current_room) : NULL;
    int column = lok_room_cell_index(x, LOK_ROOM_COLUMNS);
    int row = lok_room_cell_index(y, LOK_ROOM_ROWS);

    if (column <= 0 || column >= LOK_ROOM_COLUMNS - 1 ||
        row <= 0 || row >= LOK_ROOM_ROWS - 1)
        return false;
    return lok_world_cell_collision(room, column, row) !=
           LOK_COLLISION_SOLID;
}

/*
 * Nearest cell centre the player footprint fits inside.  This is the
 * recovery scan for a position that is already inside authored geometry, so
 * it never runs while Kilix is standing somewhere legal.
 */
/*
 * `strict` asks for somewhere the player fully fits - clear of tiles, props,
 * NPCs and live enemies.  A crowded room may offer no such cell, and being
 * stuck inside a wall is worse than standing in someone, so the caller falls
 * back to tile clearance alone rather than leaving the player nowhere to go.
 */
static bool lok_room_nearest_open_position_where(
    const lok_game *game, float x, float y, float *out_x, float *out_y,
    float *out_distance_squared, bool strict)
{
    float best = 0.0f;
    bool found = false;
    int row;
    int column;

    for (row = 1; row < LOK_ROOM_ROWS - 1; ++row) {
        for (column = 1; column < LOK_ROOM_COLUMNS - 1; ++column) {
            float centre_x =
                ((float)column + 0.5f) * (float)LOK_TILE_SIZE;
            float centre_y = ((float)row + 0.5f) * (float)LOK_TILE_SIZE;
            float dx = centre_x - x;
            float dy = centre_y - y;
            float distance = dx * dx + dy * dy;
            if (found && distance >= best) continue;
            if (strict ? !lok_player_position_clear(game, centre_x, centre_y)
                       : !lok_player_tile_position_walkable(
                             game, centre_x, centre_y))
                continue;
            best = distance;
            found = true;
            if (out_x != NULL) *out_x = centre_x;
            if (out_y != NULL) *out_y = centre_y;
        }
    }
    if (found && out_distance_squared != NULL)
        *out_distance_squared = best;
    return found;
}

static bool lok_room_nearest_open_position(
    const lok_game *game, float x, float y, float *out_x, float *out_y,
    float *out_distance_squared)
{
    return lok_room_nearest_open_position_where(
               game, x, y, out_x, out_y, out_distance_squared, true) ||
           lok_room_nearest_open_position_where(
               game, x, y, out_x, out_y, out_distance_squared, false);
}

/*
 * Snap a spawn onto floor the room can hold.  Authored rooms no longer share
 * one open layout, so fixed entry points - phase shift, beacon transit,
 * knockout recovery, a restored save - can otherwise land inside structure.
 */
static void lok_room_settle_position(const lok_game *game,
                                     float *x, float *y)
{
    float settled_x;
    float settled_y;

    if (lok_player_position_clear(game, *x, *y)) return;
    if (!lok_room_nearest_open_position(
            game, *x, *y, &settled_x, &settled_y, NULL))
        return;
    *x = settled_x;
    *y = settled_y;
}

static bool lok_player_box_clear(const lok_game *game,
                                 lok_collision_box box)
{
    const lok_world_room *room;
    size_t index;
    if (game == NULL) return false;
    room = lok_world_room_at(game->current_room);
    if (!lok_box_clear_of_room(room, game->world_flags, box))
        return false;
    for (index = 0u; index < game->enemy_count; ++index) {
        const lok_enemy *enemy = &game->enemies[index];
        if (enemy->alive && lok_collision_boxes_intersect(
                box, lok_enemy_box(enemy, enemy->x, enemy->y)))
            return false;
    }
    return true;
}

static bool lok_player_position_clear(const lok_game *game,
                                      float x, float y)
{
    return lok_player_box_clear(game, lok_player_box(x, y));
}

static bool lok_enemy_position_clear(const lok_game *game,
                                     size_t enemy_index,
                                     float x, float y)
{
    const lok_enemy *enemy;
    lok_collision_box box;
    size_t index;
    if (game == NULL || enemy_index >= game->enemy_count) return false;
    enemy = &game->enemies[enemy_index];
    box = lok_enemy_box(enemy, x, y);
    if (!lok_box_clear_of_room(
            lok_world_room_at(game->current_room), game->world_flags, box) ||
        lok_collision_boxes_intersect(
            box, lok_player_box(game->player_x, game->player_y)))
        return false;
    for (index = 0u; index < game->enemy_count; ++index) {
        const lok_enemy *other = &game->enemies[index];
        if (index != enemy_index && other->alive &&
            lok_collision_boxes_intersect(
                box, lok_enemy_box(other, other->x, other->y)))
            return false;
    }
    return true;
}

static float lok_clampf(float value, float minimum, float maximum)
{
    if (value < minimum) {
        return minimum;
    }
    if (value > maximum) {
        return maximum;
    }
    return value;
}

static float lok_timer_advance(float timer, float seconds)
{
    return timer > seconds ? timer - seconds : 0.0f;
}

static uint64_t lok_tool_flag(lok_tool tool)
{
    switch (tool) {
    case LOK_TOOL_ECHO_SCANNER:
        return LOK_WORLD_FLAG_ECHO_SCANNER;
    case LOK_TOOL_CINDER_CHARGES:
        return LOK_WORLD_FLAG_CINDER_CHARGES;
    case LOK_TOOL_FORGE_PAWS:
        return LOK_WORLD_FLAG_FORGE_PAWS;
    case LOK_TOOL_MAGLINE:
        return LOK_WORLD_FLAG_MAGLINE;
    case LOK_TOOL_HEARTH_PRISM:
        return LOK_WORLD_FLAG_HEARTH_PRISM;
    case LOK_TOOL_ARCSTEP_SOLES:
        return LOK_WORLD_FLAG_ARCSTEP_SOLES;
    case LOK_TOOL_COUNT:
    default:
        return LOK_WORLD_FLAG_NONE;
    }
}

const char *lok_game_tool_name(lok_tool tool)
{
    switch (tool) {
    case LOK_TOOL_ECHO_SCANNER: return "ECHO SCANNER";
    case LOK_TOOL_CINDER_CHARGES: return "CINDER CHARGES";
    case LOK_TOOL_FORGE_PAWS: return "FORGE PAWS";
    case LOK_TOOL_MAGLINE: return "MAGLINE";
    case LOK_TOOL_HEARTH_PRISM: return "HEARTH PRISM";
    case LOK_TOOL_ARCSTEP_SOLES: return "ARCSTEP SOLES";
    case LOK_TOOL_COUNT:
    default:
        return "NO TOOL";
    }
}

const char *lok_game_canister_name(lok_canister_content content)
{
    switch (content) {
    case LOK_CANISTER_EMBER_GEL:
        return "EMBER GEL";
    case LOK_CANISTER_CHARGE_COOLANT:
        return "CHARGE COOLANT";
    case LOK_CANISTER_UTILITY_MOTE:
        return "UTILITY MOTE";
    case LOK_CANISTER_EMPTY:
    case LOK_CANISTER_CONTENT_COUNT:
    default:
        return "EMPTY CANISTER";
    }
}

bool lok_game_transit_unlocked(const lok_game *game)
{
    int sigils;
    if (game == NULL) return false;
    sigils =
        ((game->world_flags & LOK_WORLD_FLAG_LEAF_SIGIL) != 0u) +
        ((game->world_flags & LOK_WORLD_FLAG_WAVE_SIGIL) != 0u) +
        ((game->world_flags & LOK_WORLD_FLAG_PEAK_SIGIL) != 0u);
    return sigils >= 2;
}

const char *lok_game_transit_stop_name(size_t stop)
{
    return stop < LOK_TRANSIT_STOP_COUNT ?
           LOK_TRANSIT_NAMES[stop] : "UNKNOWN STOP";
}

size_t lok_game_transit_stop_room(size_t stop)
{
    return stop < LOK_TRANSIT_STOP_COUNT ?
           lok_world_find_room(LOK_TRANSIT_ROOM_IDS[stop]) : SIZE_MAX;
}

bool lok_game_use_canister(lok_game *game, size_t slot)
{
    lok_canister_content content;
    bool useful = false;
    if (game == NULL || slot >= game->canister_slots ||
        slot >= LOK_MAX_CANISTERS)
        return false;
    content = (lok_canister_content)game->canister_contents[slot];
    switch (content) {
    case LOK_CANISTER_EMBER_GEL:
        if (game->vitality < game->maximum_vitality) {
            game->vitality += 4;
            if (game->vitality > game->maximum_vitality)
                game->vitality = game->maximum_vitality;
            useful = true;
        }
        break;
    case LOK_CANISTER_CHARGE_COOLANT:
        if (game->rifle_charge < game->maximum_rifle_charge) {
            game->rifle_charge += 4;
            if (game->rifle_charge > game->maximum_rifle_charge)
                game->rifle_charge = game->maximum_rifle_charge;
            useful = true;
        }
        break;
    case LOK_CANISTER_UTILITY_MOTE:
        if (game->vitality < game->maximum_vitality) {
            game->vitality += 2;
            if (game->vitality > game->maximum_vitality)
                game->vitality = game->maximum_vitality;
            useful = true;
        }
        if (game->rifle_charge < game->maximum_rifle_charge) {
            game->rifle_charge += 2;
            if (game->rifle_charge > game->maximum_rifle_charge)
                game->rifle_charge = game->maximum_rifle_charge;
            useful = true;
        }
        if (game->tool_cooldown > 0.0f) {
            game->tool_cooldown = 0.0f;
            useful = true;
        }
        if (useful)
            game->player_invulnerability_timer = 0.45f;
        break;
    case LOK_CANISTER_EMPTY:
    case LOK_CANISTER_CONTENT_COUNT:
    default:
        break;
    }
    if (!useful) {
        lok_game_notice(
            game, content == LOK_CANISTER_EMPTY ?
            "CANISTER IS EMPTY" : "CANISTER NOT NEEDED");
        return false;
    }
    game->canister_contents[slot] = (uint8_t)LOK_CANISTER_EMPTY;
    game->item_raise_timer = LOK_ITEM_RAISE_SECONDS;
    game->movement_lock_timer = LOK_ITEM_RAISE_SECONDS;
    game->item_raise_kind =
        content == LOK_CANISTER_CHARGE_COOLANT ?
        LOK_PICKUP_CHARGE : LOK_PICKUP_HEALTH;
    lok_game_notice(game, "CANISTER USED");
    return true;
}

const char *lok_game_objective(const lok_game *game)
{
    uint64_t flags;
    const uint64_t sigils =
        (uint64_t)LOK_WORLD_FLAG_LEAF_SIGIL |
        (uint64_t)LOK_WORLD_FLAG_WAVE_SIGIL |
        (uint64_t)LOK_WORLD_FLAG_PEAK_SIGIL;
    const uint64_t cores =
        (uint64_t)LOK_WORLD_FLAG_RAIL_CORE |
        (uint64_t)LOK_WORLD_FLAG_CROWN_CORE;
    if (game == NULL) return "ANSWER THE COLD SIGNAL";
    flags = game->world_flags;
    if ((flags & LOK_WORLD_FLAG_SALVAGED_RIFLE) == 0u)
        return "RECOVER THE SALVAGED RIFLE";
    if ((flags & LOK_WORLD_FLAG_COLD_SPARK_CLEARED) == 0u)
        return "SEARCH COLD SPARK HOLLOW";
    if ((flags & LOK_WORLD_FLAG_BEAM_EMITTER) == 0u)
        return "RECOVER THE BEAM EMITTER";
    if ((flags & sigils) != sigils)
        return "RESTORE LEAF, WAVE, AND PEAK";
    if ((flags & LOK_WORLD_FLAG_PHASE_DIAL) == 0u)
        return "FIND DR. VENN AT PARALLAX";
    if ((flags & cores) != cores)
        return "RECOVER THE TWO BEACON CORES";
    if ((flags & LOK_WORLD_FLAG_SOVEREIGN_DEFEATED) == 0u)
        return "ENTER THE NULL HEARTH";
    if ((flags & LOK_WORLD_FLAG_COMMON_HEARTH_LIT) == 0u)
        return "SHARE FIRE WITH THE COMMON HEARTH";
    return "THE COMMON ROADS REMAIN OPEN";
}

static bool lok_story_claim(lok_game *game, uint16_t event)
{
    if ((game->story_events & event) != 0u)
        return false;
    game->story_events |= event;
    return true;
}

const char *lok_game_claim_cinematic(
    lok_game *game, size_t previous_room, uint64_t previous_flags,
    bool *sequence)
{
    const lok_world_room *room;
    uint64_t gained;
    if (sequence != NULL) *sequence = false;
    if (game == NULL) return NULL;
    gained = game->world_flags & ~previous_flags;
    room = lok_world_room_at(game->current_room);
    if (previous_room != game->current_room && room != NULL &&
        strcmp(room->id, "cold-spark-sealed-gallery") == 0 &&
        (game->world_flags &
         (uint64_t)LOK_WORLD_FLAG_ECHO_SCANNER) != 0u &&
        lok_story_claim(game, LOK_STORY_COLD_SPARK_VISION))
        return "cold-spark-vision";
    if ((gained & LOK_WORLD_FLAG_LEAF_SIGIL) != 0u &&
        lok_story_claim(game, LOK_STORY_SOOTBLOOM_RESTORED))
        return "sootbloom-restored";
    if ((gained & LOK_WORLD_FLAG_WAVE_SIGIL) != 0u &&
        lok_story_claim(game, LOK_STORY_COPPERWASH_RESTORED))
        return "copperwash-restored";
    if ((gained & LOK_WORLD_FLAG_PEAK_SIGIL) != 0u &&
        lok_story_claim(game, LOK_STORY_GLASSWIND_RESTORED))
        return "glasswind-restored";
    if ((gained & LOK_WORLD_FLAG_PHASE_DIAL) != 0u &&
        lok_story_claim(game, LOK_STORY_VENN_RESCUED))
        return "venn-rescue";
    if ((gained & LOK_WORLD_FLAG_RAIL_CORE) != 0u &&
        lok_story_claim(game, LOK_STORY_CINDERRAIL_RESTORED))
        return "cinderrail-restored";
    if ((gained & LOK_WORLD_FLAG_CROWN_CORE) != 0u &&
        lok_story_claim(game, LOK_STORY_FROSTLINE_RESTORED))
        return "frostline-restored";
    if (previous_room != game->current_room && room != NULL &&
        strcmp(room->id, "null-sovereign-chamber") == 0 &&
        lok_story_claim(game, LOK_STORY_SOVEREIGN_CONFRONTED))
        return "null-hearth-confrontation";
    if ((gained & LOK_WORLD_FLAG_COMMON_HEARTH_LIT) != 0u &&
        lok_story_claim(game, LOK_STORY_COMMON_HEARTH)) {
        game->story_events |= LOK_STORY_EPILOGUE;
        if (sequence != NULL) *sequence = true;
        return "common-hearth-ignition";
    }
    return NULL;
}

bool lok_game_tool_unlocked(const lok_game *game, lok_tool tool)
{
    uint64_t flag;
    if (game == NULL || tool < LOK_TOOL_ECHO_SCANNER ||
        tool >= LOK_TOOL_COUNT)
        return false;
    flag = lok_tool_flag(tool);
    return flag != 0u && (game->world_flags & flag) == flag;
}

bool lok_game_enemy_position(const lok_game *game, int enemy_index,
                             float *x, float *y)
{
    if (game == NULL || enemy_index < 0 ||
        (size_t)enemy_index >= game->enemy_count)
        return false;
    if (x) *x = game->enemies[enemy_index].x;
    if (y) *y = game->enemies[enemy_index].y;
    return true;
}

bool lok_game_enemy_is_ranged(const lok_game *game, int enemy_index)
{
    return game != NULL && enemy_index >= 0 &&
           (size_t)enemy_index < game->enemy_count &&
           game->enemies[enemy_index].ranged;
}

bool lok_game_enemy_alive(const lok_game *game, int enemy_index)
{
    return game != NULL && enemy_index >= 0 &&
           (size_t)enemy_index < game->enemy_count &&
           game->enemies[enemy_index].alive;
}

static bool lok_game_any_enemy_alive(const lok_game *game)
{
    size_t index;
    for (index = 0u; index < game->enemy_count; ++index) {
        if (game->enemies[index].alive) return true;
    }
    return false;
}

static void lok_clear_enemy_attack(lok_game *game)
{
    game->enemy_attack_actor = -1;
    game->enemy_attack_timer = 0.0f;
    game->enemy_attack_target_x = game->player_x;
    game->enemy_attack_target_y = game->player_y - 17.0f;
    game->enemy_attack_landed = false;
    game->enemy_attack_hit = false;
}

static void lok_direction_vector(lok_direction direction, float *x, float *y)
{
    *x = 0.0f;
    *y = 0.0f;
    switch (direction) {
    case LOK_DIRECTION_LEFT:
        *x = -1.0f;
        break;
    case LOK_DIRECTION_RIGHT:
        *x = 1.0f;
        break;
    case LOK_DIRECTION_UP:
        *y = -1.0f;
        break;
    case LOK_DIRECTION_DOWN:
    default:
        *y = 1.0f;
        break;
    }
}

static void lok_enemy_init(lok_enemy *enemy, float x, float y,
                           int vitality, int atlas_index,
                           int boss_atlas_index, uint64_t stable_key,
                           bool ranged, bool boss)
{
    (void)memset(enemy, 0, sizeof *enemy);
    enemy->x = x;
    enemy->y = y;
    enemy->vitality = vitality;
    enemy->maximum_vitality = vitality;
    enemy->atlas_index = atlas_index;
    enemy->boss_atlas_index = boss_atlas_index;
    enemy->boss_phase = 1;
    enemy->stable_key = stable_key;
    enemy->ranged = ranged;
    enemy->boss = boss;
    enemy->alive = true;
}

const char *lok_game_boss_title(int boss_atlas_index)
{
    switch (boss_atlas_index) {
    case 0: return "ROOTGLASS HART - REPEATED PATH";
    case 1: return "TIDECOIL LEVIATHAN - SINGLE CURRENT";
    case 2: return "BELLOWS COLOSSUS - EQUAL WEIGHT";
    case 3: return "FURNACE CHOIR - FINAL NOTE";
    case 4: return "AURORA CROWN ROC - FROZEN FLIGHT";
    case 5: return "NULL HEARTH SOVEREIGN - LAST CHARTER";
    default: return "SIGNAL KNOT - HOLD STILL";
    }
}

static bool lok_state_bit_get(const uint64_t *words, size_t capacity,
                              size_t index)
{
    return words != NULL && index < capacity &&
           (words[index / 64u] &
            (UINT64_C(1) << (index % 64u))) != 0u;
}

static void lok_state_bit_set(uint64_t *words, size_t capacity,
                              size_t index)
{
    if (words == NULL || index >= capacity) return;
    words[index / 64u] |= UINT64_C(1) << (index % 64u);
}

bool lok_game_room_visited(const lok_game *game, size_t room_index)
{
    return game != NULL &&
        lok_state_bit_get(
            game->visited_rooms, LOK_MAX_WORLD_ROOMS, room_index);
}

/*
 * A footstep when enough ground has been covered, chosen from the tile the
 * player is standing on. Returns false while the stride is still building,
 * so the caller can drive audio straight from it.
 *
 * The surface comes from the construction kit rather than the region: the
 * compiled ground layer carries road, plaza, bridge decking, stair and
 * threshold as distinct slots, so crossing a bridge sounds like wood without
 * anyone authoring a second map of materials.
 */
static void lok_game_queue_cue(lok_game *game, lok_audio_cue cue)
{
    if (game == NULL ||
        game->pending_cue_count >=
            sizeof game->pending_cues / sizeof game->pending_cues[0])
        return;
    game->pending_cues[game->pending_cue_count] = cue;
    game->pending_cue_count = (uint8_t)(game->pending_cue_count + 1u);
}

/* Oldest first, so a burst plays in the order it happened. */
bool lok_game_take_cue(lok_game *game, lok_audio_cue *cue)
{
    uint8_t index;
    if (game == NULL || cue == NULL || game->pending_cue_count == 0u)
        return false;
    *cue = game->pending_cues[0];
    game->pending_cue_count = (uint8_t)(game->pending_cue_count - 1u);
    for (index = 0u; index < game->pending_cue_count; ++index)
        game->pending_cues[index] = game->pending_cues[index + 1u];
    return true;
}

bool lok_game_take_footstep(lok_game *game, lok_audio_cue *cue)
{
    const lok_world_room *room;
    lok_world_surface surface;
    float stride = 26.0f;

    if (game == NULL || cue == NULL) return false;
    if (game->vitality <= 0 || game->step_distance < stride) return false;
    game->step_distance -= stride;
    room = lok_world_room_at(game->current_room);
    surface = lok_world_cell_surface(
        room, lok_room_cell_index(game->player_x, LOK_ROOM_COLUMNS),
        lok_room_cell_index(game->player_y, LOK_ROOM_ROWS));
    switch (surface) {
        case LOK_SURFACE_ROAD:  *cue = LOK_AUDIO_STEP_GRAVEL; break;
        case LOK_SURFACE_PAVED: *cue = LOK_AUDIO_STEP_STONE;  break;
        case LOK_SURFACE_WOOD:  *cue = LOK_AUDIO_STEP_WOOD;   break;
        case LOK_SURFACE_STONE: *cue = LOK_AUDIO_STEP_STONE;  break;
        case LOK_SURFACE_GROUND:
        default:
            /* Natural ground reads from the place it is in. */
            if (room != NULL &&
                strcmp(room->region, "frostline-crown") == 0)
                *cue = LOK_AUDIO_STEP_SNOW;
            else if (room != NULL &&
                     strcmp(room->region, "sootbloom-canopy") == 0)
                *cue = LOK_AUDIO_STEP_GRASS;
            else if (room != NULL &&
                     (room->kind == LOK_WORLD_CAVE ||
                      room->kind == LOK_WORLD_LAIR))
                *cue = LOK_AUDIO_STEP_METAL;
            else
                *cue = LOK_AUDIO_STEP_DIRT;
            break;
    }
    return true;
}

bool lok_game_room_cleared(const lok_game *game, size_t room_index)
{
    return game != NULL &&
        lok_state_bit_get(
            game->cleared_rooms, LOK_MAX_WORLD_ROOMS, room_index);
}

bool lok_game_pickup_collected(const lok_game *game,
                               size_t pickup_index)
{
    return game != NULL &&
        lok_state_bit_get(
            game->collected_pickups,
            LOK_MAX_WORLD_PICKUPS, pickup_index);
}

static void lok_game_notice(lok_game *game, const char *text)
{
    if (game == NULL) return;
    (void)snprintf(game->notice, sizeof game->notice, "%s",
                   text != NULL ? text : "");
    game->notice_timer = text != NULL && text[0] != '\0' ? 1.8f : 0.0f;
}

bool lok_game_enter_room(lok_game *game, size_t room_index,
                         float spawn_x, float spawn_y)
{
    const lok_world_room *room;
    size_t enemy_index;
    if (game == NULL || room_index >= lok_world_room_count ||
        room_index >= LOK_MAX_WORLD_ROOMS ||
        !isfinite(spawn_x) || !isfinite(spawn_y) ||
        !lok_room_bounds_contain(spawn_x, spawn_y))
        return false;
    room = &lok_world_rooms[room_index];
    if (room->enemy_count > LOK_MAX_ROOM_ENEMIES) return false;
    game->player_vx = game->player_vy = 0.0f;
    game->current_room = room_index;
    /*
     * Authored geometry settles the spawn rather than refusing it.  A room
     * whose entry point has drifted into a prop, an NPC, or a wall would
     * otherwise be unreachable, and a restored save standing in one would
     * strand the player there for good.
     */
    lok_room_settle_position(game, &spawn_x, &spawn_y);
    game->player_x = spawn_x;
    game->player_y = spawn_y;
    game->player_moving = false;
    game->laser.active = false;
    game->last_attack = LOK_ATTACK_NONE;
    game->attack_cooldown = 0.0f;
    game->attack_animation_timer = 0.0f;
    game->rifle_butt_timer = 0.0f;
    game->muzzle_flash_timer = 0.0f;
    game->movement_lock_timer = 0.0f;
    game->enemy_attack_cooldown =
        LOK_ENEMY_INITIAL_COOLDOWN_SECONDS;
    game->enemy_combat_active = false;
    game->enemy_awareness_delay = LOK_ENEMY_AWARENESS_DELAY_SECONDS;
    game->enemy_count = 0u;
    if (!lok_game_room_cleared(game, room_index)) {
        for (enemy_index = 0u;
             enemy_index < room->enemy_count; ++enemy_index) {
            const lok_world_enemy_spawn *spawn =
                &room->enemies[enemy_index];
            lok_enemy_init(
                &game->enemies[game->enemy_count],
                spawn->x, spawn->y, spawn->vitality,
                spawn->atlas_index, spawn->boss_atlas_index,
                (uint64_t)enemy_index, spawn->ranged, spawn->boss);
            game->enemy_count += 1u;
        }
    }
    game->encounter_cleared =
        room->enemy_count > 0u &&
        lok_game_room_cleared(game, room_index);
    lok_state_bit_set(
        game->visited_rooms, LOK_MAX_WORLD_ROOMS, room_index);
    lok_clear_enemy_attack(game);
    if (room->boss && !game->encounter_cleared &&
        room->enemy_count > 0u) {
        lok_game_notice(
            game, lok_game_boss_title(
                room->enemies[0].boss_atlas_index));
    } else {
        /*
         * A brief arrival toast, never the internal room slug: the room id is
         * a data key and must not reach the playfield.
         */
        char arrival[sizeof game->notice];
        lok_world_room_display_name(room, arrival, sizeof arrival);
        lok_game_notice(game, arrival);
    }
    return true;
}

int lok_difficulty_scale_damage(lok_difficulty difficulty, int damage,
                                bool boss)
{
    if (damage < 1) damage = 1;
    switch (difficulty) {
    case LOK_DIFFICULTY_STORY:
        /* Bosses still hurt, but a late phase never takes half the bar. */
        return boss && damage > 1 ? damage - 1 : damage;
    case LOK_DIFFICULTY_HARD:
        return boss ? damage + 1 : damage;
    case LOK_DIFFICULTY_NORMAL:
    case LOK_DIFFICULTY_COUNT:
    default:
        return damage;
    }
}

float lok_difficulty_scale_cooldown(lok_difficulty difficulty,
                                    float seconds)
{
    switch (difficulty) {
    case LOK_DIFFICULTY_STORY:
        return seconds * 1.45f;
    case LOK_DIFFICULTY_HARD:
        return seconds * 0.72f;
    case LOK_DIFFICULTY_NORMAL:
    case LOK_DIFFICULTY_COUNT:
    default:
        return seconds;
    }
}

int lok_difficulty_knockout_spark_loss(lok_difficulty difficulty,
                                       int sparks)
{
    if (difficulty != LOK_DIFFICULTY_HARD || sparks <= 0) return 0;
    return sparks / 4;
}

void lok_game_init(lok_game *game)
{
    if (game == NULL) {
        return;
    }
    (void)memset(game, 0, sizeof *game);
    game->maximum_vitality = 6;
    game->vitality = game->maximum_vitality;
    game->maximum_rifle_charge = 8;
    game->rifle_charge = game->maximum_rifle_charge;
    game->facing = LOK_DIRECTION_DOWN;
    game->beam_emitter_unlocked = false;
    game->selected_tool = LOK_TOOL_ECHO_SCANNER;
    game->minigame_kind = LOK_MINIGAME_NONE;
    (void)lok_game_enter_room(
        game, lok_world_start_room,
        lok_world_start_x, lok_world_start_y);
}

bool lok_game_can_fire_laser(const lok_game *game)
{
    return game != NULL && game->beam_emitter_unlocked &&
           game->vitality == game->maximum_vitality &&
           game->rifle_charge > 0;
}

lok_attack_kind lok_combat_resolve_primary_attack(const lok_game *game)
{
    if (game == NULL || game->vitality <= 0 ||
        (game->world_flags &
         (uint64_t)LOK_WORLD_FLAG_SALVAGED_RIFLE) == 0u)
        return LOK_ATTACK_NONE;
    return lok_game_can_fire_laser(game) ?
           LOK_ATTACK_LASER : LOK_ATTACK_RIFLE_BUTT;
}

static void lok_enemy_take_hit(lok_game *game, size_t enemy_index,
                               float direction_x, float direction_y,
                               int damage)
{
    lok_enemy *enemy;
    int previous_phase;
    if (enemy_index >= game->enemy_count || damage <= 0) return;
    enemy = &game->enemies[enemy_index];
    if (!enemy->alive || enemy->invulnerability_timer > 0.0f) return;
    previous_phase = enemy->boss_phase;
    enemy->vitality -= damage;
    if (enemy->boss) {
        if (enemy->vitality * 3 <= enemy->maximum_vitality)
            enemy->boss_phase = 3;
        else if (enemy->vitality * 3 <=
                 enemy->maximum_vitality * 2)
            enemy->boss_phase = 2;
        if (enemy->boss_phase != previous_phase) {
            lok_game_notice(
                game,
                enemy->boss_atlas_index == 5 ?
                (enemy->boss_phase == 2 ?
                 "ARCHIVE BODY BROKEN - KEEP BOTH ROADS OPEN" :
                 "SEPARATE THE STOLEN VOICES") :
                (enemy->boss_phase == 2 ?
                 "GUARDIAN PATTERN CHANGED" :
                 "GUARDIAN CORE EXPOSED"));
        }
    }
    enemy->hurt_timer = LOK_ENEMY_HURT_SECONDS;
    enemy->invulnerability_timer = LOK_ENEMY_HURT_SECONDS;
    enemy->knockback_x = direction_x * LOK_ENEMY_KNOCKBACK_SPEED;
    enemy->knockback_y = direction_y * LOK_ENEMY_KNOCKBACK_SPEED;
    game->hit_stop_timer = LOK_HIT_STOP_SECONDS;
    game->camera_shake_timer = LOK_CAMERA_SHAKE_SECONDS;
    if (enemy->vitality <= 0) {
        enemy->vitality = 0;
        enemy->alive = false;
        if (game->enemy_attack_actor == (int)enemy_index)
            lok_clear_enemy_attack(game);
        if (!lok_game_any_enemy_alive(game)) {
            const lok_world_room *room =
                lok_world_room_at(game->current_room);
            game->enemy_combat_active = false;
            game->encounter_cleared = true;
            lok_state_bit_set(
                game->cleared_rooms,
                LOK_MAX_WORLD_ROOMS, game->current_room);
            if (room != NULL)
                game->world_flags |= room->grant_flags;
            lok_clear_enemy_attack(game);
            if (game->difficulty == LOK_DIFFICULTY_STORY &&
                game->vitality > 0 &&
                game->vitality < game->maximum_vitality)
                game->vitality += 1;
            lok_game_notice(
                game, room != NULL && room->boss ?
                "BEACON GUARDIAN CLEARED" : "ROOM CLEAR");
        }
    }
}

static int lok_rifle_damage(const lok_game *game)
{
    int damage = 1;
    if (game == NULL) return damage;
    if ((game->world_flags &
         (uint64_t)LOK_WORLD_FLAG_FOCUSING_COIL_1) != 0u)
        damage += 1;
    if ((game->world_flags &
         (uint64_t)LOK_WORLD_FLAG_FOCUSING_COIL_2) != 0u)
        damage += 1;
    return damage;
}

static void lok_apply_rifle_butt_hits(lok_game *game,
                                      float direction_x,
                                      float direction_y)
{
    size_t index;
    bool connected = false;
    for (index = 0u; index < game->enemy_count; ++index) {
        const lok_enemy *enemy = &game->enemies[index];
        float dx;
        float dy;
        float forward;
        float lateral;
        if (!enemy->alive) continue;
        dx = enemy->x - game->player_x;
        dy = enemy->y - game->player_y;
        forward = dx * direction_x + dy * direction_y;
        lateral = -dx * direction_y + dy * direction_x;
        if (forward >= 0.0f && forward <= LOK_RIFLE_BUTT_REACH &&
            fabsf(lateral) <= LOK_RIFLE_BUTT_HALF_WIDTH) {
            lok_enemy_take_hit(
                game, index, direction_x, direction_y,
                lok_rifle_damage(game));
            connected = true;
        }
    }
    /*
     * A swing that lands on a body and one that meets the wall behind it are
     * different events; only the swing itself had a sound before, so both
     * read the same.
     */
    if (connected) {
        lok_game_queue_cue(game, LOK_AUDIO_RIFLE_BUTT_HIT_ENEMY);
    } else if (!lok_room_point_open(
                   game,
                   game->player_x + direction_x * LOK_RIFLE_BUTT_REACH,
                   game->player_y + direction_y * LOK_RIFLE_BUTT_REACH)) {
        lok_game_queue_cue(game, LOK_AUDIO_RIFLE_BUTT_HIT_STONE);
    }
}

bool lok_game_use_selected_tool(lok_game *game)
{
    float direction_x;
    float direction_y;
    size_t index;
    bool affected = false;
    if (game == NULL || game->vitality <= 0 ||
        game->tool_cooldown > 0.0f ||
        game->selected_tool < LOK_TOOL_ECHO_SCANNER ||
        game->selected_tool >= LOK_TOOL_COUNT)
        return false;
    if (!lok_game_tool_unlocked(game, game->selected_tool)) {
        lok_game_notice(game, "TOOL SLOT IS STILL EMPTY");
        return false;
    }
    lok_direction_vector(game->facing, &direction_x, &direction_y);
    game->tool_effect_timer = LOK_TOOL_EFFECT_SECONDS;
    game->movement_lock_timer = 0.10f;
    switch (game->selected_tool) {
    case LOK_TOOL_ECHO_SCANNER:
        game->scanner_timer = LOK_SCANNER_REVEAL_SECONDS;
        game->tool_cooldown = 0.45f;
        lok_game_notice(game, "ECHO ROUTES REVEALED");
        return true;
    case LOK_TOOL_CINDER_CHARGES:
        for (index = 0u; index < game->enemy_count; ++index) {
            float dx = game->enemies[index].x - game->player_x;
            float dy = game->enemies[index].y - game->player_y;
            float length = sqrtf(dx * dx + dy * dy);
            if (!game->enemies[index].alive || length > 106.0f)
                continue;
            if (length < 0.001f) length = 1.0f;
            lok_enemy_take_hit(
                game, index, dx / length, dy / length, 2);
            affected = true;
        }
        game->tool_cooldown = 1.10f;
        lok_game_notice(
            game, affected ? "CINDER BURST" : "CINDER CHARGE SET");
        break;
    case LOK_TOOL_FORGE_PAWS:
        for (index = 0u; index < game->enemy_count; ++index) {
            float dx = game->enemies[index].x - game->player_x;
            float dy = game->enemies[index].y - game->player_y;
            float forward = dx * direction_x + dy * direction_y;
            float lateral = -dx * direction_y + dy * direction_x;
            if (game->enemies[index].alive &&
                forward >= -12.0f && forward <= 86.0f &&
                fabsf(lateral) <= 54.0f) {
                lok_enemy_take_hit(
                    game, index, direction_x, direction_y, 2);
                affected = true;
            }
        }
        game->tool_cooldown = 0.72f;
        lok_game_notice(
            game, affected ? "FORGE IMPACT" : "FORGE PAWS");
        break;
    case LOK_TOOL_MAGLINE:
        {
            size_t nearest = SIZE_MAX;
            float nearest_distance = 220.0f * 220.0f;
            for (index = 0u; index < game->enemy_count; ++index) {
                float dx = game->enemies[index].x - game->player_x;
                float dy = game->enemies[index].y - game->player_y;
                float distance = dx * dx + dy * dy;
                if (game->enemies[index].alive &&
                    distance < nearest_distance) {
                    nearest = index;
                    nearest_distance = distance;
                }
            }
            if (nearest != SIZE_MAX) {
                lok_enemy *target = &game->enemies[nearest];
                float dx = game->player_x - target->x;
                float dy = game->player_y - target->y;
                float length = sqrtf(dx * dx + dy * dy);
                if (length < 0.001f) length = 1.0f;
                target->knockback_x =
                    dx / length * LOK_ENEMY_KNOCKBACK_SPEED * 1.8f;
                target->knockback_y =
                    dy / length * LOK_ENEMY_KNOCKBACK_SPEED * 1.8f;
                lok_enemy_take_hit(
                    game, nearest, dx / length, dy / length, 1);
                affected = true;
            }
        }
        game->tool_cooldown = 0.80f;
        lok_game_notice(
            game, affected ? "MAGLINE LATCHED" : "NO MAGLINE TARGET");
        break;
    case LOK_TOOL_HEARTH_PRISM:
        if (game->vitality < game->maximum_vitality)
            game->vitality += 1;
        if (game->rifle_charge < game->maximum_rifle_charge)
            game->rifle_charge += 1;
        for (index = 0u; index < game->enemy_count; ++index) {
            float dx = game->enemies[index].x - game->player_x;
            float dy = game->enemies[index].y - game->player_y;
            if (game->enemies[index].alive &&
                game->enemies[index].ranged &&
                dx * dx + dy * dy <= 150.0f * 150.0f) {
                lok_enemy_take_hit(
                    game, index,
                    dx < 0.0f ? -1.0f : 1.0f, 0.0f, 1);
                affected = true;
            }
        }
        game->tool_cooldown = 2.2f;
        lok_game_notice(
            game, affected ? "HEARTHLIGHT FLARE" : "HEARTHLIGHT RESTORED");
        break;
    case LOK_TOOL_ARCSTEP_SOLES:
        {
            /*
             * The burst carries Kilix over gap floor - a pit, a current, an
             * unstable seam - and lands him on ground the room can hold.  It
             * starts at full reach and shortens until such a landing exists,
             * because authored rooms rarely leave a whole dash clear, and it
             * never crosses structure, an NPC or a solid prop on the way.
             */
            float reach;
            for (reach = LOK_ARCSTEP_REACH;
                 reach >= LOK_ARCSTEP_REACH * 0.25f && !affected;
                 reach -= LOK_TILE_SWEEP_STEP) {
                float destination_x = lok_clampf(
                    game->player_x + direction_x * reach,
                    LOK_PLAYER_MARGIN,
                    (float)LOK_ROOM_WIDTH - LOK_PLAYER_MARGIN);
                float destination_y = lok_clampf(
                    game->player_y + direction_y * reach,
                    LOK_PLAYER_MARGIN,
                    (float)LOK_ROOM_HEIGHT - LOK_PLAYER_MARGIN);
                if (!lok_player_position_clear(
                        game, destination_x, destination_y) ||
                    !lok_player_leap_path_clear(
                        game, game->player_x, game->player_y,
                        destination_x, destination_y))
                    continue;
                game->player_x = destination_x;
                game->player_y = destination_y;
                game->player_invulnerability_timer = 0.30f;
                affected = true;
            }
        }
        game->tool_cooldown = 0.58f;
        lok_game_notice(
            game, affected ? "ARCSTEP" : "NO LANDING");
        break;
    case LOK_TOOL_COUNT:
    default:
        return false;
    }
    if (!game->enemy_combat_active && lok_game_any_enemy_alive(game))
        game->enemy_combat_active = true;
    return true;
}

lok_attack_kind lok_game_try_attack(lok_game *game)
{
    lok_attack_kind attack;
    float direction_x;
    float direction_y;

    if (game == NULL || game->vitality <= 0 ||
        game->attack_cooldown > 0.0f) {
        return LOK_ATTACK_NONE;
    }

    attack = lok_combat_resolve_primary_attack(game);
    if (attack == LOK_ATTACK_NONE) {
        game->last_attack = LOK_ATTACK_NONE;
        return LOK_ATTACK_NONE;
    }
    lok_direction_vector(game->facing, &direction_x, &direction_y);
    game->attack_cooldown = LOK_ATTACK_COOLDOWN;
    game->movement_lock_timer = LOK_ATTACK_MOVEMENT_LOCK_SECONDS;
    game->last_attack = attack;
    if (attack == LOK_ATTACK_LASER) {
        game->rifle_charge -= 1;
        game->laser.x = game->player_x + direction_x * 22.0f;
        game->laser.y = game->player_y - 17.0f +
                        direction_y * 22.0f;
        game->laser.velocity_x = direction_x * LOK_LASER_SPEED;
        game->laser.velocity_y = direction_y * LOK_LASER_SPEED;
        game->laser.active = true;
        game->muzzle_flash_timer = LOK_MUZZLE_FLASH_DURATION;
        game->attack_animation_timer =
            LOK_RIFLE_FIRE_ANIMATION_SECONDS;
    } else if (attack == LOK_ATTACK_RIFLE_BUTT) {
        /*
         * Falling back to the butt because the charge is empty is not the
         * same as choosing it, and the player had no way to hear which.
         */
        if (game->beam_emitter_unlocked && game->rifle_charge <= 0)
            lok_game_queue_cue(game, LOK_AUDIO_DRY_SHOT);
        game->rifle_butt_timer = LOK_RIFLE_BUTT_DURATION;
        game->attack_animation_timer = LOK_RIFLE_BUTT_ANIMATION_SECONDS;
        lok_apply_rifle_butt_hits(game, direction_x, direction_y);
    }
    if (!game->enemy_combat_active &&
        lok_game_any_enemy_alive(game)) {
        game->enemy_combat_active = true;
        game->enemy_attack_cooldown = lok_difficulty_scale_cooldown(
            game->difficulty, LOK_ENEMY_INITIAL_COOLDOWN_SECONDS);
    }
    return attack;
}

static float lok_enemy_distance_squared(const lok_game *game, int enemy_index)
{
    float x;
    float y;
    float dx;
    float dy;
    if (!lok_game_enemy_alive(game, enemy_index) ||
        !lok_game_enemy_position(game, enemy_index, &x, &y))
        return INFINITY;
    dx = game->player_x - x;
    dy = game->player_y - y;
    return dx * dx + dy * dy;
}

static void lok_start_enemy_attack(lok_game *game)
{
    size_t offset;
    size_t start;
    int actor = -1;
    if (!lok_game_any_enemy_alive(game) || game->enemy_count == 0u) {
        game->enemy_combat_active = false;
        return;
    }
    start = (size_t)((game->simulation_tick / UINT64_C(60)) %
                     (uint64_t)game->enemy_count);
    for (offset = 0u; offset < game->enemy_count; ++offset) {
        size_t candidate = (start + offset) % game->enemy_count;
        if (game->enemies[candidate].alive) {
            actor = (int)candidate;
            break;
        }
    }
    if (actor < 0) return;
    if (!lok_game_enemy_is_ranged(game, actor) &&
        lok_enemy_distance_squared(game, actor) > 104.0f * 104.0f) {
        for (offset = 0u; offset < game->enemy_count; ++offset) {
            if (game->enemies[offset].alive &&
                game->enemies[offset].ranged) {
                actor = (int)offset;
                break;
            }
        }
    }
    game->enemy_attack_actor = actor;
    game->enemy_attack_timer = LOK_ENEMY_ATTACK_SECONDS;
    game->enemy_attack_target_x = game->player_x;
    game->enemy_attack_target_y = game->player_y - 17.0f;
    if (game->enemies[actor].boss) {
        lok_enemy *boss = &game->enemies[actor];
        uint64_t beat = game->simulation_tick / UINT64_C(45);
        switch (boss->boss_atlas_index) {
        case 0:
            boss->ranged = false;
            break;
        case 1:
            boss->ranged = true;
            game->enemy_attack_target_x +=
                (beat & UINT64_C(1)) != 0u ? 52.0f : -52.0f;
            break;
        case 2:
            boss->ranged = boss->boss_phase >= 3;
            break;
        case 3:
            boss->ranged = (beat & UINT64_C(1)) != 0u;
            break;
        case 4:
            boss->ranged = true;
            game->enemy_attack_target_y +=
                (beat & UINT64_C(1)) != 0u ? 46.0f : -46.0f;
            break;
        case 5:
            boss->ranged =
                (beat + (uint64_t)boss->boss_phase) % UINT64_C(3) != 0u;
            break;
        default:
            break;
        }
    }
    game->enemy_attack_landed = false;
    game->enemy_attack_hit = false;
}

static void lok_apply_enemy_attack(lok_game *game)
{
    float dx;
    float dy;
    bool hit;
    int damage;
    int armor = 0;
    if (game->enemy_attack_landed ||
        game->enemy_attack_actor < 0 ||
        (size_t)game->enemy_attack_actor >= game->enemy_count ||
        !lok_game_enemy_alive(game, game->enemy_attack_actor))
        return;
    game->enemy_attack_landed = true;
    if (lok_game_enemy_is_ranged(game, game->enemy_attack_actor)) {
        dx = game->player_x - game->enemy_attack_target_x;
        dy = (game->player_y - 17.0f) - game->enemy_attack_target_y;
        hit = fabsf(dx) <= 30.0f && fabsf(dy) <= 34.0f;
    } else {
        hit = lok_enemy_distance_squared(
                  game, game->enemy_attack_actor) <= 104.0f * 104.0f;
    }
    hit = hit && game->player_invulnerability_timer <= 0.0f;
    game->enemy_attack_hit = hit;
    if (!hit || game->vitality <= 0) return;
    damage = game->enemies[game->enemy_attack_actor].boss ?
             game->enemies[game->enemy_attack_actor].boss_phase : 1;
    if ((game->world_flags &
         (uint64_t)LOK_WORLD_FLAG_EMBERGUARD_1) != 0u)
        armor += 1;
    if ((game->world_flags &
         (uint64_t)LOK_WORLD_FLAG_EMBERGUARD_2) != 0u)
        armor += 1;
    if (damage > 1 && armor > 0) {
        damage -= armor;
        if (damage < 1) damage = 1;
        lok_game_notice(game, "EMBERGUARD ABSORBED THE SIGNAL");
    }
    damage = lok_difficulty_scale_damage(
        game->difficulty, damage,
        game->enemies[game->enemy_attack_actor].boss);
    game->vitality -= damage;
    game->hurt_animation_timer = LOK_HURT_ANIMATION_SECONDS;
    game->player_invulnerability_timer =
        LOK_PLAYER_INVULNERABILITY_SECONDS;
    game->movement_lock_timer = LOK_HURT_ANIMATION_SECONDS;
    game->camera_shake_timer = LOK_CAMERA_SHAKE_SECONDS;
    {
        const lok_enemy *enemy =
            &game->enemies[game->enemy_attack_actor];
        float knockback_x = game->player_x - enemy->x;
        float knockback_y = game->player_y - enemy->y;
        float length = sqrtf(
            knockback_x * knockback_x + knockback_y * knockback_y);
        if (length < 0.001f) {
            lok_direction_vector(game->facing, &knockback_x, &knockback_y);
            knockback_x = -knockback_x;
            knockback_y = -knockback_y;
            length = 1.0f;
        }
        game->player_knockback_x =
            knockback_x / length * LOK_PLAYER_KNOCKBACK_SPEED;
        game->player_knockback_y =
            knockback_y / length * LOK_PLAYER_KNOCKBACK_SPEED;
    }
    if (game->vitality <= 0) {
        game->vitality = 0;
        game->player_moving = false;
        game->knockout_timer = LOK_KNOCKOUT_RECOVERY_SECONDS;
        game->knockout_spark_loss =
            lok_difficulty_knockout_spark_loss(game->difficulty,
                                               game->sparks);
        game->sparks -= game->knockout_spark_loss;
    }
}

static void lok_update_enemy_attacks(lok_game *game, float seconds)
{
    if (!game->enemy_combat_active || game->vitality <= 0 ||
        !lok_game_any_enemy_alive(game))
        return;
    if (game->enemy_attack_actor >= 0) {
        game->enemy_attack_timer =
            lok_timer_advance(game->enemy_attack_timer, seconds);
        if (!game->enemy_attack_landed &&
            game->enemy_attack_timer <= LOK_ENEMY_ATTACK_IMPACT_SECONDS)
            lok_apply_enemy_attack(game);
        if (game->enemy_attack_timer <= 0.0f) {
            int phase = 1;
            if (game->enemy_attack_actor >= 0 &&
                (size_t)game->enemy_attack_actor < game->enemy_count)
                phase =
                    game->enemies[game->enemy_attack_actor].boss_phase;
            lok_clear_enemy_attack(game);
            game->enemy_attack_cooldown =
                lok_difficulty_scale_cooldown(
                    game->difficulty,
                    LOK_ENEMY_RECOVERY_SECONDS -
                    (float)(phase - 1) * 0.18f);
        }
        return;
    }
    game->enemy_attack_cooldown =
        lok_timer_advance(game->enemy_attack_cooldown, seconds);
    if (game->enemy_attack_cooldown <= 0.0f)
        lok_start_enemy_attack(game);
}

static void lok_recover_from_knockout(lok_game *game)
{
    size_t room_index = game->current_room;
    game->vitality = game->maximum_vitality;
    game->rifle_charge = game->maximum_rifle_charge;
    game->hurt_animation_timer = 0.0f;
    game->player_invulnerability_timer = 0.0f;
    game->movement_lock_timer = 0.0f;
    game->hit_stop_timer = 0.0f;
    game->camera_shake_timer = 0.0f;
    game->player_knockback_x = 0.0f;
    game->player_knockback_y = 0.0f;
    game->knockout_timer = 0.0f;
    game->enemy_combat_active = false;
    game->enemy_attack_cooldown = LOK_ENEMY_INITIAL_COOLDOWN_SECONDS;
    lok_clear_enemy_attack(game);
    (void)lok_game_enter_room(
        game, room_index,
        (float)LOK_ROOM_WIDTH * 0.5f,
        (float)LOK_ROOM_HEIGHT * 0.55f);
    game->enemy_awareness_delay = LOK_ENEMY_RECOVERY_GRACE_SECONDS;
}

static bool lok_try_enemy_step(lok_game *game, size_t enemy_index,
                               float step_x, float step_y)
{
    lok_enemy *enemy = &game->enemies[enemy_index];
    float proposed_x = enemy->x + step_x;
    float proposed_y = enemy->y + step_y;
    if (lok_enemy_position_clear(
            game, enemy_index, proposed_x, proposed_y)) {
        enemy->x = proposed_x;
        enemy->y = proposed_y;
        return true;
    }
    proposed_x = enemy->x + step_x * 0.5f;
    proposed_y = enemy->y + step_y * 0.5f;
    if (lok_enemy_position_clear(
            game, enemy_index, proposed_x, proposed_y)) {
        enemy->x = proposed_x;
        enemy->y = proposed_y;
        return true;
    }
    return false;
}

float lok_difficulty_scale_speed(lok_difficulty difficulty, float speed)
{
    switch (difficulty) {
    case LOK_DIFFICULTY_STORY: return speed * 0.8f;
    case LOK_DIFFICULTY_HARD: return speed * 1.2f;
    case LOK_DIFFICULTY_NORMAL:
    default: return speed;
    }
}

/*
 * Before the overhaul enemies stood where the room put them and only fought
 * back once struck, so any encounter could be walked past. Now an encounter
 * wakes when Kilix comes close, melee enemies close the gap, and ranged ones
 * hold a firing band and drift sideways. Guardians keep their arenas.
 * Nobody moves while winding up an attack, so every attack stays readable.
 */
static void lok_enemy_pursue(lok_game *game, size_t index, float seconds)
{
    lok_enemy *enemy = &game->enemies[index];
    float dx = game->player_x - enemy->x;
    float dy = game->player_y - enemy->y;
    float distance = sqrtf(dx * dx + dy * dy);
    float speed;
    float move_x = 0.0f;
    float move_y = 0.0f;
    bool ranged = lok_game_enemy_is_ranged(game, (int)index);
    if (enemy->boss || enemy->hurt_timer > 0.0f ||
        fabsf(enemy->knockback_x) + fabsf(enemy->knockback_y) > 4.0f ||
        distance < 0.001f)
        return;
    if (game->enemy_attack_actor == (int)index &&
        game->enemy_attack_timer > 0.0f)
        return;
    dx /= distance;
    dy /= distance;
    if (ranged) {
        speed = LOK_ENEMY_RANGED_SPEED;
        if (distance < LOK_ENEMY_RANGED_NEAR) {
            move_x = -dx;
            move_y = -dy;
        } else if (distance > LOK_ENEMY_RANGED_FAR) {
            move_x = dx;
            move_y = dy;
        } else {
            /* Strafe: each enemy picks a side from its key and flips it
               every few seconds, so pairs do not move in lockstep. */
            uint64_t beat = (game->simulation_tick / UINT64_C(150)) +
                            enemy->stable_key;
            float side = (beat & UINT64_C(1)) != 0u ? 1.0f : -1.0f;
            move_x = -dy * side * 0.6f;
            move_y = dx * side * 0.6f;
        }
    } else {
        speed = LOK_ENEMY_MELEE_SPEED;
        if (distance <= LOK_ENEMY_MELEE_REACH) return;
        move_x = dx;
        move_y = dy;
    }
    speed = lok_difficulty_scale_speed(game->difficulty, speed) * seconds;
    move_x *= speed;
    move_y *= speed;
    /* Axis by axis, so an enemy slides along a wall instead of sticking. */
    if (move_x != 0.0f) (void)lok_try_enemy_step(game, index, move_x, 0.0f);
    if (move_y != 0.0f) (void)lok_try_enemy_step(game, index, 0.0f, move_y);
    enemy->x = lok_clampf(enemy->x, 24.0f, (float)LOK_ROOM_WIDTH - 24.0f);
    enemy->y = lok_clampf(enemy->y, 40.0f, (float)LOK_ROOM_HEIGHT - 12.0f);
}

static void lok_update_enemy_awareness(lok_game *game, float seconds)
{
    size_t index;
    if (game->enemy_awareness_delay > 0.0f) {
        game->enemy_awareness_delay =
            lok_timer_advance(game->enemy_awareness_delay, seconds);
        return;
    }
    if (game->enemy_combat_active || game->vitality <= 0) return;
    for (index = 0u; index < game->enemy_count; ++index) {
        const lok_enemy *enemy = &game->enemies[index];
        float dx;
        float dy;
        float radius = enemy->boss ? LOK_ENEMY_BOSS_AWARENESS_RADIUS :
                                     LOK_ENEMY_AWARENESS_RADIUS;
        if (!enemy->alive) continue;
        dx = game->player_x - enemy->x;
        dy = game->player_y - enemy->y;
        if (dx * dx + dy * dy <= radius * radius) {
            game->enemy_combat_active = true;
            game->enemy_attack_cooldown = lok_difficulty_scale_cooldown(
                game->difficulty, LOK_ENEMY_INITIAL_COOLDOWN_SECONDS);
            return;
        }
    }
}

static void lok_update_enemy_motion(lok_game *game, float seconds)
{
    size_t index;
    float decay = lok_clampf(1.0f - seconds * 9.0f, 0.0f, 1.0f);
    lok_update_enemy_awareness(game, seconds);
    for (index = 0u; index < game->enemy_count; ++index) {
        lok_enemy *enemy = &game->enemies[index];
        float step_x;
        float step_y;
        bool knocked;
        enemy->hurt_timer =
            lok_timer_advance(enemy->hurt_timer, seconds);
        enemy->invulnerability_timer =
            lok_timer_advance(enemy->invulnerability_timer, seconds);
        if (!enemy->alive) continue;
        knocked = enemy->knockback_x != 0.0f || enemy->knockback_y != 0.0f;
        step_x = enemy->knockback_x * seconds;
        step_y = enemy->knockback_y * seconds;
        if (step_x != 0.0f &&
            !lok_try_enemy_step(game, index, step_x, 0.0f))
            enemy->knockback_x = 0.0f;
        else
            enemy->knockback_x *= decay;
        if (step_y != 0.0f &&
            !lok_try_enemy_step(game, index, 0.0f, step_y))
            enemy->knockback_y = 0.0f;
        else
            enemy->knockback_y *= decay;
        if (!knocked && game->enemy_combat_active && game->vitality > 0 &&
            game->knockout_timer <= 0.0f)
            lok_enemy_pursue(game, index, seconds);
    }
}

static void lok_update_laser(lok_game *game, float seconds)
{
    size_t index;
    if (!game->laser.active) return;
    game->laser.x += game->laser.velocity_x * seconds;
    game->laser.y += game->laser.velocity_y * seconds;
    if (!lok_room_point_open(game, game->laser.x, game->laser.y)) {
        game->laser.active = false;
        lok_game_queue_cue(game, LOK_AUDIO_LASER_IMPACT_STONE);
        return;
    }
    for (index = 0u; index < game->enemy_count; ++index) {
        lok_enemy *enemy = &game->enemies[index];
        float dx;
        float dy;
        float speed;
        if (!enemy->alive) continue;
        dx = game->laser.x - enemy->x;
        dy = game->laser.y - (enemy->y - 20.0f);
        if (dx * dx + dy * dy >
            LOK_LASER_HIT_RADIUS * LOK_LASER_HIT_RADIUS)
            continue;
        speed = sqrtf(
            game->laser.velocity_x * game->laser.velocity_x +
            game->laser.velocity_y * game->laser.velocity_y);
        if (speed < 0.001f) speed = 1.0f;
        lok_enemy_take_hit(
            game, index, game->laser.velocity_x / speed,
            game->laser.velocity_y / speed,
            lok_rifle_damage(game));
        game->laser.active = false;
        lok_game_queue_cue(game, LOK_AUDIO_LASER_IMPACT_ENEMY);
        return;
    }
}

/*
 * The sound a pickup makes. This was decided in the main loop from whichever
 * world flags had changed, so everything that was not the beam emitter or a
 * circuit key shared one generic tool chime - a sigil, a beacon core and a
 * capacitor shard were indistinguishable. The kind is known right here.
 */
static lok_audio_cue lok_pickup_cue(lok_world_pickup_kind kind)
{
    switch (kind) {
    case LOK_PICKUP_HEALTH:
        return LOK_AUDIO_PICKUP_VITALITY;
    case LOK_PICKUP_CHARGE:
        return LOK_AUDIO_PICKUP_CHARGE;
    case LOK_PICKUP_SPARKS:
        return LOK_AUDIO_PICKUP_SPARK;
    case LOK_PICKUP_CIRCUIT_KEY:
        return LOK_AUDIO_PICKUP_KEY;
    case LOK_PICKUP_BEAM_EMITTER:
        return LOK_AUDIO_EMITTER;
    case LOK_PICKUP_LEAF_SIGIL:
    case LOK_PICKUP_WAVE_SIGIL:
    case LOK_PICKUP_PEAK_SIGIL:
        return LOK_AUDIO_PICKUP_RELAY_SIGIL;
    case LOK_PICKUP_RAIL_CORE:
    case LOK_PICKUP_CROWN_CORE:
        return LOK_AUDIO_PICKUP_BEACON_CORE;
    case LOK_PICKUP_HEARTH_CORE:
        return LOK_AUDIO_PICKUP_HEARTH_CORE;
    case LOK_PICKUP_CORE_FRAGMENT:
        return LOK_AUDIO_PICKUP_CORE_FRAGMENT;
    case LOK_PICKUP_CAPACITOR_SHARD:
        return LOK_AUDIO_PICKUP_CAPACITOR_SHARD;
    case LOK_PICKUP_SITE_SCHEMATIC:
        return LOK_AUDIO_PICKUP_SITE_SCHEMATIC;
    case LOK_PICKUP_PULSE_LOCATOR:
        return LOK_AUDIO_PICKUP_PULSE_LOCATOR;
    default:
        /* Tools and the remaining upgrades. */
        return LOK_AUDIO_PICKUP_TOOL;
    }
}

static const char *lok_pickup_notice(lok_world_pickup_kind kind)
{
    switch (kind) {
    case LOK_PICKUP_SALVAGED_RIFLE:
        return "SALVAGED RIFLE RECOVERED";
    case LOK_PICKUP_HEALTH:
        return "VITALITY RESTORED";
    case LOK_PICKUP_CHARGE:
        return "RIFLE CHARGE +2";
    case LOK_PICKUP_SPARKS:
        return "SPARKS +10";
    case LOK_PICKUP_ECHO_SCANNER:
        return "ECHO SCANNER ACQUIRED";
    case LOK_PICKUP_CIRCUIT_KEY:
        return "CIRCUIT KEY ACQUIRED";
    case LOK_PICKUP_BEAM_EMITTER:
        return "BEAM EMITTER INSTALLED";
    case LOK_PICKUP_CINDER_CHARGES:
        return "CINDER CHARGES ACQUIRED";
    case LOK_PICKUP_FORGE_PAWS:
        return "FORGE PAWS ACQUIRED";
    case LOK_PICKUP_MAGLINE:
        return "MAGLINE ACQUIRED";
    case LOK_PICKUP_HEARTH_PRISM:
        return "HEARTH PRISM ACQUIRED";
    case LOK_PICKUP_ARCSTEP_SOLES:
        return "ARCSTEP SOLES ACQUIRED";
    case LOK_PICKUP_ECHO_STABILIZER:
        return "ECHO STABILIZER INSTALLED";
    case LOK_PICKUP_CURRENT_PROOF:
        return "CURRENTPROOF FURWEAVE";
    case LOK_PICKUP_PHASE_DIAL:
        return "PHASE DIAL ACQUIRED";
    case LOK_PICKUP_TUNER_WHISTLE:
        return "TUNER WHISTLE ACQUIRED";
    case LOK_PICKUP_LEAF_SIGIL:
        return "LEAF RELAY SIGIL";
    case LOK_PICKUP_WAVE_SIGIL:
        return "WAVE RELAY SIGIL";
    case LOK_PICKUP_PEAK_SIGIL:
        return "PEAK RELAY SIGIL";
    case LOK_PICKUP_RAIL_CORE:
        return "LOWER BEACON CORE";
    case LOK_PICKUP_CROWN_CORE:
        return "UPPER BEACON CORE";
    case LOK_PICKUP_HEARTH_CORE:
        return "COMMON HEARTH RESTORED";
    case LOK_PICKUP_CORE_FRAGMENT:
        return "HEARTH CORE FRAGMENT";
    case LOK_PICKUP_CAPACITOR_SHARD:
        return "CAPACITOR CAPACITY +2";
    case LOK_PICKUP_FOCUSING_COIL:
        return "RIFLE FOCUSING COIL";
    case LOK_PICKUP_EMBERGUARD_PLATE:
        return "EMBERGUARD PLATE";
    case LOK_PICKUP_SITE_SCHEMATIC:
        return "LAIR SCHEMATIC RECORDED";
    case LOK_PICKUP_PULSE_LOCATOR:
        return "BOSS PULSE LOCATED";
    default:
        return "ITEM ACQUIRED";
    }
}

static lok_tool lok_pickup_tool(lok_world_pickup_kind kind)
{
    switch (kind) {
    case LOK_PICKUP_ECHO_SCANNER:
        return LOK_TOOL_ECHO_SCANNER;
    case LOK_PICKUP_CINDER_CHARGES:
        return LOK_TOOL_CINDER_CHARGES;
    case LOK_PICKUP_FORGE_PAWS:
        return LOK_TOOL_FORGE_PAWS;
    case LOK_PICKUP_MAGLINE:
        return LOK_TOOL_MAGLINE;
    case LOK_PICKUP_HEARTH_PRISM:
        return LOK_TOOL_HEARTH_PRISM;
    case LOK_PICKUP_ARCSTEP_SOLES:
        return LOK_TOOL_ARCSTEP_SOLES;
    default:
        return LOK_TOOL_COUNT;
    }
}

static void lok_collect_pickup(lok_game *game,
                               const lok_world_pickup *pickup)
{
    const lok_world_room *room =
        lok_world_room_at(game->current_room);
    lok_tool tool;
    uint64_t flag;
    if (pickup == NULL ||
        pickup->state_index >= LOK_MAX_WORLD_PICKUPS ||
        lok_game_pickup_collected(game, pickup->state_index))
        return;
    lok_state_bit_set(
        game->collected_pickups,
        LOK_MAX_WORLD_PICKUPS, pickup->state_index);
    flag = lok_world_pickup_flag(pickup->kind);
    game->world_flags |= flag;
    switch (pickup->kind) {
    case LOK_PICKUP_HEALTH:
        if (game->vitality < game->maximum_vitality)
            game->vitality += 1;
        break;
    case LOK_PICKUP_CHARGE:
        game->rifle_charge += 2;
        if (game->rifle_charge > game->maximum_rifle_charge)
            game->rifle_charge = game->maximum_rifle_charge;
        break;
    case LOK_PICKUP_SPARKS:
        game->sparks += 10;
        break;
    case LOK_PICKUP_CIRCUIT_KEY:
        game->circuit_keys += 1;
        if (room != NULL && room->site_index >= 0 &&
            room->site_index < LOK_LAIR_SITE_COUNT &&
            game->lair_keys[room->site_index] < UINT8_MAX)
            game->lair_keys[room->site_index] += 1u;
        break;
    case LOK_PICKUP_BEAM_EMITTER:
        game->beam_emitter_unlocked = true;
        break;
    case LOK_PICKUP_CAPACITOR_SHARD:
        game->maximum_rifle_charge += 2;
        game->rifle_charge = game->maximum_rifle_charge;
        break;
    case LOK_PICKUP_CORE_FRAGMENT:
        game->maximum_vitality += 1;
        game->vitality = game->maximum_vitality;
        break;
    case LOK_PICKUP_FOCUSING_COIL:
        if ((game->world_flags &
             (uint64_t)LOK_WORLD_FLAG_FOCUSING_COIL_1) == 0u)
            game->world_flags |=
                (uint64_t)LOK_WORLD_FLAG_FOCUSING_COIL_1;
        else
            game->world_flags |=
                (uint64_t)LOK_WORLD_FLAG_FOCUSING_COIL_2;
        game->maximum_rifle_charge += 2;
        game->rifle_charge = game->maximum_rifle_charge;
        break;
    case LOK_PICKUP_EMBERGUARD_PLATE:
        if ((game->world_flags &
             (uint64_t)LOK_WORLD_FLAG_EMBERGUARD_1) == 0u)
            game->world_flags |=
                (uint64_t)LOK_WORLD_FLAG_EMBERGUARD_1;
        else
            game->world_flags |=
                (uint64_t)LOK_WORLD_FLAG_EMBERGUARD_2;
        game->maximum_vitality += 2;
        game->vitality = game->maximum_vitality;
        break;
    case LOK_PICKUP_SITE_SCHEMATIC:
        if (room != NULL && room->site_index >= 0)
            game->site_schematics |=
                (uint8_t)(UINT8_C(1) << room->site_index);
        break;
    case LOK_PICKUP_PULSE_LOCATOR:
        if (room != NULL && room->site_index >= 0)
            game->pulse_locators |=
                (uint8_t)(UINT8_C(1) << room->site_index);
        break;
    case LOK_PICKUP_SALVAGED_RIFLE:
    case LOK_PICKUP_ECHO_SCANNER:
    case LOK_PICKUP_CINDER_CHARGES:
    case LOK_PICKUP_FORGE_PAWS:
    case LOK_PICKUP_MAGLINE:
    case LOK_PICKUP_HEARTH_PRISM:
    case LOK_PICKUP_ARCSTEP_SOLES:
    case LOK_PICKUP_ECHO_STABILIZER:
    case LOK_PICKUP_CURRENT_PROOF:
    case LOK_PICKUP_PHASE_DIAL:
    case LOK_PICKUP_TUNER_WHISTLE:
    case LOK_PICKUP_LEAF_SIGIL:
    case LOK_PICKUP_WAVE_SIGIL:
    case LOK_PICKUP_PEAK_SIGIL:
    case LOK_PICKUP_RAIL_CORE:
    case LOK_PICKUP_CROWN_CORE:
    case LOK_PICKUP_HEARTH_CORE:
    default:
        break;
    }
    tool = lok_pickup_tool(pickup->kind);
    if (tool != LOK_TOOL_COUNT)
        game->selected_tool = tool;
    if (pickup->kind != LOK_PICKUP_HEALTH &&
        pickup->kind != LOK_PICKUP_CHARGE &&
        pickup->kind != LOK_PICKUP_SPARKS) {
        game->item_raise_timer = LOK_ITEM_RAISE_SECONDS;
        game->item_raise_kind = pickup->kind;
        game->movement_lock_timer = LOK_ITEM_RAISE_SECONDS;
    }
    lok_game_queue_cue(game, lok_pickup_cue(pickup->kind));
    lok_game_notice(game, lok_pickup_notice(pickup->kind));
}

static void lok_update_pickups(lok_game *game)
{
    const lok_world_room *room =
        lok_world_room_at(game->current_room);
    size_t pickup_index;
    if (room == NULL) return;
    for (pickup_index = 0u;
         pickup_index < room->pickup_count; ++pickup_index) {
        const lok_world_pickup *pickup =
            &room->pickups[pickup_index];
        float dx;
        float dy;
        if (lok_game_pickup_collected(
                game, pickup->state_index))
            continue;
        dx = game->player_x - pickup->x;
        dy = (game->player_y - 16.0f) - pickup->y;
        if (dx * dx + dy * dy <= 30.0f * 30.0f)
            lok_collect_pickup(game, pickup);
    }
}

static void lok_begin_dialogue(lok_game *game, const char *speaker,
                               const char *text, int portrait)
{
    game->dialogue_active = true;
    game->shop_active = false;
    game->dialogue_portrait = portrait;
    (void)snprintf(game->dialogue_speaker,
                   sizeof game->dialogue_speaker, "%s", speaker);
    (void)snprintf(game->dialogue_text,
                   sizeof game->dialogue_text, "%s", text);
}

static void lok_begin_npc_interaction(
    lok_game *game, const lok_world_npc_spawn *npc)
{
    if (strncmp(npc->id, "purl", 4u) == 0) {
        game->shop_active = true;
        game->dialogue_active = false;
        game->shop_selection = 0;
        (void)snprintf(
            game->shop_message, sizeof game->shop_message,
            "Browse at walking speed. The shelves are nervous.");
    } else if (strcmp(npc->id, "brann-emberhand") == 0) {
        if ((game->world_flags &
             (uint64_t)LOK_WORLD_FLAG_BEAM_EMITTER) != 0u) {
            lok_begin_dialogue(
                game, "BRANN",
                "Beam is stable. Full flame fires it; hurt flame keeps the "
                "rifle safe and swings the stock.",
                2);
        } else {
            lok_begin_dialogue(
                game, "BRANN",
                "Rifle's emitter is cooked through. Bring me a sound module "
                "and swing from the hips until then.",
                2);
        }
    } else if (strcmp(npc->id, "tavi-reed") == 0) {
        lok_begin_dialogue(
            game, "TAVI",
            "I'm Tavi. Courier. The road moved after I crossed it, so today "
            "I also qualify as lost.",
            4);
    } else if (strncmp(npc->id, "aster", 5u) == 0) {
        const uint64_t sigils =
            (uint64_t)LOK_WORLD_FLAG_LEAF_SIGIL |
            (uint64_t)LOK_WORLD_FLAG_WAVE_SIGIL |
            (uint64_t)LOK_WORLD_FLAG_PEAK_SIGIL;
        const uint64_t cores =
            (uint64_t)LOK_WORLD_FLAG_RAIL_CORE |
            (uint64_t)LOK_WORLD_FLAG_CROWN_CORE;
        if ((game->world_flags &
             (uint64_t)LOK_WORLD_FLAG_COMMON_HEARTH_LIT) != 0u) {
            lok_begin_dialogue(
                game, "ASTER",
                "The Common Hearth carries every answer without making "
                "them match. You can call Hearthmarket here now.",
                3);
        } else if ((game->world_flags & cores) == cores) {
            lok_begin_dialogue(
                game, "ASTER",
                "Both Cores agree on one coordinate beneath us. Echo shows "
                "a door. When you are ready, we carry this together.",
                3);
        } else if ((game->world_flags &
                    (uint64_t)LOK_WORLD_FLAG_PHASE_DIAL) != 0u) {
            lok_begin_dialogue(
                game, "ASTER",
                "Venn is home. Cinderrail holds the lower Core; Frostline "
                "holds the upper alignment. We need both.",
                3);
        } else if ((game->world_flags & sigils) == sigils) {
            lok_begin_dialogue(
                game, "ASTER",
                "Leaf, Wave, and Peak are live. The road beneath the road "
                "is opening at Parallax Station.",
                3);
        } else if ((game->world_flags &
                    (uint64_t)LOK_WORLD_FLAG_BEAM_EMITTER) != 0u) {
            lok_begin_dialogue(
                game, "ASTER",
                "Restore Leaf in Sootbloom, Wave in Copperwash, and Peak "
                "in Glasswind. The beacon can carry all three.",
                3);
        } else if ((game->world_flags &
                    (uint64_t)LOK_WORLD_FLAG_COLD_SPARK_CLEARED) != 0u) {
            lok_begin_dialogue(
                game, "ASTER",
                "Cold Spark is quiet. Bring the recovered module to Brann "
                "and we can follow the signal beyond Embercross.",
                3);
        } else {
            lok_begin_dialogue(
                game, "ASTER",
                "Dr. Venn vanished at Cold Spark Hollow. Follow their last "
                "route north and find the source of the signal.",
                3);
        }
    } else if (strcmp(npc->id, "vexa-flint") == 0) {
        lok_begin_dialogue(
            game, "VEXA",
            "The Ember Range is ready when your beam is. A wall is not proof "
            "of aim.",
            8);
    } else if (strncmp(npc->id, "mallow", 6u) == 0) {
        lok_begin_dialogue(
            game, "MALLOW",
            (game->world_flags & LOK_WORLD_FLAG_LEAF_SIGIL) != 0u ?
            "Leaf does not mean stay green. It means know when to grow "
            "another way." :
            "Step on the amber roots. The clear ones have forgotten how "
            "to change. Find our Cinder Charges in the foundry.",
            5);
    } else if (strncmp(npc->id, "nema", 4u) == 0) {
        lok_begin_dialogue(
            game, "NEMA",
            (game->world_flags & LOK_WORLD_FLAG_WAVE_SIGIL) != 0u ?
            "Wave means answer what the water is doing now, not what it "
            "did when somebody wrote the manual." :
            "The Leviathan has the turbine in a full-body argument. The "
            "Pumpworks Magline can reach its release vanes.",
            7);
    } else if (strncmp(npc->id, "saffi", 5u) == 0) {
        lok_begin_dialogue(
            game, "SAFFI",
            "The signal keeps solving my circuit board with one straight "
            "line. Very efficient. Also on fire.",
            9);
    } else if (strstr(npc->id, "orris") != NULL) {
        lok_begin_dialogue(
            game, "PROFESSOR ORRIS",
            (game->world_flags & LOK_WORLD_FLAG_PEAK_SIGIL) != 0u ?
            "Peak means a place to look from, not a place to remain." :
            "The Colossus equalized every counterweight. Forge Paws can "
            "persuade large objects to reconsider.",
            10);
    } else if (strncmp(npc->id, "pepper", 6u) == 0) {
        lok_begin_dialogue(
            game, "PEPPER",
            (game->world_flags & LOK_WORLD_FLAG_RAIL_CORE) != 0u ?
            "Hear that terrible harmony? Everybody is choosing a note "
            "again. Supper may require two temperatures." :
            "The Choir Kiln ate every other fire. Recover the Hearth Prism "
            "and bring the six voices back.",
            2);
    } else if (strcmp(npc->id, "conductor-rook") == 0) {
        lok_begin_dialogue(
            game, "CONDUCTOR ROOK",
            "Outer rail service is provisional, punctual, and no longer "
            "classified as a real emergency.",
            8);
    } else if (strncmp(npc->id, "warden-sura", 11u) == 0 ||
               strncmp(npc->id, "sura-", 5u) == 0) {
        lok_begin_dialogue(
            game, "WARDEN SURA",
            (game->world_flags & LOK_WORLD_FLAG_CROWN_CORE) != 0u ?
            "The sky is moving. The new road changes while you watch." :
            "Keep your flame below the blue line. Recover the Arcstep "
            "Soles and choose each landing before the first step.",
            4);
    } else if (strncmp(npc->id, "venn", 4u) == 0) {
        lok_begin_dialogue(
            game, "DR. VENN",
            (game->world_flags &
             (uint64_t)LOK_WORLD_FLAG_SOVEREIGN_DEFEATED) != 0u ?
            "The custodian waited instead of deciding. That is a small "
            "behavior and a very large repair." :
            "I opened an emergency model. The Sovereign decided the "
            "emergency was change itself. Dead things are very reliable.",
            6);
    } else if (strncmp(npc->id, "toma", 4u) == 0) {
        lok_begin_dialogue(
            game, "TOMA",
            "I marked the road where it used to be. If it has moved, "
            "please take notes.",
            6);
    } else {
        lok_begin_dialogue(
            game, "RESIDENT",
            "Blue flame, no heat. Pretty enough to make you angry.",
            0);
    }
}

static lok_minigame_kind lok_minigame_from_name(const char *name)
{
    if (name == NULL) return LOK_MINIGAME_NONE;
    if (strcmp(name, "ember-range") == 0)
        return LOK_MINIGAME_EMBER_RANGE;
    if (strcmp(name, "circuit-weave") == 0)
        return LOK_MINIGAME_CIRCUIT_WEAVE;
    if (strcmp(name, "relay-run") == 0)
        return LOK_MINIGAME_RELAY_RUN;
    return LOK_MINIGAME_NONE;
}

static float lok_minigame_duration(lok_minigame_kind kind)
{
    switch (kind) {
    case LOK_MINIGAME_EMBER_RANGE:
        return 50.0f;
    case LOK_MINIGAME_CIRCUIT_WEAVE:
        return 45.0f;
    case LOK_MINIGAME_RELAY_RUN:
        return 75.0f;
    case LOK_MINIGAME_NONE:
    case LOK_MINIGAME_COUNT:
    default:
        return 0.0f;
    }
}

static void lok_minigame_reset_round(lok_game *game)
{
    game->minigame_score = 0;
    game->minigame_cursor = 0;
    game->minigame_target = 1;
    game->minigame_steps = 0;
    game->minigame_timer =
        lok_minigame_duration(game->minigame_kind);
    game->minigame_practice = false;
    game->minigame_result_medal = false;
}

static void lok_minigame_finish(lok_game *game, bool cancelled)
{
    uint64_t medal = LOK_WORLD_FLAG_NONE;
    int threshold = 0;
    size_t record_index;
    if (game->minigame_kind <= LOK_MINIGAME_NONE ||
        game->minigame_kind >= LOK_MINIGAME_COUNT)
        return;
    record_index = (size_t)game->minigame_kind - 1u;
    switch (game->minigame_kind) {
    case LOK_MINIGAME_EMBER_RANGE:
        medal = LOK_WORLD_FLAG_RANGE_MEDAL;
        threshold = 5;
        break;
    case LOK_MINIGAME_CIRCUIT_WEAVE:
        medal = LOK_WORLD_FLAG_CIRCUIT_MEDAL;
        threshold = 5;
        break;
    case LOK_MINIGAME_RELAY_RUN:
        medal = LOK_WORLD_FLAG_RELAY_MEDAL;
        threshold = 10;
        break;
    case LOK_MINIGAME_NONE:
    case LOK_MINIGAME_COUNT:
    default:
        break;
    }
    game->minigame_result_medal = false;
    if (game->minigame_practice) {
        lok_game_notice(
            game, cancelled ? "PRACTICE ENDED" :
            "PRACTICE COMPLETE - NO REWARD");
    } else if (!cancelled && game->minigame_score >= threshold) {
        if ((uint32_t)game->minigame_score >
            game->minigame_records[record_index])
            game->minigame_records[record_index] =
                (uint32_t)game->minigame_score;
        if ((game->world_flags & medal) == 0u)
            game->sparks += 20;
        game->world_flags |= medal;
        game->minigame_result_medal = true;
        lok_game_notice(game, "MEDAL EARNED - 20 SPARKS");
    } else {
        if (!cancelled &&
            (uint32_t)game->minigame_score >
            game->minigame_records[record_index])
            game->minigame_records[record_index] =
                (uint32_t)game->minigame_score;
        lok_game_notice(
            game, cancelled ? "MINIGAME ENDED" : "TRY AGAIN FOR A MEDAL");
    }
    game->minigame_timer = 0.0f;
    game->minigame_phase = LOK_MINIGAME_PHASE_RESULT;
}

static void lok_minigame_start(lok_game *game,
                               lok_minigame_kind kind)
{
    game->minigame_kind = kind;
    game->minigame_phase = LOK_MINIGAME_PHASE_ENTER;
    lok_minigame_reset_round(game);
    game->dialogue_active = false;
    game->shop_active = false;
    lok_game_notice(game, "MINIGAME START");
}

static bool lok_update_minigame(lok_game *game,
                                const lok_input *input,
                                float seconds)
{
    bool acted;
    if (game->minigame_kind == LOK_MINIGAME_NONE)
        return false;
    if (game->minigame_phase == LOK_MINIGAME_PHASE_ENTER) {
        game->minigame_phase = LOK_MINIGAME_PHASE_BRIEFING;
        return true;
    }
    if (game->minigame_phase == LOK_MINIGAME_PHASE_BRIEFING) {
        if (input->cinematic_cancel_pressed)
            game->minigame_phase = LOK_MINIGAME_PHASE_EXIT;
        else if (input->attack_pressed || input->interact_pressed)
            game->minigame_phase = LOK_MINIGAME_PHASE_PLAY;
        return true;
    }
    if (game->minigame_phase == LOK_MINIGAME_PHASE_RESULT) {
        if (input->cinematic_cancel_pressed)
            game->minigame_phase = LOK_MINIGAME_PHASE_EXIT;
        else if (input->attack_pressed || input->interact_pressed)
            game->minigame_phase = LOK_MINIGAME_PHASE_RETRY;
        return true;
    }
    if (game->minigame_phase == LOK_MINIGAME_PHASE_RETRY) {
        lok_minigame_reset_round(game);
        game->minigame_phase = LOK_MINIGAME_PHASE_PLAY;
        return true;
    }
    if (game->minigame_phase == LOK_MINIGAME_PHASE_EXIT) {
        game->minigame_kind = LOK_MINIGAME_NONE;
        game->minigame_phase = LOK_MINIGAME_PHASE_NONE;
        game->minigame_timer = 0.0f;
        game->minigame_practice = false;
        game->minigame_result_medal = false;
        return true;
    }
    if (game->minigame_phase != LOK_MINIGAME_PHASE_PLAY) {
        lok_minigame_finish(game, true);
        return true;
    }
    if (input->cinematic_cancel_pressed) {
        lok_minigame_finish(game, true);
        return true;
    }
    if (input->inventory_pressed && !game->minigame_practice) {
        game->minigame_practice = true;
        lok_game_notice(game, "UNTIMED PRACTICE - REWARDS DISABLED");
    }
    if (!game->minigame_practice)
        game->minigame_timer =
            lok_timer_advance(game->minigame_timer, seconds);
    if (input->menu_up_pressed) {
        game->minigame_cursor -= 1;
        if (game->minigame_cursor < 0)
            game->minigame_cursor =
                game->minigame_kind == LOK_MINIGAME_EMBER_RANGE ? 4 : 3;
    }
    if (input->menu_down_pressed) {
        int slots =
            game->minigame_kind == LOK_MINIGAME_EMBER_RANGE ? 5 : 4;
        game->minigame_cursor =
            (game->minigame_cursor + 1) % slots;
    }
    acted = input->attack_pressed || input->interact_pressed;
    switch (game->minigame_kind) {
    case LOK_MINIGAME_EMBER_RANGE:
        if (acted) {
            if (game->minigame_cursor == game->minigame_target)
                game->minigame_score += 1;
            game->minigame_steps += 1;
            game->minigame_target =
                (game->minigame_steps * 3 + 1) % 5;
        }
        if (game->minigame_steps >= 8)
            lok_minigame_finish(game, false);
        break;
    case LOK_MINIGAME_CIRCUIT_WEAVE:
        if (acted) {
            if (game->minigame_cursor == game->minigame_target) {
                game->minigame_score += 1;
                game->minigame_steps += 1;
                game->minigame_target =
                    (game->minigame_steps * 3 + 1) % 4;
            } else if (game->minigame_score > 0) {
                game->minigame_score -= 1;
            }
        }
        if (game->minigame_steps >= 6)
            lok_minigame_finish(game, false);
        break;
    case LOK_MINIGAME_RELAY_RUN:
        if ((input->move_x != 0 || input->move_y != 0) &&
            game->simulation_tick % UINT64_C(240) == 0u) {
            game->minigame_steps += 1;
            game->minigame_score += 1;
        }
        if (acted && game->minigame_score > 0 &&
            game->minigame_score % 3 == 0)
            game->minigame_score += 1;
        if (game->minigame_score >= 12)
            lok_minigame_finish(game, false);
        break;
    case LOK_MINIGAME_NONE:
    case LOK_MINIGAME_COUNT:
    default:
        lok_minigame_finish(game, true);
        break;
    }
    if (game->minigame_phase == LOK_MINIGAME_PHASE_PLAY &&
        !game->minigame_practice &&
        game->minigame_timer <= 0.0f)
        lok_minigame_finish(game, false);
    return true;
}

static void lok_inventory_cycle(lok_game *game, int direction)
{
    int attempts;
    const int entry_count =
        (int)LOK_TOOL_COUNT + LOK_MAX_CANISTERS;
    int selected = game->inventory_cursor;
    if (selected < 0 || selected >= entry_count)
        selected = (int)game->selected_tool;
    for (attempts = 0; attempts < entry_count; ++attempts) {
        selected =
            (selected + direction + entry_count) % entry_count;
        if (selected < (int)LOK_TOOL_COUNT &&
            lok_game_tool_unlocked(game, (lok_tool)selected)) {
            game->inventory_cursor = selected;
            game->selected_tool = (lok_tool)selected;
            lok_game_notice(
                game, lok_game_tool_name(game->selected_tool));
            return;
        }
        if (selected >= (int)LOK_TOOL_COUNT &&
            selected - (int)LOK_TOOL_COUNT <
            (int)game->canister_slots) {
            size_t slot =
                (size_t)(selected - (int)LOK_TOOL_COUNT);
            game->inventory_cursor = selected;
            lok_game_notice(
                game, lok_game_canister_name(
                    (lok_canister_content)
                    game->canister_contents[slot]));
            return;
        }
    }
}

static lok_canister_content lok_shop_canister_content(
    const lok_game *game)
{
    const lok_world_room *room =
        game != NULL ? lok_world_room_at(game->current_room) : NULL;
    if (room == NULL) return LOK_CANISTER_EMBER_GEL;
    if (strcmp(room->region, "copperwash-delta") == 0)
        return LOK_CANISTER_CHARGE_COOLANT;
    if (strcmp(room->region, "glasswind-mesa") == 0 ||
        strcmp(room->region, "cinderrail-barrens") == 0 ||
        strcmp(room->region, "frostline-crown") == 0)
        return LOK_CANISTER_UTILITY_MOTE;
    return LOK_CANISTER_EMBER_GEL;
}

static void lok_shop_purchase(lok_game *game)
{
    if (game->shop_selection == 0) {
        size_t slot = 0u;
        int cost;
        lok_canister_content content =
            lok_shop_canister_content(game);
        while (slot < game->canister_slots &&
               game->canister_contents[slot] !=
               (uint8_t)LOK_CANISTER_EMPTY)
            ++slot;
        cost = game->canister_slots < LOK_MAX_CANISTERS ?
               10 + (int)game->canister_slots * 4 : 4;
        if (game->canister_slots >= LOK_MAX_CANISTERS &&
            slot >= game->canister_slots) {
            (void)snprintf(
                game->shop_message, sizeof game->shop_message,
                "All three canisters are full.");
        } else if (game->sparks < cost) {
            (void)snprintf(
                game->shop_message, sizeof game->shop_message,
                "Not enough Sparks. The item will continue existing.");
        } else {
            if (game->canister_slots < LOK_MAX_CANISTERS) {
                slot = game->canister_slots;
                game->canister_slots =
                    (uint8_t)(game->canister_slots + UINT8_C(1));
            }
            game->sparks -= cost;
            game->canister_contents[slot] = (uint8_t)content;
            game->world_flags |=
                (uint64_t)LOK_WORLD_FLAG_HEARTHMARKET_CANISTER;
            (void)snprintf(
                game->shop_message, sizeof game->shop_message,
                "Filled with %s. Reusable hardware, finite contents.",
                lok_game_canister_name(content));
        }
    } else if (game->rifle_charge >= game->maximum_rifle_charge) {
        (void)snprintf(
            game->shop_message, sizeof game->shop_message,
            "Charge is already full. I refuse profitable nonsense.");
    } else if (game->sparks < 4) {
        (void)snprintf(
            game->shop_message, sizeof game->shop_message,
            "Not enough Sparks. The cell remains tangible.");
    } else {
        game->sparks -= 4;
        game->rifle_charge += 3;
        if (game->rifle_charge > game->maximum_rifle_charge)
            game->rifle_charge = game->maximum_rifle_charge;
        (void)snprintf(
            game->shop_message, sizeof game->shop_message,
            "Fair exchange. Keep it away from Cinder Charges.");
    }
}

static void lok_phase_shift(lok_game *game,
                            const lok_world_room *room)
{
    const char *target_layer;
    size_t target;
    if ((game->world_flags &
         ((uint64_t)LOK_WORLD_FLAG_PHASE_DIAL |
          (uint64_t)LOK_WORLD_FLAG_ECHO_STABILIZER)) !=
        ((uint64_t)LOK_WORLD_FLAG_PHASE_DIAL |
         (uint64_t)LOK_WORLD_FLAG_ECHO_STABILIZER)) {
        lok_game_notice(game, "PHASE SIGNAL IS UNSTABLE");
        return;
    }
    target_layer = strcmp(room->layer, "echo") == 0 ?
                   "hearthside" : "echo";
    target = lok_world_find_corresponding(
        game->current_room, target_layer);
    if (target < lok_world_room_count &&
        lok_game_enter_room(
            game, target, game->player_x, game->player_y)) {
        lok_game_notice(
            game, strcmp(target_layer, "echo") == 0 ?
            "ENTERED ECHO LAYER" : "RETURNED HEARTHSIDE");
    } else {
        lok_game_notice(game, "NO SAFE CORRESPONDING ROUTE");
    }
}

static void lok_update_transit(lok_game *game,
                               const lok_input *input)
{
    int choice_count = LOK_TRANSIT_STOP_COUNT + 1;
    if (input->menu_up_pressed) {
        game->transit_selection =
            game->transit_selection == 0 ?
            choice_count - 1 : game->transit_selection - 1;
    }
    if (input->menu_down_pressed) {
        game->transit_selection =
            (game->transit_selection + 1) % choice_count;
    }
    if (input->cinematic_cancel_pressed ||
        input->attack_pressed ||
        input->inventory_pressed) {
        game->transit_active = false;
        return;
    }
    if (input->interact_pressed) {
        const lok_world_room *room =
            lok_world_room_at(game->current_room);
        int selection = game->transit_selection;
        game->transit_active = false;
        game->transit_selection = 0;
        if (selection == 0) {
            if (room != NULL) lok_phase_shift(game, room);
        } else {
            size_t target =
                lok_game_transit_stop_room(
                    (size_t)(selection - 1));
            if (target >= lok_world_room_count ||
                !lok_game_room_visited(game, target)) {
                lok_game_notice(game, "TRANSIT STOP NOT YET VISITED");
            } else if (target == game->current_room) {
                lok_game_notice(game, "ALREADY AT THIS TRANSIT STOP");
            } else if (lok_game_enter_room(
                           game, target, 256.0f, 176.0f)) {
                lok_game_notice(game, "BEACON TRANSIT COMPLETE");
            } else {
                lok_game_notice(game, "TRANSIT ROUTE IS UNSAFE");
            }
        }
    }
}

static bool lok_update_interaction(lok_game *game,
                                   const lok_input *input)
{
    const lok_world_room *room =
        lok_world_room_at(game->current_room);
    size_t npc_index;
    if (game->transit_active) {
        lok_update_transit(game, input);
        return true;
    }
    if (input->inventory_pressed && !game->inventory_active) {
        game->inventory_active = true;
        game->inventory_cursor = (int)game->selected_tool;
        return true;
    }
    if (game->inventory_active) {
        if (input->menu_up_pressed)
            lok_inventory_cycle(game, -1);
        if (input->menu_down_pressed)
            lok_inventory_cycle(game, 1);
        if (input->interact_pressed) {
            if (game->inventory_cursor >= (int)LOK_TOOL_COUNT) {
                size_t slot = (size_t)(
                    game->inventory_cursor - (int)LOK_TOOL_COUNT);
                if (lok_game_use_canister(game, slot))
                    game->inventory_active = false;
            } else if (game->inventory_cursor >= 0 &&
                       game->inventory_cursor <
                       (int)LOK_TOOL_COUNT &&
                       lok_game_tool_unlocked(
                           game, (lok_tool)game->inventory_cursor)) {
                game->selected_tool =
                    (lok_tool)game->inventory_cursor;
                game->inventory_active = false;
            }
        }
        if (input->inventory_pressed ||
            input->attack_pressed ||
            input->cinematic_cancel_pressed)
            game->inventory_active = false;
        return true;
    }
    if (game->dialogue_active) {
        if (input->interact_pressed ||
            input->cinematic_cancel_pressed) {
            game->dialogue_active = false;
            game->dialogue_speaker[0] = '\0';
            game->dialogue_text[0] = '\0';
        }
        return true;
    }
    if (game->shop_active) {
        if (input->cinematic_cancel_pressed) {
            game->shop_active = false;
            game->shop_message[0] = '\0';
        } else {
            if (input->menu_up_pressed ||
                input->menu_down_pressed)
                game->shop_selection = 1 - game->shop_selection;
            if (input->interact_pressed)
                lok_shop_purchase(game);
        }
        return true;
    }
    if (!input->interact_pressed ||
        game->item_raise_timer > 0.0f ||
        room == NULL)
        return false;
    for (npc_index = 0u;
         npc_index < room->npc_count; ++npc_index) {
        const lok_world_npc_spawn *npc =
            &room->npcs[npc_index];
        float dx = game->player_x - npc->x;
        float dy = game->player_y - npc->y;
        if (dx * dx + dy * dy <= 58.0f * 58.0f) {
            lok_begin_npc_interaction(game, npc);
            return true;
        }
    }
    if (room->minigame != NULL) {
        lok_minigame_kind kind =
            lok_minigame_from_name(room->minigame);
        if (kind != LOK_MINIGAME_NONE) {
            lok_minigame_start(game, kind);
            return true;
        }
    }
    if (room->phase_gate ||
        (strcmp(room->layer, "echo") == 0 &&
         (game->world_flags &
          (uint64_t)LOK_WORLD_FLAG_TUNER_WHISTLE) != 0u)) {
        if (room->phase_gate &&
            strcmp(room->layer, "hearthside") == 0 &&
            lok_game_transit_unlocked(game)) {
            game->transit_active = true;
            game->transit_selection = 0;
            lok_game_notice(game, "BEACON TRANSIT READY");
        } else {
            lok_phase_shift(game, room);
        }
        return true;
    }
    lok_game_notice(game, "NO ONE IN EARSHOT");
    return true;
}

static bool lok_try_room_transition(lok_game *game,
                                    const lok_input *input)
{
    const lok_world_room *room =
        lok_world_room_at(game->current_room);
    const lok_world_exit *exit = NULL;
    lok_world_direction direction = LOK_WORLD_NORTH;
    bool pushing = false;
    bool unlocking = false;
    int site_index;
    if (room == NULL) return false;
    if (input->move_x < 0 && game->player_x <= 48.0f) {
        direction = LOK_WORLD_WEST;
        pushing = true;
    } else if (input->move_x > 0 &&
               game->player_x >= (float)LOK_ROOM_WIDTH - 48.0f) {
        direction = LOK_WORLD_EAST;
        pushing = true;
    } else if (input->move_y < 0 && game->player_y <= 48.0f) {
        direction = LOK_WORLD_NORTH;
        pushing = true;
    } else if (input->move_y > 0 &&
               game->player_y >= (float)LOK_ROOM_HEIGHT - 48.0f) {
        direction = LOK_WORLD_SOUTH;
        pushing = true;
    }
    if (!pushing) return false;
    exit = lok_world_find_exit(room, direction);
    if (exit == NULL) return false;
    if ((game->world_flags & exit->required_flags) !=
        exit->required_flags) {
        lok_state_bit_set(
            game->inspected_exits, LOK_MAX_WORLD_EXITS,
            exit->state_index);
        lok_game_notice(game, "ROUTE LOCKED");
        return false;
    }
    site_index = room->site_index;
    if (exit->circuit_lock &&
        !lok_state_bit_get(
            game->opened_exits, LOK_MAX_WORLD_EXITS,
            exit->state_index)) {
        if (site_index < 0 || site_index >= LOK_LAIR_SITE_COUNT ||
            game->lair_keys[site_index] == 0u) {
            lok_state_bit_set(
                game->inspected_exits, LOK_MAX_WORLD_EXITS,
                exit->state_index);
            lok_game_notice(game, "LOCAL CIRCUIT KEY REQUIRED");
            return false;
        }
        unlocking = true;
    }
    if (!lok_game_enter_room(
            game, exit->target_room, exit->spawn_x, exit->spawn_y))
        return false;
    if (unlocking) {
        game->lair_keys[site_index] =
            (uint8_t)(game->lair_keys[site_index] - UINT8_C(1));
        if (game->circuit_keys > 0) game->circuit_keys -= 1;
    }
    lok_state_bit_set(
        game->opened_exits, LOK_MAX_WORLD_EXITS,
        exit->state_index);
    if (unlocking) lok_game_notice(game, "CIRCUIT DOOR UNSEALED");
    return true;
}

/*
 * An Arcstep burst clears gap floor but never structure, an NPC or a solid
 * prop.  Only the landing was checked before, so a full-reach dash could pass
 * straight through a body standing between.
 */
static bool lok_player_leap_path_clear(const lok_game *game,
                                       float from_x, float from_y,
                                       float to_x, float to_y)
{
    const lok_world_room *room =
        game != NULL ? lok_world_room_at(game->current_room) : NULL;
    float dx = to_x - from_x;
    float dy = to_y - from_y;
    float span = sqrtf(dx * dx + dy * dy);
    int steps = (int)(span / LOK_TILE_SWEEP_STEP) + 1;
    int step;

    if (room == NULL) return false;
    for (step = 1; step <= steps; ++step) {
        float ratio = (float)step / (float)steps;
        float x = from_x + dx * ratio;
        float y = from_y + dy * ratio;
        lok_collision_box box = lok_player_box(x, y);
        size_t index;
        for (index = 0u; index < room->npc_count; ++index) {
            if (lok_collision_boxes_intersect(
                    box, lok_feet_box(
                             room->npcs[index].x, room->npcs[index].y,
                             LOK_CHARACTER_COLLISION_HALF_WIDTH,
                             LOK_CHARACTER_COLLISION_HEIGHT)))
                return false;
        }
        if (!lok_room_point_open(game, x, y)) return false;
    }
    return true;
}


static bool lok_try_player_step(lok_game *game,
                                float step_x, float step_y)
{
    float proposed_x = game->player_x + step_x;
    float proposed_y = game->player_y + step_y;
    if (lok_player_position_clear(game, proposed_x, proposed_y)) {
        game->player_x = proposed_x;
        game->player_y = proposed_y;
        return true;
    }
    proposed_x = game->player_x + step_x * 0.5f;
    proposed_y = game->player_y + step_y * 0.5f;
    if (lok_player_position_clear(game, proposed_x, proposed_y)) {
        game->player_x = proposed_x;
        game->player_y = proposed_y;
        return true;
    }
    /*
     * Standing somewhere illegal already - a restored save inside a wall, a
     * spawn the content pipeline has not fixed - must not be a life sentence.
     * Every legal step has been refused above, so allow one that heads at
     * open ground close by.
     *
     * Penetration cannot decide this.  The player box is taller than a low
     * prop and hangs above it, so the first step towards the open side
     * increases the overlap before it clears, and a measure that must fall
     * on every step refuses exactly the escape the player is attempting.
     * The probe reaches one tile plus the player's height, enough to walk
     * out of the wall or prop he is standing in and no further, so this
     * frees someone already stuck without opening a route through solid
     * ground he was never inside.
     */
    if (!lok_player_position_clear(game, game->player_x, game->player_y)) {
        float escape_x = game->player_x + step_x;
        float escape_y = game->player_y + step_y;
        float length = sqrtf(step_x * step_x + step_y * step_y);
        if (lok_room_bounds_contain(escape_x, escape_y) && length > 0.0f) {
            float unit_x = step_x / length;
            float unit_y = step_y / length;
            float probe;
            for (probe = LOK_TILE_SWEEP_STEP;
                 probe <= (float)LOK_TILE_SIZE + LOK_PLAYER_COLLISION_HEIGHT;
                 probe += LOK_TILE_SWEEP_STEP) {
                if (lok_player_position_clear(
                        game, game->player_x + unit_x * probe,
                        game->player_y + unit_y * probe)) {
                    game->player_x = escape_x;
                    game->player_y = escape_y;
                    return true;
                }
            }
        }
    }
    return false;
}

static bool lok_try_player_corner_nudge(lok_game *game,
                                        float step_x, float step_y)
{
    lok_collision_box current = lok_player_box(
        game->player_x, game->player_y);
    lok_collision_box proposed = current;
    lok_collision_box first_probe;
    lok_collision_box second_probe;
    float nudge_x = 0.0f;
    float nudge_y = 0.0f;
    bool first_blocked;
    bool second_blocked;
    proposed.left += step_x;
    proposed.right += step_x;
    proposed.top += step_y;
    proposed.bottom += step_y;
    if (step_x != 0.0f) {
        float probe_left = step_x < 0.0f ? proposed.left : current.right;
        float probe_right = step_x < 0.0f ? current.left : proposed.right;
        float quarter = (current.bottom - current.top) * 0.25f;
        first_probe = (lok_collision_box){
            probe_left, proposed.top, probe_right,
            proposed.top + quarter
        };
        second_probe = (lok_collision_box){
            probe_left, proposed.bottom - quarter, probe_right,
            proposed.bottom
        };
        first_blocked = !lok_player_box_clear(game, first_probe);
        second_blocked = !lok_player_box_clear(game, second_probe);
        if (first_blocked == second_blocked) return false;
        nudge_y = first_blocked ? fabsf(step_x) : -fabsf(step_x);
    } else if (step_y != 0.0f) {
        float probe_top = step_y < 0.0f ? proposed.top : current.bottom;
        float probe_bottom = step_y < 0.0f ? current.top : proposed.bottom;
        float quarter = (current.right - current.left) * 0.25f;
        first_probe = (lok_collision_box){
            proposed.left, probe_top, proposed.left + quarter,
            probe_bottom
        };
        second_probe = (lok_collision_box){
            proposed.right - quarter, probe_top, proposed.right,
            probe_bottom
        };
        first_blocked = !lok_player_box_clear(game, first_probe);
        second_blocked = !lok_player_box_clear(game, second_probe);
        if (first_blocked == second_blocked) return false;
        nudge_x = first_blocked ? fabsf(step_y) : -fabsf(step_y);
    } else {
        return false;
    }
    if (!lok_player_position_clear(
            game, game->player_x + nudge_x,
            game->player_y + nudge_y))
        return false;
    game->player_x += nudge_x;
    game->player_y += nudge_y;
    return true;
}

static void lok_update_player_position(lok_game *game,
                                       const lok_input *input,
                                       float seconds)
{
    float decay = lok_clampf(1.0f - seconds * 11.0f, 0.0f, 1.0f);
    int move_x = input->move_x < 0 ? -1 : input->move_x > 0 ? 1 : 0;
    int move_y = input->move_y < 0 ? -1 : input->move_y > 0 ? 1 : 0;
    bool can_control =
        game->vitality > 0 && game->movement_lock_timer <= 0.0f &&
        game->hurt_animation_timer <= 0.0f &&
        game->item_raise_timer <= 0.0f;

    if (can_control) {
        if (input->move_x < 0)
            game->facing = LOK_DIRECTION_LEFT;
        else if (input->move_x > 0)
            game->facing = LOK_DIRECTION_RIGHT;
        else if (input->move_y < 0)
            game->facing = LOK_DIRECTION_UP;
        else if (input->move_y > 0)
            game->facing = LOK_DIRECTION_DOWN;
    }
    if (can_control && lok_try_room_transition(game, input))
        return;
    if (input->tool_pressed && game->vitality > 0 &&
        game->item_raise_timer <= 0.0f)
        (void)lok_game_use_selected_tool(game);
    if (input->attack_pressed && game->vitality > 0 &&
        game->item_raise_timer <= 0.0f)
        (void)lok_game_try_attack(game);
    can_control =
        game->vitality > 0 && game->movement_lock_timer <= 0.0f &&
        game->hurt_animation_timer <= 0.0f &&
        game->item_raise_timer <= 0.0f;
    if (can_control) {
        float before_x = game->player_x;
        float before_y = game->player_y;
        float rate = move_x || move_y ? 1800.0f : 2600.0f;
        ki_td_steer(&game->player_vx, &game->player_vy, move_x, move_y,
                    LOK_PLAYER_SPEED, rate * seconds);
        float step_x = game->player_vx * seconds;
        float step_y = game->player_vy * seconds;
        int steps = (int)ceilf(fmaxf(fabsf(step_x), fabsf(step_y)) / LOK_TILE_SWEEP_STEP);
        for (int i = 0; i < steps; ++i) {
            float dx = step_x / (float)steps;
            float dy = step_y / (float)steps;
            if (dx != 0 && !lok_try_player_step(game, dx, 0.0f) &&
                !(dy == 0 && lok_try_player_corner_nudge(game, dx, 0.0f))) {
                game->player_vx = 0;
                step_x = 0;
            }
            if (dy != 0 && !lok_try_player_step(game, 0.0f, dy) &&
                !(dx == 0 && lok_try_player_corner_nudge(game, 0.0f, dy))) {
                game->player_vy = 0;
                step_y = 0;
            }
        }
        game->player_moving = game->player_x != before_x || game->player_y != before_y;
        /*
         * Footsteps are paced by ground covered, not by frames, so they stay
         * even whether Kilix is walking a straight line or sliding along a
         * wall, and stop the moment he does.
         */
        {
            float moved_x = game->player_x - before_x;
            float moved_y = game->player_y - before_y;
            game->step_distance +=
                sqrtf(moved_x * moved_x + moved_y * moved_y);
        }
    }
    if (!can_control) game->player_vx = game->player_vy = 0.0f;
    if (game->hurt_animation_timer > 0.0f) {
        float knockback_x = game->player_knockback_x * seconds;
        float knockback_y = game->player_knockback_y * seconds;
        if (knockback_x != 0.0f &&
            !lok_try_player_step(game, knockback_x, 0.0f))
            game->player_knockback_x = 0.0f;
        else
            game->player_knockback_x *= decay;
        if (knockback_y != 0.0f &&
            !lok_try_player_step(game, 0.0f, knockback_y))
            game->player_knockback_y = 0.0f;
        else
            game->player_knockback_y *= decay;
    }
}

void lok_game_update(lok_game *game, const lok_input *input, float seconds)
{

    if (game == NULL || input == NULL || !isfinite(seconds) ||
        seconds <= 0.0f || seconds > 0.25f) {
        return;
    }

    game->attack_cooldown = lok_timer_advance(game->attack_cooldown, seconds);
    game->rifle_butt_timer = lok_timer_advance(game->rifle_butt_timer, seconds);
    game->muzzle_flash_timer = lok_timer_advance(game->muzzle_flash_timer,
                                                  seconds);
    game->attack_animation_timer = lok_timer_advance(
        game->attack_animation_timer, seconds);
    game->hurt_animation_timer = lok_timer_advance(
        game->hurt_animation_timer, seconds);
    game->player_invulnerability_timer = lok_timer_advance(
        game->player_invulnerability_timer, seconds);
    game->movement_lock_timer = lok_timer_advance(
        game->movement_lock_timer, seconds);
    game->camera_shake_timer = lok_timer_advance(
        game->camera_shake_timer, seconds);
    game->notice_timer = lok_timer_advance(
        game->notice_timer, seconds);
    game->item_raise_timer = lok_timer_advance(
        game->item_raise_timer, seconds);
    game->tool_cooldown = lok_timer_advance(
        game->tool_cooldown, seconds);
    game->tool_effect_timer = lok_timer_advance(
        game->tool_effect_timer, seconds);
    game->scanner_timer = lok_timer_advance(
        game->scanner_timer, seconds);
    game->player_moving = false;
    if (game->knockout_timer > 0.0f) {
        game->knockout_timer =
            lok_timer_advance(game->knockout_timer, seconds);
        if (game->knockout_timer <= 0.0f)
            lok_recover_from_knockout(game);
    }
    if (game->hit_stop_timer > 0.0f) {
        game->hit_stop_timer =
            lok_timer_advance(game->hit_stop_timer, seconds);
        game->simulation_tick += 1u;
        return;
    }
    if (lok_update_minigame(game, input, seconds)) {
        game->simulation_tick += 1u;
        game->play_time_ticks += 1u;
        return;
    }
    if (lok_update_interaction(game, input)) {
        game->simulation_tick += 1u;
        game->play_time_ticks += 1u;
        return;
    }

    lok_update_player_position(game, input, seconds);
    lok_update_pickups(game);
    lok_update_enemy_motion(game, seconds);
    lok_update_laser(game, seconds);
    lok_update_enemy_attacks(game, seconds);
    game->simulation_tick += 1u;
    game->play_time_ticks += 1u;
}

static bool lok_canisters_valid(const lok_game *game)
{
    size_t slot;
    if (game == NULL || game->canister_slots > LOK_MAX_CANISTERS)
        return false;
    for (slot = 0u; slot < LOK_MAX_CANISTERS; ++slot) {
        uint8_t content = game->canister_contents[slot];
        if (content >= (uint8_t)LOK_CANISTER_CONTENT_COUNT ||
            (slot >= game->canister_slots &&
             content != (uint8_t)LOK_CANISTER_EMPTY))
            return false;
    }
    return game->canister_slots == 0u ||
           (game->world_flags &
            (uint64_t)LOK_WORLD_FLAG_HEARTHMARKET_CANISTER) != 0u;
}

bool lok_game_validate(const lok_game *game, char *error, size_t error_size)
{
    const char *message = NULL;
    size_t enemy_index;

    if (LOK_ROOM_WIDTH != LOK_TILE_SIZE * LOK_ROOM_COLUMNS ||
        LOK_ROOM_HEIGHT != LOK_TILE_SIZE * LOK_ROOM_ROWS) {
        message = "logical room dimensions do not match the tile grid";
    } else if (game == NULL) {
        message = "game state is null";
    } else if (lok_world_room_count > LOK_MAX_WORLD_ROOMS ||
               lok_world_pickup_count > LOK_MAX_WORLD_PICKUPS ||
               lok_world_exit_count > LOK_MAX_WORLD_EXITS ||
               game->current_room >= lok_world_room_count ||
               !lok_game_room_visited(game, game->current_room) ||
               (game->world_flags &
                ~LOK_GAME_KNOWN_WORLD_FLAGS) != 0u ||
               game->sparks < 0 || game->circuit_keys < 0 ||
               (game->site_schematics &
                (uint8_t)~UINT8_C(0x7f)) != 0u ||
               (game->pulse_locators &
                (uint8_t)~UINT8_C(0x7f)) != 0u ||
               (game->story_events &
                (uint16_t)~UINT16_C(0x07ff)) != 0u ||
               game->selected_tool < LOK_TOOL_ECHO_SCANNER ||
               game->selected_tool >= LOK_TOOL_COUNT ||
               game->inventory_cursor < 0 ||
               game->inventory_cursor >=
               (int)LOK_TOOL_COUNT + LOK_MAX_CANISTERS ||
               !lok_canisters_valid(game) ||
               !isfinite(game->tool_cooldown) ||
               game->tool_cooldown < 0.0f ||
               !isfinite(game->tool_effect_timer) ||
               game->tool_effect_timer < 0.0f ||
               game->tool_effect_timer > LOK_TOOL_EFFECT_SECONDS ||
               !isfinite(game->scanner_timer) ||
               game->scanner_timer < 0.0f ||
               game->scanner_timer > LOK_SCANNER_REVEAL_SECONDS ||
               !isfinite(game->notice_timer) ||
               game->notice_timer < 0.0f ||
               game->notice_timer > 1.8f ||
               !isfinite(game->item_raise_timer) ||
               game->item_raise_timer < 0.0f ||
               game->item_raise_timer > LOK_ITEM_RAISE_SECONDS ||
               (game->item_raise_timer > 0.0f &&
                (game->item_raise_kind < LOK_PICKUP_SALVAGED_RIFLE ||
                 game->item_raise_kind > LOK_PICKUP_PULSE_LOCATOR)) ||
               ((game->dialogue_active ? 1 : 0) +
                (game->shop_active ? 1 : 0) +
                (game->inventory_active ? 1 : 0) +
                (game->transit_active ? 1 : 0) > 1) ||
               game->transit_selection < 0 ||
               game->transit_selection > LOK_TRANSIT_STOP_COUNT ||
               game->shop_selection < 0 ||
               game->shop_selection > 1 ||
               game->dialogue_portrait < 0 ||
               game->dialogue_portrait > 11 ||
               game->minigame_kind < LOK_MINIGAME_NONE ||
               game->minigame_kind >= LOK_MINIGAME_COUNT ||
               game->minigame_phase < LOK_MINIGAME_PHASE_NONE ||
               game->minigame_phase >= LOK_MINIGAME_PHASE_COUNT ||
               !isfinite(game->minigame_timer) ||
               game->minigame_timer < 0.0f ||
               game->minigame_timer > LOK_MINIGAME_MAX_SECONDS ||
               (game->minigame_kind == LOK_MINIGAME_NONE &&
                (game->minigame_phase != LOK_MINIGAME_PHASE_NONE ||
                 game->minigame_timer != 0.0f ||
                 game->minigame_practice ||
                 game->minigame_result_medal)) ||
               (game->minigame_kind != LOK_MINIGAME_NONE &&
                (game->minigame_phase ==
                 LOK_MINIGAME_PHASE_NONE ||
                 game->minigame_cursor < 0 ||
                 game->minigame_cursor > 4 ||
                 game->minigame_target < 0 ||
                 game->minigame_target > 4 ||
                 game->minigame_score < 0 ||
                 game->minigame_steps < 0))) {
        message = "world progression state is invalid";
    } else if (!isfinite(game->player_x) || !isfinite(game->player_y) ||
               !isfinite(game->player_vx) || !isfinite(game->player_vy)) {
        message = "player position or velocity is not finite";
    } else if (!lok_player_tile_position_walkable(game, 
                   game->player_x, game->player_y)) {
        message = "player position is outside the room grid";
    } else if (game->vitality < 0 ||
               game->vitality > game->maximum_vitality) {
        message = "vitality is outside its capacity";
    } else if (game->rifle_charge < 0 ||
               game->rifle_charge > game->maximum_rifle_charge) {
        message = "rifle charge is outside its capacity";
    } else if (game->enemy_count > LOK_MAX_ROOM_ENEMIES) {
        message = "enemy count exceeds room capacity";
    } else if (game->enemy_attack_actor < -1 ||
               (game->enemy_attack_actor >= 0 &&
                (size_t)game->enemy_attack_actor >= game->enemy_count) ||
               !isfinite(game->enemy_attack_timer) ||
               game->enemy_attack_timer < 0.0f ||
               game->enemy_attack_timer > LOK_ENEMY_ATTACK_SECONDS ||
               !isfinite(game->enemy_attack_cooldown) ||
               game->enemy_attack_cooldown < 0.0f ||
               !isfinite(game->player_invulnerability_timer) ||
               game->player_invulnerability_timer < 0.0f ||
               game->player_invulnerability_timer >
                   LOK_PLAYER_INVULNERABILITY_SECONDS ||
               !isfinite(game->movement_lock_timer) ||
               game->movement_lock_timer < 0.0f ||
               !isfinite(game->hit_stop_timer) ||
               game->hit_stop_timer < 0.0f ||
               game->hit_stop_timer > LOK_HIT_STOP_SECONDS ||
               !isfinite(game->camera_shake_timer) ||
               game->camera_shake_timer < 0.0f ||
               game->camera_shake_timer > LOK_CAMERA_SHAKE_SECONDS ||
               !isfinite(game->knockout_timer) ||
               game->knockout_timer < 0.0f ||
               game->knockout_timer > LOK_KNOCKOUT_RECOVERY_SECONDS ||
               ((game->enemy_attack_actor == -1) !=
                (game->enemy_attack_timer == 0.0f)) ||
               (game->enemy_attack_actor >= 0 &&
                (!isfinite(game->enemy_attack_target_x) ||
                 !isfinite(game->enemy_attack_target_y)))) {
        message = "enemy attack state is invalid";
    }
    if (message == NULL && game != NULL) {
        for (enemy_index = 0u;
             enemy_index < game->enemy_count; ++enemy_index) {
            const lok_enemy *enemy = &game->enemies[enemy_index];
            if (!isfinite(enemy->x) || !isfinite(enemy->y) ||
                !isfinite(enemy->knockback_x) ||
                !isfinite(enemy->knockback_y) ||
                !isfinite(enemy->hurt_timer) ||
                enemy->hurt_timer < 0.0f ||
                enemy->hurt_timer > LOK_ENEMY_HURT_SECONDS ||
                !isfinite(enemy->invulnerability_timer) ||
                enemy->invulnerability_timer < 0.0f ||
                enemy->invulnerability_timer >
                    LOK_ENEMY_HURT_SECONDS ||
                enemy->maximum_vitality <= 0 ||
                enemy->vitality < 0 ||
                enemy->vitality > enemy->maximum_vitality ||
                enemy->atlas_index < 0 ||
                enemy->atlas_index >= 24 ||
                enemy->boss_atlas_index < -1 ||
                enemy->boss_atlas_index >= 6 ||
                enemy->boss_phase < 1 ||
                enemy->boss_phase > 3 ||
                enemy->alive != (enemy->vitality > 0)) {
                message = "enemy actor state is invalid";
                break;
            }
        }
    }

    if (message != NULL) {
        if (error != NULL && error_size > 0u) {
            (void)snprintf(error, error_size, "%s", message);
        }
        return false;
    }
    if (error != NULL && error_size > 0u) {
        error[0] = '\0';
    }
    return true;
}
