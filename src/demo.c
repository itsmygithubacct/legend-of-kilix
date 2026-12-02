#include "demo.h"

#include <math.h>
#include <stdlib.h>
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

/* ------------------------------------------------------------------ */
/* Grid navigation for the pilot                                        */
/* ------------------------------------------------------------------ */

#define LOK_DEMO_CELLS (LOK_ROOM_COLUMNS * LOK_ROOM_ROWS)

typedef struct lok_demo_grid {
    bool open[LOK_DEMO_CELLS];
    int distance[LOK_DEMO_CELLS];
    int parent[LOK_DEMO_CELLS];
} lok_demo_grid;

static int lok_demo_cell(int column, int row)
{
    return row * LOK_ROOM_COLUMNS + column;
}

static bool lok_demo_box_hits_cell(float left, float top, float right,
                                   float bottom, int column, int row)
{
    /* The cell's middle, where Kilix's feet stand when he is "on" it. */
    float cell_left = (float)(column * LOK_TILE_SIZE) + 6.0f;
    float cell_top = (float)(row * LOK_TILE_SIZE) + 6.0f;
    float cell_right = cell_left + (float)LOK_TILE_SIZE - 12.0f;
    float cell_bottom = cell_top + (float)LOK_TILE_SIZE - 12.0f;
    return left < cell_right && right > cell_left && top < cell_bottom &&
           bottom > cell_top;
}

static void lok_demo_build_grid(lok_demo_grid *grid, const lok_game *game)
{
    const lok_world_room *room = lok_world_room_at(game->current_room);
    const lok_world_prop *props = NULL;
    size_t prop_count = 0u;
    int column;
    int row;
    size_t index;
    if (room != NULL) props = lok_world_room_props(room, &prop_count);
    for (row = 0; row < LOK_ROOM_ROWS; ++row) {
        for (column = 0; column < LOK_ROOM_COLUMNS; ++column) {
            bool open = room != NULL && column > 0 && row > 0 &&
                        column < LOK_ROOM_COLUMNS - 1 &&
                        row < LOK_ROOM_ROWS - 1 &&
                        lok_world_cell_walkable(room, column, row,
                                                game->world_flags);
            for (index = 0u; open && index < prop_count; ++index) {
                const lok_world_prop *prop = &props[index];
                if (prop->collision_half_width <= 0.0f ||
                    prop->collision_height <= 0.0f)
                    continue;
                if (lok_demo_box_hits_cell(
                        prop->x - prop->collision_half_width,
                        prop->y - prop->collision_height,
                        prop->x + prop->collision_half_width, prop->y,
                        column, row))
                    open = false;
            }
            for (index = 0u; open && room != NULL && index < room->npc_count;
                 ++index) {
                if (lok_demo_box_hits_cell(room->npcs[index].x - 14.0f,
                                           room->npcs[index].y - 14.0f,
                                           room->npcs[index].x + 14.0f,
                                           room->npcs[index].y, column, row))
                    open = false;
            }
            grid->open[lok_demo_cell(column, row)] = open;
            grid->distance[lok_demo_cell(column, row)] = -1;
            grid->parent[lok_demo_cell(column, row)] = -1;
        }
    }
}

static void lok_demo_flood(lok_demo_grid *grid, int start)
{
    int queue[LOK_DEMO_CELLS];
    int head = 0;
    int tail = 0;
    static const int steps[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    if (start < 0 || start >= LOK_DEMO_CELLS) return;
    grid->distance[start] = 0;
    queue[tail++] = start;
    while (head < tail) {
        int cell = queue[head++];
        int column = cell % LOK_ROOM_COLUMNS;
        int row = cell / LOK_ROOM_COLUMNS;
        int step;
        for (step = 0; step < 4; ++step) {
            int next_column = column + steps[step][0];
            int next_row = row + steps[step][1];
            int next;
            if (next_column < 0 || next_row < 0 ||
                next_column >= LOK_ROOM_COLUMNS ||
                next_row >= LOK_ROOM_ROWS)
                continue;
            next = lok_demo_cell(next_column, next_row);
            if (!grid->open[next] || grid->distance[next] >= 0) continue;
            grid->distance[next] = grid->distance[cell] + 1;
            grid->parent[next] = cell;
            queue[tail++] = next;
        }
    }
}

/* Lasers stop only on solid tiles; nothing else breaks a firing line. */
static bool lok_demo_line_clear(const lok_game *game, int column, int row,
                                int target_column, int target_row)
{
    const lok_world_room *room = lok_world_room_at(game->current_room);
    int step_column = target_column > column ? 1 :
                      target_column < column ? -1 : 0;
    int step_row = target_row > row ? 1 : target_row < row ? -1 : 0;
    if (room == NULL) return false;
    while (column != target_column || row != target_row) {
        column += step_column;
        row += step_row;
        if (column == target_column && row == target_row) break;
        if (lok_world_cell_collision(room, column, row) ==
            LOK_COLLISION_SOLID)
            return false;
    }
    return true;
}

/* The first step along the flood from Kilix toward goal. */
static int lok_demo_first_step(const lok_demo_grid *grid, int start, int goal)
{
    int cell = goal;
    int guard = 0;
    while (cell >= 0 && grid->parent[cell] != start && cell != start &&
           guard++ < LOK_DEMO_CELLS)
        cell = grid->parent[cell];
    return cell;
}

static void lok_demo_steer(const lok_game *game, float x, float y,
                           lok_input *input)
{
    float dx = x - game->player_x;
    float dy = y - game->player_y;
    if (fabsf(dx) < 3.0f && fabsf(dy) < 3.0f) return;
    if (fabsf(dx) >= fabsf(dy)) input->move_x = dx < 0.0f ? -1 : 1;
    else input->move_y = dy < 0.0f ? -1 : 1;
}

static void lok_demo_walk_to(const lok_demo_grid *grid, const lok_game *game,
                             int start, int goal, lok_input *input)
{
    int step = lok_demo_first_step(grid, start, goal);
    float x;
    float y;
    if (step < 0) return;
    if (step == start) step = goal;
    x = (float)((step % LOK_ROOM_COLUMNS) * LOK_TILE_SIZE) +
        (float)LOK_TILE_SIZE * 0.5f;
    y = (float)((step / LOK_ROOM_COLUMNS) * LOK_TILE_SIZE) +
        (float)LOK_TILE_SIZE * 0.5f + 8.0f;
    lok_demo_steer(game, x, y, input);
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

static lok_direction lok_demo_direction(int dx, int dy)
{
    if (dx < 0) return LOK_DIRECTION_LEFT;
    if (dx > 0) return LOK_DIRECTION_RIGHT;
    if (dy < 0) return LOK_DIRECTION_UP;
    return LOK_DIRECTION_DOWN;
}

/*
 * Fight: find the nearest floor cell with a clear straight line to the
 * target, walk there along the flood, square up on the firing axis, face
 * the target and fire. Re-planned every tick, so a target that moves is
 * simply followed.
 */
static void lok_demo_fight(lok_demo *demo, const lok_game *game,
                           const lok_demo_grid *grid, int start,
                           const lok_enemy *enemy, lok_input *input)
{
    /* The game scores laser hits around feet-20 for every body. */
    float chest_y = enemy->y - 20.0f;
    int target_column = (int)(enemy->x / (float)LOK_TILE_SIZE);
    int target_row = (int)((chest_y + 17.0f) / (float)LOK_TILE_SIZE);
    int best = -1;
    int best_score = 1 << 30;
    int column;
    int row;
    int reach = enemy->boss ? 2 : 1;
    if (target_column < 0) target_column = 0;
    if (target_column >= LOK_ROOM_COLUMNS) target_column = LOK_ROOM_COLUMNS - 1;
    if (target_row < 0) target_row = 0;
    if (target_row >= LOK_ROOM_ROWS) target_row = LOK_ROOM_ROWS - 1;
    for (row = 0; row < LOK_ROOM_ROWS; ++row) {
        for (column = 0; column < LOK_ROOM_COLUMNS; ++column) {
            int cell = lok_demo_cell(column, row);
            int span;
            int score;
            bool horizontal = abs(row - target_row) <= reach - 1 &&
                              column != target_column;
            bool vertical = abs(column - target_column) <= reach - 1 &&
                            row != target_row;
            if (grid->distance[cell] < 0 || (!horizontal && !vertical))
                continue;
            span = horizontal ? abs(column - target_column) :
                                abs(row - target_row);
            if (span < 2 + reach - 1 || span > 7) continue;
            if (!lok_demo_line_clear(game, column,
                                     horizontal ? target_row : row,
                                     horizontal ? target_column : column,
                                     target_row))
                continue;
            /* Close in, but keep a little standoff. */
            score = grid->distance[cell] * 4 + abs(span - 3);
            if (score < best_score) {
                best_score = score;
                best = cell;
            }
        }
    }
    if (best < 0) {
        /* No line anywhere reachable: walk toward it and swing. */
        lok_demo_steer(game, enemy->x, enemy->y + 24.0f, input);
        if (demo->attack_cooldown <= 0.0f) {
            input->attack_pressed = true;
            demo->attack_cooldown = 0.3f;
        }
        return;
    }
    if (best != start) {
        lok_demo_walk_to(grid, game, start, best, input);
        return;
    }
    {
        int best_column = best % LOK_ROOM_COLUMNS;
        int best_row = best / LOK_ROOM_COLUMNS;
        bool horizontal = best_column != target_column &&
                          abs(best_row - target_row) <= reach - 1;
        int face_x = horizontal ? (target_column > best_column ? 1 : -1) : 0;
        int face_y = horizontal ? 0 : (target_row > best_row ? 1 : -1);
        /* Square up: laser leaves at y-17 and hits within 25 of chest. */
        float error = horizontal ? (game->player_y - 17.0f) - chest_y :
                                   game->player_x - enemy->x;
        bool moved = fabsf(game->player_x - demo->last_x) +
                     fabsf(game->player_y - demo->last_y) > 0.05f;
        demo->last_x = game->player_x;
        demo->last_y = game->player_y;
        demo->stuck_time = moved ? 0.0f : demo->stuck_time + 1.0f / 60.0f;
        if (fabsf(error) > 18.0f && demo->stuck_time < 0.3f) {
            if (horizontal) input->move_y = error > 0.0f ? -1 : 1;
            else input->move_x = error > 0.0f ? -1 : 1;
            return;
        }
        if (game->facing != lok_demo_direction(face_x, face_y)) {
            input->move_x = face_x;
            input->move_y = face_y;
            return;
        }
        if (demo->attack_cooldown <= 0.0f) {
            input->attack_pressed = true;
            demo->attack_cooldown = 0.2f;
        }
        if (demo->stage_time > 2.0f && demo->attack_cooldown <= -1.5f &&
            lok_game_tool_unlocked(game, LOK_TOOL_CINDER_CHARGES)) {
            input->tool_pressed = true;
            demo->attack_cooldown = 0.4f;
        }
    }
}

void lok_demo_pilot(lok_demo *demo, const lok_game *game, lok_input *input,
                    float seconds)
{
    static lok_demo_grid grid;
    int target;
    int start;
    int column;
    int row;
    if (demo == NULL || game == NULL || input == NULL) return;
    (void)memset(input, 0, sizeof *input);
    if (!demo->active) return;
    if (game->dialogue_active || game->shop_active) {
        input->cinematic_cancel_pressed = true;
        return;
    }
    demo->attack_cooldown -= seconds;
    lok_demo_build_grid(&grid, game);
    column = (int)(game->player_x / (float)LOK_TILE_SIZE);
    row = (int)((game->player_y - 1.0f) / (float)LOK_TILE_SIZE);
    if (column < 0) column = 0;
    if (column >= LOK_ROOM_COLUMNS) column = LOK_ROOM_COLUMNS - 1;
    if (row < 0) row = 0;
    if (row >= LOK_ROOM_ROWS) row = LOK_ROOM_ROWS - 1;
    start = lok_demo_cell(column, row);
    grid.open[start] = true;
    lok_demo_flood(&grid, start);

    target = lok_demo_nearest_enemy(game);
    if (target >= 0) {
        lok_demo_fight(demo, game, &grid, start, &game->enemies[target],
                       input);
        return;
    }
    /* Nothing to fight: stroll between open cells across the room. */
    demo->wander_time -= seconds;
    if (demo->wander_time <= 0.0f ||
        grid.distance[lok_demo_cell((int)demo->wander_x,
                                    (int)demo->wander_y)] < 0) {
        int attempt;
        for (attempt = 0; attempt < 32; ++attempt) {
            int pick = (int)(lok_demo_next(demo) % (uint32_t)LOK_DEMO_CELLS);
            if (grid.distance[pick] >= 3) {
                demo->wander_x = (float)(pick % LOK_ROOM_COLUMNS);
                demo->wander_y = (float)(pick / LOK_ROOM_COLUMNS);
                break;
            }
        }
        demo->wander_time = 2.4f + lok_demo_unit(demo) * 1.5f;
    }
    {
        int goal = lok_demo_cell((int)demo->wander_x, (int)demo->wander_y);
        if (grid.distance[goal] > 0)
            lok_demo_walk_to(&grid, game, start, goal, input);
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
