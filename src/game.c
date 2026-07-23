#include "legend_of_kilix.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define LOK_PLAYER_MARGIN 20.0f
#define LOK_PLAYER_SPEED 128.0f
#define LOK_LASER_SPEED 420.0f
#define LOK_ATTACK_COOLDOWN 0.18f
#define LOK_RIFLE_BUTT_DURATION 0.13f
#define LOK_MUZZLE_FLASH_DURATION 0.07f

static bool lok_room_point_walkable(float x, float y)
{
    kilix_world_grid grid;
    kilix_world_td_layout layout;
    kilix_world_cell cell;

    return kilix_world_grid_init(
               &grid, LOK_ROOM_COLUMNS, LOK_ROOM_ROWS, NULL,
               NULL, NULL, NULL) == KILIX_WORLD_OK &&
           kilix_world_td_layout_init(
               &layout, 0.0f, 0.0f,
               (float)LOK_TILE_SIZE, (float)LOK_TILE_SIZE) &&
           kilix_world_td_point_cell(
               &grid, &layout, x, y, &cell) == KILIX_WORLD_OK &&
           kilix_world_cell_walkable(&grid, cell);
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

void lok_game_init(lok_game *game)
{
    if (game == NULL) {
        return;
    }
    (void)memset(game, 0, sizeof *game);
    game->player_x = (float)LOK_ROOM_WIDTH * 0.5f;
    game->player_y = (float)LOK_ROOM_HEIGHT * 0.55f;
    game->maximum_vitality = 6;
    game->vitality = game->maximum_vitality;
    game->maximum_rifle_charge = 8;
    game->rifle_charge = game->maximum_rifle_charge;
    game->facing = LOK_DIRECTION_DOWN;
    game->beam_emitter_unlocked = true;
}

lok_attack_kind lok_game_try_attack(lok_game *game)
{
    float direction_x;
    float direction_y;

    if (game == NULL || game->attack_cooldown > 0.0f) {
        return LOK_ATTACK_NONE;
    }

    game->attack_cooldown = LOK_ATTACK_COOLDOWN;
    if (game->beam_emitter_unlocked &&
        game->vitality == game->maximum_vitality &&
        game->rifle_charge > 0) {
        lok_direction_vector(game->facing, &direction_x, &direction_y);
        game->rifle_charge -= 1;
        game->laser.x = game->player_x + direction_x * 22.0f;
        game->laser.y = game->player_y + direction_y * 22.0f;
        game->laser.velocity_x = direction_x * LOK_LASER_SPEED;
        game->laser.velocity_y = direction_y * LOK_LASER_SPEED;
        game->laser.active = true;
        game->muzzle_flash_timer = LOK_MUZZLE_FLASH_DURATION;
        game->attack_animation_timer =
            LOK_RIFLE_FIRE_ANIMATION_SECONDS;
        game->last_attack = LOK_ATTACK_LASER;
        return game->last_attack;
    }

    game->rifle_butt_timer = LOK_RIFLE_BUTT_DURATION;
    game->attack_animation_timer = LOK_RIFLE_BUTT_ANIMATION_SECONDS;
    game->last_attack = LOK_ATTACK_RIFLE_BUTT;
    return game->last_attack;
}

void lok_game_update(lok_game *game, const lok_input *input, float seconds)
{
    float previous_x;
    float previous_y;

    if (game == NULL || input == NULL || !isfinite(seconds) ||
        seconds <= 0.0f || seconds > 0.25f) {
        return;
    }
    previous_x = game->player_x;
    previous_y = game->player_y;

    game->attack_cooldown = lok_timer_advance(game->attack_cooldown, seconds);
    game->rifle_butt_timer = lok_timer_advance(game->rifle_butt_timer, seconds);
    game->muzzle_flash_timer = lok_timer_advance(game->muzzle_flash_timer,
                                                  seconds);
    game->attack_animation_timer = lok_timer_advance(
        game->attack_animation_timer, seconds);
    game->hurt_animation_timer = lok_timer_advance(
        game->hurt_animation_timer, seconds);
    game->player_moving = false;

    if (input->move_x < 0) {
        game->facing = LOK_DIRECTION_LEFT;
        game->player_x -= LOK_PLAYER_SPEED * seconds;
        game->player_moving = true;
    } else if (input->move_x > 0) {
        game->facing = LOK_DIRECTION_RIGHT;
        game->player_x += LOK_PLAYER_SPEED * seconds;
        game->player_moving = true;
    } else if (input->move_y < 0) {
        game->facing = LOK_DIRECTION_UP;
        game->player_y -= LOK_PLAYER_SPEED * seconds;
        game->player_moving = true;
    } else if (input->move_y > 0) {
        game->facing = LOK_DIRECTION_DOWN;
        game->player_y += LOK_PLAYER_SPEED * seconds;
        game->player_moving = true;
    }

    game->player_x = lok_clampf(game->player_x, LOK_PLAYER_MARGIN,
                                (float)LOK_ROOM_WIDTH - LOK_PLAYER_MARGIN);
    game->player_y = lok_clampf(game->player_y, LOK_PLAYER_MARGIN,
                                (float)LOK_ROOM_HEIGHT - LOK_PLAYER_MARGIN);
    if (!lok_room_point_walkable(game->player_x, game->player_y)) {
        game->player_x = previous_x;
        game->player_y = previous_y;
        game->player_moving = false;
    }

    if (input->attack_pressed) {
        (void)lok_game_try_attack(game);
    }

    if (game->laser.active) {
        game->laser.x += game->laser.velocity_x * seconds;
        game->laser.y += game->laser.velocity_y * seconds;
        if (game->laser.x < 0.0f || game->laser.x > (float)LOK_ROOM_WIDTH ||
            game->laser.y < 0.0f || game->laser.y > (float)LOK_ROOM_HEIGHT) {
            game->laser.active = false;
        }
    }

    game->simulation_tick += 1u;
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
}

bool lok_game_validate(const lok_game *game, char *error, size_t error_size)
{
    const char *message = NULL;

    if (LOK_ROOM_WIDTH != LOK_TILE_SIZE * LOK_ROOM_COLUMNS ||
        LOK_ROOM_HEIGHT != LOK_TILE_SIZE * LOK_ROOM_ROWS) {
        message = "logical room dimensions do not match the tile grid";
    } else if (game == NULL) {
        message = "game state is null";
    } else if (!isfinite(game->player_x) || !isfinite(game->player_y)) {
        message = "player position is not finite";
    } else if (!lok_room_point_walkable(game->player_x, game->player_y)) {
        message = "player position is outside the room grid";
    } else if (game->vitality < 0 ||
               game->vitality > game->maximum_vitality) {
        message = "vitality is outside its capacity";
    } else if (game->rifle_charge < 0 ||
               game->rifle_charge > game->maximum_rifle_charge) {
        message = "rifle charge is outside its capacity";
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
