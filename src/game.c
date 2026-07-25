#include "legend_of_kilix.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define LOK_PLAYER_MARGIN 20.0f
#define LOK_PLAYER_COLLISION_HALF_WIDTH 12.0f
#define LOK_PLAYER_COLLISION_HALF_HEIGHT 8.0f
#define LOK_PLAYER_SPEED 128.0f
#define LOK_LASER_SPEED 420.0f
#define LOK_LASER_HIT_RADIUS 25.0f
#define LOK_ATTACK_COOLDOWN 0.18f
#define LOK_RIFLE_BUTT_DURATION 0.13f
#define LOK_MUZZLE_FLASH_DURATION 0.07f
#define LOK_RIFLE_BUTT_REACH 58.0f
#define LOK_RIFLE_BUTT_HALF_WIDTH 32.0f
#define LOK_ENEMY_KNOCKBACK_SPEED 118.0f
#define LOK_PLAYER_KNOCKBACK_SPEED 148.0f
#define LOK_GAME_KNOWN_WORLD_FLAGS \
    ((uint64_t)LOK_WORLD_FLAG_SALVAGED_RIFLE | \
     (uint64_t)LOK_WORLD_FLAG_ECHO_SCANNER | \
     (uint64_t)LOK_WORLD_FLAG_CIRCUIT_KEY | \
     (uint64_t)LOK_WORLD_FLAG_COLD_SPARK_CLEARED | \
     (uint64_t)LOK_WORLD_FLAG_BEAM_EMITTER | \
     (uint64_t)LOK_WORLD_FLAG_HEARTHMARKET_CANISTER)

static bool lok_demo_cell_walkable(void *context, kilix_world_cell cell)
{
    (void)context;
    return cell.x > 0 && cell.x < LOK_ROOM_COLUMNS - 1 &&
           cell.y > 0 && cell.y < LOK_ROOM_ROWS - 1;
}

static bool lok_room_point_walkable(float x, float y)
{
    kilix_world_grid grid;
    kilix_world_td_layout layout;
    kilix_world_cell cell;

    return kilix_world_grid_init(
               &grid, LOK_ROOM_COLUMNS, LOK_ROOM_ROWS, NULL,
               lok_demo_cell_walkable, NULL, NULL) == KILIX_WORLD_OK &&
           kilix_world_td_layout_init(
               &layout, 0.0f, 0.0f,
               (float)LOK_TILE_SIZE, (float)LOK_TILE_SIZE) &&
           kilix_world_td_point_cell(
               &grid, &layout, x, y, &cell) == KILIX_WORLD_OK &&
           kilix_world_cell_walkable(&grid, cell);
}

static bool lok_player_position_walkable(float x, float y)
{
    return lok_room_point_walkable(
               x - LOK_PLAYER_COLLISION_HALF_WIDTH,
               y - LOK_PLAYER_COLLISION_HALF_HEIGHT) &&
           lok_room_point_walkable(
               x + LOK_PLAYER_COLLISION_HALF_WIDTH,
               y - LOK_PLAYER_COLLISION_HALF_HEIGHT) &&
           lok_room_point_walkable(
               x - LOK_PLAYER_COLLISION_HALF_WIDTH,
               y + LOK_PLAYER_COLLISION_HALF_HEIGHT) &&
           lok_room_point_walkable(
               x + LOK_PLAYER_COLLISION_HALF_WIDTH,
               y + LOK_PLAYER_COLLISION_HALF_HEIGHT);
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
                           int vitality, int atlas_index, bool ranged)
{
    (void)memset(enemy, 0, sizeof *enemy);
    enemy->x = x;
    enemy->y = y;
    enemy->vitality = vitality;
    enemy->maximum_vitality = vitality;
    enemy->atlas_index = atlas_index;
    enemy->ranged = ranged;
    enemy->alive = true;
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
        !lok_player_position_walkable(spawn_x, spawn_y))
        return false;
    room = &lok_world_rooms[room_index];
    if (room->enemy_count > LOK_MAX_ROOM_ENEMIES) return false;
    game->current_room = room_index;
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
    game->enemy_count = 0u;
    if (!lok_game_room_cleared(game, room_index)) {
        for (enemy_index = 0u;
             enemy_index < room->enemy_count; ++enemy_index) {
            const lok_world_enemy_spawn *spawn =
                &room->enemies[enemy_index];
            lok_enemy_init(
                &game->enemies[game->enemy_count],
                spawn->x, spawn->y, spawn->vitality,
                spawn->atlas_index, spawn->ranged);
            game->enemy_count += 1u;
        }
    }
    game->encounter_cleared =
        room->enemy_count > 0u &&
        lok_game_room_cleared(game, room_index);
    lok_state_bit_set(
        game->visited_rooms, LOK_MAX_WORLD_ROOMS, room_index);
    lok_clear_enemy_attack(game);
    lok_game_notice(game, room->id);
    return true;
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
                               float direction_x, float direction_y)
{
    lok_enemy *enemy;
    if (enemy_index >= game->enemy_count) return;
    enemy = &game->enemies[enemy_index];
    if (!enemy->alive || enemy->invulnerability_timer > 0.0f) return;
    enemy->vitality -= 1;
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
            lok_game_notice(
                game, room != NULL && room->boss ?
                "SIGNAL KNOT CLEARED" : "ROOM CLEAR");
        }
    }
}

static void lok_apply_rifle_butt_hits(lok_game *game,
                                      float direction_x,
                                      float direction_y)
{
    size_t index;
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
            fabsf(lateral) <= LOK_RIFLE_BUTT_HALF_WIDTH)
            lok_enemy_take_hit(game, index, direction_x, direction_y);
    }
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
        game->rifle_butt_timer = LOK_RIFLE_BUTT_DURATION;
        game->attack_animation_timer = LOK_RIFLE_BUTT_ANIMATION_SECONDS;
        lok_apply_rifle_butt_hits(game, direction_x, direction_y);
    }
    if (!game->enemy_combat_active &&
        lok_game_any_enemy_alive(game)) {
        game->enemy_combat_active = true;
        game->enemy_attack_cooldown =
            LOK_ENEMY_INITIAL_COOLDOWN_SECONDS;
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
    game->enemy_attack_landed = false;
    game->enemy_attack_hit = false;
}

static void lok_apply_enemy_attack(lok_game *game)
{
    float dx;
    float dy;
    bool hit;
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
    game->vitality -= 1;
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
            lok_clear_enemy_attack(game);
            game->enemy_attack_cooldown = LOK_ENEMY_RECOVERY_SECONDS;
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
}

static void lok_update_enemy_motion(lok_game *game, float seconds)
{
    size_t index;
    float decay = lok_clampf(1.0f - seconds * 9.0f, 0.0f, 1.0f);
    for (index = 0u; index < game->enemy_count; ++index) {
        lok_enemy *enemy = &game->enemies[index];
        float previous_x = enemy->x;
        float previous_y = enemy->y;
        enemy->hurt_timer =
            lok_timer_advance(enemy->hurt_timer, seconds);
        enemy->invulnerability_timer =
            lok_timer_advance(enemy->invulnerability_timer, seconds);
        if (!enemy->alive) continue;
        enemy->x += enemy->knockback_x * seconds;
        enemy->y += enemy->knockback_y * seconds;
        if (!lok_room_point_walkable(enemy->x, enemy->y)) {
            enemy->x = previous_x;
            enemy->y = previous_y;
            enemy->knockback_x = 0.0f;
            enemy->knockback_y = 0.0f;
        } else {
            enemy->knockback_x *= decay;
            enemy->knockback_y *= decay;
        }
    }
}

static void lok_update_laser(lok_game *game, float seconds)
{
    size_t index;
    if (!game->laser.active) return;
    game->laser.x += game->laser.velocity_x * seconds;
    game->laser.y += game->laser.velocity_y * seconds;
    if (!lok_room_point_walkable(game->laser.x, game->laser.y)) {
        game->laser.active = false;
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
            game->laser.velocity_y / speed);
        game->laser.active = false;
        return;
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
    default:
        return "ITEM ACQUIRED";
    }
}

static void lok_collect_pickup(lok_game *game,
                               const lok_world_pickup *pickup)
{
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
        break;
    case LOK_PICKUP_BEAM_EMITTER:
        game->beam_emitter_unlocked = true;
        break;
    case LOK_PICKUP_SALVAGED_RIFLE:
    case LOK_PICKUP_ECHO_SCANNER:
    default:
        break;
    }
    if (pickup->kind == LOK_PICKUP_SALVAGED_RIFLE ||
        pickup->kind == LOK_PICKUP_ECHO_SCANNER ||
        pickup->kind == LOK_PICKUP_CIRCUIT_KEY ||
        pickup->kind == LOK_PICKUP_BEAM_EMITTER) {
        game->item_raise_timer = LOK_ITEM_RAISE_SECONDS;
        game->item_raise_kind = pickup->kind;
        game->movement_lock_timer = LOK_ITEM_RAISE_SECONDS;
    }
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
    if (strcmp(npc->id, "purl-shopkeeper") == 0) {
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
    } else if (strcmp(npc->id, "aster-wick") == 0) {
        if ((game->world_flags &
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
    } else {
        lok_begin_dialogue(
            game, "RESIDENT",
            "Blue flame, no heat. Pretty enough to make you angry.",
            0);
    }
}

static void lok_shop_purchase(lok_game *game)
{
    if (game->shop_selection == 0) {
        if ((game->world_flags &
             (uint64_t)LOK_WORLD_FLAG_HEARTHMARKET_CANISTER) != 0u) {
            (void)snprintf(
                game->shop_message, sizeof game->shop_message,
                "Canister sold. Historic scarcity.");
        } else if (game->sparks < 10) {
            (void)snprintf(
                game->shop_message, sizeof game->shop_message,
                "Not enough Sparks. The item will continue existing.");
        } else {
            game->sparks -= 10;
            game->maximum_vitality += 2;
            game->vitality = game->maximum_vitality;
            game->world_flags |=
                (uint64_t)LOK_WORLD_FLAG_HEARTHMARKET_CANISTER;
            (void)snprintf(
                game->shop_message, sizeof game->shop_message,
                "Fair exchange. Vitality capacity increased.");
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

static bool lok_update_interaction(lok_game *game,
                                   const lok_input *input)
{
    const lok_world_room *room =
        lok_world_room_at(game->current_room);
    size_t npc_index;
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
        lok_game_notice(game, "ROUTE LOCKED");
        return false;
    }
    return lok_game_enter_room(
        game, exit->target_room, exit->spawn_x, exit->spawn_y);
}

static void lok_update_player_position(lok_game *game,
                                       const lok_input *input,
                                       float seconds)
{
    float previous_x = game->player_x;
    float previous_y = game->player_y;
    float decay = lok_clampf(1.0f - seconds * 11.0f, 0.0f, 1.0f);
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
    if (input->attack_pressed && game->vitality > 0 &&
        game->item_raise_timer <= 0.0f)
        (void)lok_game_try_attack(game);
    can_control =
        game->vitality > 0 && game->movement_lock_timer <= 0.0f &&
        game->hurt_animation_timer <= 0.0f &&
        game->item_raise_timer <= 0.0f;
    if (can_control) {
        if (input->move_x < 0) {
            game->player_x -= LOK_PLAYER_SPEED * seconds;
            game->player_moving = true;
        } else if (input->move_x > 0) {
            game->player_x += LOK_PLAYER_SPEED * seconds;
            game->player_moving = true;
        } else if (input->move_y < 0) {
            game->player_y -= LOK_PLAYER_SPEED * seconds;
            game->player_moving = true;
        } else if (input->move_y > 0) {
            game->player_y += LOK_PLAYER_SPEED * seconds;
            game->player_moving = true;
        }
    }
    if (game->hurt_animation_timer > 0.0f) {
        game->player_x += game->player_knockback_x * seconds;
        game->player_y += game->player_knockback_y * seconds;
        game->player_knockback_x *= decay;
        game->player_knockback_y *= decay;
    }
    game->player_x = lok_clampf(game->player_x, LOK_PLAYER_MARGIN,
                                (float)LOK_ROOM_WIDTH - LOK_PLAYER_MARGIN);
    game->player_y = lok_clampf(game->player_y, LOK_PLAYER_MARGIN,
                                (float)LOK_ROOM_HEIGHT - LOK_PLAYER_MARGIN);
    if (!lok_player_position_walkable(game->player_x, game->player_y)) {
        game->player_x = previous_x;
        game->player_y = previous_y;
        game->player_knockback_x = 0.0f;
        game->player_knockback_y = 0.0f;
        game->player_moving = false;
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

void lok_game_toggle_emitter(lok_game *game)
{
    if (game != NULL) {
        game->beam_emitter_unlocked = !game->beam_emitter_unlocked;
    }
}

void lok_game_toggle_demo_damage(lok_game *game)
{
    if (game == NULL) {
        return;
    }
    game->vitality = game->vitality == game->maximum_vitality ?
                     game->maximum_vitality - 2 : game->maximum_vitality;
    game->hurt_animation_timer =
        game->vitality < game->maximum_vitality ?
        LOK_HURT_ANIMATION_SECONDS : 0.0f;
}

void lok_game_refill(lok_game *game)
{
    if (game == NULL) {
        return;
    }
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
               game->current_room >= lok_world_room_count ||
               !lok_game_room_visited(game, game->current_room) ||
               (game->world_flags &
                ~LOK_GAME_KNOWN_WORLD_FLAGS) != 0u ||
               game->sparks < 0 || game->circuit_keys < 0 ||
               !isfinite(game->notice_timer) ||
               game->notice_timer < 0.0f ||
               game->notice_timer > 1.8f ||
               !isfinite(game->item_raise_timer) ||
               game->item_raise_timer < 0.0f ||
               game->item_raise_timer > LOK_ITEM_RAISE_SECONDS ||
               (game->item_raise_timer > 0.0f &&
                (game->item_raise_kind < LOK_PICKUP_SALVAGED_RIFLE ||
                 game->item_raise_kind > LOK_PICKUP_BEAM_EMITTER)) ||
               (game->dialogue_active && game->shop_active) ||
               game->shop_selection < 0 ||
               game->shop_selection > 1 ||
               game->dialogue_portrait < 0 ||
               game->dialogue_portrait > 11) {
        message = "world progression state is invalid";
    } else if (!isfinite(game->player_x) || !isfinite(game->player_y)) {
        message = "player position is not finite";
    } else if (!lok_player_position_walkable(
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
