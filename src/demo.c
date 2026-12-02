#include "demo.h"

#include <math.h>
#include <string.h>

typedef struct lok_demo_stage {
    const char *room;
    float seconds;
} lok_demo_stage;

static const lok_demo_stage lok_demo_stages[LOK_DEMO_STAGE_COUNT] = {
    {"embercross-west", 10.0f},
    {"mosswire-square", 6.0f},
    {"whitewire-bridge", 10.0f},
    {"null-keyworks", 10.0f},
    {"rootglass-foundry-boss", 14.0f},
    {"echo-mosswire-square", 10.0f},
};

const char *lok_demo_stage_room(size_t stage)
{
    return stage < LOK_DEMO_STAGE_COUNT ? lok_demo_stages[stage].room : NULL;
}

static uint32_t lok_demo_next(lok_demo *demo)
{
    uint32_t value = demo->seed != 0u ? demo->seed : UINT32_C(0x6d2b79f5);
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    demo->seed = value;
    return value;
}

static float lok_demo_unit(lok_demo *demo)
{
    return (float)(lok_demo_next(demo) >> 8) / 16777216.0f;
}

static void lok_demo_equip(lok_game *game)
{
    /* Everything the tour shows off, without touching any save. */
    game->world_flags |= (uint64_t)LOK_WORLD_FLAG_SALVAGED_RIFLE |
                         (uint64_t)LOK_WORLD_FLAG_BEAM_EMITTER |
                         (uint64_t)LOK_WORLD_FLAG_ECHO_SCANNER |
                         (uint64_t)LOK_WORLD_FLAG_CINDER_CHARGES |
                         (uint64_t)LOK_WORLD_FLAG_FORGE_PAWS |
                         (uint64_t)LOK_WORLD_FLAG_MAGLINE |
                         (uint64_t)LOK_WORLD_FLAG_HEARTH_PRISM |
                         (uint64_t)LOK_WORLD_FLAG_ARCSTEP_SOLES;
    game->beam_emitter_unlocked = true;
    game->maximum_vitality = 10;
    game->vitality = game->maximum_vitality;
    game->maximum_rifle_charge = 14;
    game->rifle_charge = game->maximum_rifle_charge;
    game->sparks = 240;
    game->selected_tool = LOK_TOOL_CINDER_CHARGES;
    /* Every story beat already seen, so no cinematic interrupts the tour. */
    game->story_events = UINT16_C(0x07ff);
}

static bool lok_demo_enter_stage(lok_demo *demo, lok_game *game)
{
    static const float spots[][2] = {
        {256.0f, 200.0f}, {256.0f, 260.0f}, {200.0f, 200.0f},
        {320.0f, 200.0f}, {256.0f, 140.0f}, {96.0f, 176.0f},
    };
    size_t room = lok_world_find_room(lok_demo_stages[demo->stage].room);
    size_t spot;
    if (room == SIZE_MAX) return false;
    for (spot = 0u; spot < sizeof spots / sizeof spots[0]; ++spot) {
        if (lok_game_enter_room(game, room, spots[spot][0], spots[spot][1]))
            break;
    }
    if (game->current_room != room) return false;
    game->notice[0] = '\0';
    game->notice_timer = 0.0f;
    demo->stage_time = 0.0f;
    demo->wander_time = 0.0f;
    demo->stuck_time = 0.0f;
    demo->escape_time = 0.0f;
    demo->last_x = game->player_x;
    demo->last_y = game->player_y;
    demo->alive_last = (int)game->enemy_count;
    demo->stages_entered += 1;
    return true;
}

bool lok_demo_start_at(lok_demo *demo, lok_game *game, size_t stage)
{
    if (demo == NULL || game == NULL || stage >= LOK_DEMO_STAGE_COUNT)
        return false;
    (void)memset(demo, 0, sizeof *demo);
    demo->seed = UINT32_C(0x4b1d5eed) ^ (uint32_t)(stage * 0x9e3779b9u);
    demo->stage = stage;
    lok_game_init(game);
    lok_demo_equip(game);
    demo->active = lok_demo_enter_stage(demo, game);
    return demo->active;
}

bool lok_demo_start(lok_demo *demo, lok_game *game)
{
    return lok_demo_start_at(demo, game, 0u);
}

static int lok_demo_nearest_enemy(const lok_game *game)
{
    size_t index;
    int best = -1;
    float best_distance = 1.0e9f;
    for (index = 0u; index < game->enemy_count; ++index) {
        const lok_enemy *enemy = &game->enemies[index];
        float dx;
        float dy;
        float distance;
        if (!enemy->alive) continue;
        dx = enemy->x - game->player_x;
        dy = enemy->y - game->player_y;
        distance = dx * dx + dy * dy;
        if (distance < best_distance) {
            best_distance = distance;
            best = (int)index;
        }
    }
    return best;
}

static bool lok_demo_facing(const lok_game *game, int move_x, int move_y)
{
    switch (game->facing) {
    case LOK_DIRECTION_LEFT: return move_x < 0;
    case LOK_DIRECTION_RIGHT: return move_x > 0;
    case LOK_DIRECTION_UP: return move_y < 0;
    case LOK_DIRECTION_DOWN:
    default: return move_y > 0;
    }
}

void lok_demo_pilot(lok_demo *demo, const lok_game *game, lok_input *input,
                    float seconds)
{
    int target;
    float moved;
    if (demo == NULL || game == NULL || input == NULL) return;
    (void)memset(input, 0, sizeof *input);
    if (!demo->active) return;
    if (game->dialogue_active || game->shop_active) {
        input->cinematic_cancel_pressed = true;
        return;
    }
    demo->attack_cooldown -= seconds;

    /* Unstick: if a push has not moved Kilix, try a side step. */
    moved = fabsf(game->player_x - demo->last_x) +
            fabsf(game->player_y - demo->last_y);
    demo->last_x = game->player_x;
    demo->last_y = game->player_y;
    if (demo->escape_time > 0.0f) {
        demo->escape_time -= seconds;
        input->move_x = demo->escape_x;
        input->move_y = demo->escape_y;
        return;
    }

    target = lok_demo_nearest_enemy(game);
    if (target >= 0) {
        const lok_enemy *enemy = &game->enemies[target];
        float aim_y = enemy->y - (enemy->boss ? 40.0f : 10.0f);
        float dx = enemy->x - game->player_x;
        float dy = aim_y - (game->player_y - 18.0f);
        float adx = fabsf(dx);
        float ady = fabsf(dy);
        int face_x = 0;
        int face_y = 0;
        bool aligned;
        float tolerance = enemy->boss ? 40.0f : 14.0f;
        if (adx <= tolerance) {
            face_y = dy < 0.0f ? -1 : 1;
            aligned = true;
        } else if (ady <= tolerance) {
            face_x = dx < 0.0f ? -1 : 1;
            aligned = true;
        } else {
            aligned = false;
        }
        if (aligned) {
            float distance = face_x != 0 ? adx : ady;
            if (!lok_demo_facing(game, face_x, face_y) || distance > 150.0f) {
                input->move_x = face_x;
                input->move_y = face_y;
            } else if (distance < 54.0f) {
                /* Too close for comfort: back off a step, still facing. */
                input->move_x = 0;
                input->move_y = 0;
            }
            if (lok_demo_facing(game, face_x, face_y) &&
                demo->attack_cooldown <= 0.0f) {
                input->attack_pressed = true;
                demo->attack_cooldown = 0.22f;
            }
        } else {
            /* Close the smaller gap first so a firing line opens soonest. */
            if (adx < ady) input->move_x = dx < 0.0f ? -1 : 1;
            else input->move_y = dy < 0.0f ? -1 : 1;
        }
        if (demo->stage_time > 3.0f && demo->attack_cooldown <= -2.5f &&
            lok_game_tool_unlocked(game, LOK_TOOL_CINDER_CHARGES)) {
            input->tool_pressed = true;
            demo->attack_cooldown = 0.4f;
        }
    } else {
        demo->wander_time -= seconds;
        if (demo->wander_time <= 0.0f) {
            demo->wander_x = 96.0f + lok_demo_unit(demo) *
                                     ((float)LOK_ROOM_WIDTH - 192.0f);
            demo->wander_y = 96.0f + lok_demo_unit(demo) *
                                     ((float)LOK_ROOM_HEIGHT - 176.0f);
            demo->wander_time = 1.4f + lok_demo_unit(demo);
        }
        {
            float dx = demo->wander_x - game->player_x;
            float dy = demo->wander_y - game->player_y;
            if (fabsf(dx) > 10.0f && fabsf(dx) >= fabsf(dy))
                input->move_x = dx < 0.0f ? -1 : 1;
            else if (fabsf(dy) > 10.0f)
                input->move_y = dy < 0.0f ? -1 : 1;
        }
    }

    if ((input->move_x != 0 || input->move_y != 0) && moved < 0.05f &&
        game->movement_lock_timer <= 0.0f) {
        demo->stuck_time += seconds;
        if (demo->stuck_time > 0.35f) {
            bool flip = (lok_demo_next(demo) & 1u) != 0u;
            demo->stuck_time = 0.0f;
            demo->escape_time = 0.45f;
            if (input->move_x != 0) {
                demo->escape_x = 0;
                demo->escape_y = flip ? 1 : -1;
            } else {
                demo->escape_x = flip ? 1 : -1;
                demo->escape_y = 0;
            }
            demo->wander_time = 0.0f;
        }
    } else {
        demo->stuck_time = 0.0f;
    }
}

bool lok_demo_advance(lok_demo *demo, lok_game *game, float seconds)
{
    size_t index;
    int alive = 0;
    if (demo == NULL || game == NULL || !demo->active) return false;
    demo->stage_time += seconds;
    demo->total_time += seconds;
    /* The tour is a showcase, not a challenge: Kilix never goes down. */
    game->vitality = game->maximum_vitality;
    game->knockout_timer = 0.0f;
    if (game->rifle_charge < game->maximum_rifle_charge / 2)
        game->rifle_charge = game->maximum_rifle_charge;
    game->minigame_kind = LOK_MINIGAME_NONE;
    game->transit_active = false;
    game->inventory_active = false;
    for (index = 0u; index < game->enemy_count; ++index)
        if (game->enemies[index].alive) ++alive;
    if (alive < demo->alive_last) demo->defeated += demo->alive_last - alive;
    demo->alive_last = alive;
    if (demo->stage_time >= lok_demo_stages[demo->stage].seconds ||
        (alive == 0 && game->enemy_count > 0u &&
         demo->stage_time > 2.5f &&
         demo->stage_time >= lok_demo_stages[demo->stage].seconds * 0.5f)) {
        demo->stage += 1u;
        if (demo->stage >= LOK_DEMO_STAGE_COUNT) {
            demo->active = false;
            return false;
        }
        if (!lok_demo_enter_stage(demo, game)) {
            demo->active = false;
            return false;
        }
    }
    return true;
}
