#include "legend_of_kilix.h"

#include "assets.h"
#include "kilix_ui.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LOK_HUD_LOGICAL_HEIGHT 48.0f
#define LOK_PLAYER_CELL 64
#define LOK_PLAYER_COLUMNS 16
#define LOK_TILE_ATLAS_COLUMNS 8
#define LOK_RIFLE_SOURCE_HEIGHT 44
#define LOK_RIFLE_RENDER_WIDTH 93
#define LOK_RIFLE_RENDER_HEIGHT 64
#define LOK_MAX_SCENE_SPRITES 64

typedef enum lok_scene_sprite_kind {
    LOK_SCENE_PROP = 0,
    LOK_SCENE_NPC = 1,
    LOK_SCENE_ENEMY = 2,
    LOK_SCENE_PICKUP = 3,
    LOK_SCENE_PLAYER = 4
} lok_scene_sprite_kind;

typedef struct lok_scene_sprite {
    lok_scene_sprite_kind kind;
    int index;
    int actor_index;
    float x;
    float y;
} lok_scene_sprite;

static void lok_draw_interaction_overlay(
    lok_renderer *renderer, const lok_game *game);

static int lok_hud_height_for_frame(int width, int height)
{
    float width_scale = (float)width / (float)LOK_ROOM_WIDTH;
    float height_scale = (float)height /
                         ((float)LOK_ROOM_HEIGHT + LOK_HUD_LOGICAL_HEIGHT);
    float scale = width_scale < height_scale ? width_scale : height_scale;
    int hud_height;

    if (scale >= 2.0f) {
        scale = floorf(scale);
    }
    if (scale < 0.5f) {
        scale = 0.5f;
    }
    hud_height = (int)lroundf(LOK_HUD_LOGICAL_HEIGHT * scale);
    if (hud_height < 24) {
        hud_height = 24;
    }
    if (hud_height > height - 64) {
        hud_height = height - 64;
    }
    return hud_height;
}

static bool lok_renderer_configure_view(lok_renderer *renderer)
{
    ki_td_fit_spec fit;
    int world_height;

    renderer->hud_height = lok_hud_height_for_frame(renderer->width,
                                                     renderer->height);
    world_height = renderer->height - renderer->hud_height;
    if (world_height <= 0 ||
        !ki_td_fit_spec_init(&fit, LOK_ROOM_WIDTH, LOK_ROOM_HEIGHT,
                             renderer->width, renderer->height)) {
        return false;
    }

    fit.fit_bounds = (ki_td_rect){0, renderer->hud_height, renderer->width,
                                  world_height};
    fit.align_bounds = fit.fit_bounds;
    fit.scale_policy = KI_TD_SCALE_PIXEL_ART;
    fit.minimum_scale = 0.5f;
    fit.integer_scale_threshold = 2.0f;
    fit.clamp_origin_x = true;
    fit.clamp_origin_y = true;
    return ki_td_view_fit(&renderer->world_view, &fit);
}

bool lok_renderer_init(lok_renderer *renderer, int width, int height)
{
    if (renderer == NULL || width <= 0 || height <= 0) {
        return false;
    }
    (void)memset(renderer, 0, sizeof *renderer);
    renderer->assets = calloc(1u, sizeof *renderer->assets);
    if (renderer->assets == NULL ||
        !lok_runtime_assets_load(renderer->assets, renderer->asset_error,
                                 sizeof renderer->asset_error)) {
        free(renderer->assets);
        renderer->assets = NULL;
        return false;
    }
    if (!ki_td_soft_renderer_init(&renderer->backend, width, height)) {
        lok_runtime_assets_destroy(renderer->assets);
        free(renderer->assets);
        renderer->assets = NULL;
        return false;
    }
    renderer->width = width;
    renderer->height = height;
    if (!lok_renderer_configure_view(renderer)) {
        ki_td_soft_renderer_destroy(&renderer->backend);
        lok_runtime_assets_destroy(renderer->assets);
        free(renderer->assets);
        renderer->assets = NULL;
        (void)memset(renderer, 0, sizeof *renderer);
        return false;
    }
    return true;
}

bool lok_renderer_resize(lok_renderer *renderer, int width, int height)
{
    if (renderer == NULL || width <= 0 || height <= 0 ||
        !ki_td_soft_renderer_resize(&renderer->backend, width, height)) {
        return false;
    }
    renderer->width = width;
    renderer->height = height;
    return lok_renderer_configure_view(renderer);
}

void lok_renderer_destroy(lok_renderer *renderer)
{
    if (renderer == NULL) {
        return;
    }
    lok_runtime_assets_destroy(renderer->assets);
    free(renderer->assets);
    ki_td_soft_renderer_destroy(&renderer->backend);
    (void)memset(renderer, 0, sizeof *renderer);
}

bool lok_renderer_assets_ready(const lok_renderer *renderer)
{
    return renderer != NULL && renderer->assets != NULL &&
           renderer->assets->ready;
}

const char *lok_renderer_asset_error(const lok_renderer *renderer)
{
    if (renderer == NULL) {
        return "renderer is null";
    }
    return renderer->asset_error;
}

static ki_td_view lok_hud_view(const lok_renderer *renderer)
{
    ki_td_view view = renderer->world_view;
    int logical_height = (int)LOK_HUD_LOGICAL_HEIGHT;
    int scaled_height = (int)lroundf(
        (float)logical_height * renderer->world_view.scale);

    view.logical_height = logical_height;
    view.origin_y = (renderer->hud_height - scaled_height) / 2;
    view.offset_x = 0;
    view.offset_y = 0;
    return view;
}

static ki_td_rgba8 lok_atlas_cell(const lok_rgba_asset *asset,
                                  int cell_width, int cell_height, int index,
                                  int columns)
{
    if (index < 0 || columns <= 0) {
        ki_td_rgba8 empty = {0};
        return empty;
    }
    return lok_rgba_asset_cell(asset, cell_width, cell_height,
                               index % columns, index / columns);
}

static void lok_draw_cell(lok_renderer *renderer, const ki_td_view *view,
                          const lok_rgba_asset *asset, int cell_width,
                          int cell_height, int index, int columns, float x,
                          float y, float alpha)
{
    ki_td_rgba8 cell = lok_atlas_cell(asset, cell_width, cell_height, index,
                                      columns);

    ki_td_soft_rgba_pixel_art(&renderer->backend, view, x, y, &cell, alpha);
}

static void lok_draw_foot_sprite(lok_renderer *renderer,
                                 const lok_rgba_asset *asset, int index,
                                 int columns, float foot_x, float foot_y,
                                 float alpha)
{
    ki_td_soft_fill_ellipse(&renderer->backend, &renderer->world_view,
                            foot_x, foot_y - 3.0f, 17.0f, 6.0f,
                            0x081117u, 0.32f);
    lok_draw_cell(renderer, &renderer->world_view, asset, 64, 64, index,
                  columns, foot_x - 32.0f, foot_y - 60.0f, alpha);
}

static void lok_draw_hud(lok_renderer *renderer, const lok_game *game)
{
    ki_td_view view = lok_hud_view(renderer);
    kilix_ui_style style;
    sr_canvas *canvas;
    const char *hint;
    uint32_t hint_color;
    int hint_scale;
    char room_label[96];
    char inventory_label[32];
    const lok_world_room *room =
        lok_world_room_at(game->current_room);

    ki_td_soft_fill_rect_px(&renderer->backend, 0.0f, 0.0f,
                            (float)renderer->width,
                            (float)renderer->hud_height, 0x0d141cu, 1.0f);
    kilix_ui_style_init(&style);
    style.panel_color = 0x0d141cu;
    style.border_color = 0xe77c29u;
    style.text_color = 0xf4ead5u;
    style.muted_color = 0x4a4f57u;
    style.accent_color = 0xe77c29u;
    style.meter_color = 0xff8b2fu;
    style.panel_alpha = 1.0f;
    kilix_ui_draw_panel(&renderer->backend, &view,
                        (ki_td_rect){0, 0, LOK_ROOM_WIDTH,
                                     (int)LOK_HUD_LOGICAL_HEIGHT},
                        &style, NULL);

    lok_draw_cell(renderer, &view, &renderer->assets->items, 32, 32, 40, 8,
                  8.0f, 8.0f, 1.0f);
    kilix_ui_draw_meter(&renderer->backend, &view,
                        (ki_td_rect){48, 19, 150, 11}, &style,
                        (float)game->vitality,
                        (float)game->maximum_vitality, NULL);

    lok_draw_cell(renderer, &view, &renderer->assets->items, 32, 32, 1, 8,
                  288.0f, 8.0f,
                  game->beam_emitter_unlocked ? 1.0f : 0.35f);
    ki_td_soft_fill_circle(&renderer->backend, &view, 320.0f, 24.0f, 4.0f,
                           lok_game_can_fire_laser(game) ? 0x69f7b2u :
                           (game->beam_emitter_unlocked ? 0xffb347u :
                                                        0x4a4f57u),
                           1.0f);

    lok_draw_cell(renderer, &view, &renderer->assets->items, 32, 32, 41, 8,
                  336.0f, 8.0f, 1.0f);
    style.border_color = 0x2c798bu;
    style.meter_color = 0x66eaffu;
    kilix_ui_draw_meter(&renderer->backend, &view,
                        (ki_td_rect){376, 19, 112, 11}, &style,
                        (float)game->rifle_charge,
                        (float)game->maximum_rifle_charge, NULL);

    canvas = ki_td_soft_canvas(&renderer->backend);
    if (game->notice_timer > 0.0f && game->notice[0] != '\0') {
        hint = game->notice;
        hint_color = UINT32_C(0xffd37a);
    } else if (game->knockout_timer > 0.0f) {
        hint = "KNOCKED DOWN  RECOVERING";
        hint_color = UINT32_C(0xff8b57);
    } else if (game->enemy_attack_actor >= 0 &&
               !game->enemy_attack_landed) {
        hint = lok_game_enemy_is_ranged(
                   game, game->enemy_attack_actor) ?
               "DODGE!  HOSTILE SHOT LOCKED" :
               "DODGE!  HOSTILE STRIKE";
        hint_color = UINT32_C(0xff726f);
    } else if (game->encounter_cleared) {
        hint = "ROOM CLEAR";
        hint_color = UINT32_C(0x69f7b2);
    } else if (lok_game_can_fire_laser(game)) {
        hint = "Z  CARDINAL LASER";
        hint_color = UINT32_C(0x69f7b2);
    } else {
        hint = "Z  RIFLE BUTT";
        hint_color = UINT32_C(0xffb347);
    }
    hint_scale = view.scale >= 1.85f ? 2 : 1;
    sr_text_shadow(
        canvas, (float)ki_td_screen_x(&view, 204.0f),
        (float)ki_td_screen_y(&view, 30.0f), hint,
        hint_color, 1.0f, hint_scale);
    (void)snprintf(room_label, sizeof room_label, "%s",
                   room != NULL ? room->id : "unknown-room");
    (void)snprintf(inventory_label, sizeof inventory_label,
                   "SPARKS %d  KEYS %d", game->sparks,
                   game->circuit_keys);
    sr_text_shadow(
        canvas, (float)ki_td_screen_x(&view, 8.0f),
        (float)ki_td_screen_y(&view, 40.0f), room_label,
        UINT32_C(0x9bb6bd), 1.0f, 1);
    sr_text_shadow(
        canvas, (float)ki_td_screen_x(&view, 204.0f),
        (float)ki_td_screen_y(&view, 12.0f), inventory_label,
        UINT32_C(0xf4ead5), 1.0f, 1);
}

static int lok_room_tile_index(const lok_world_room *room,
                               int column, int row)
{
    bool border = row == 0 || row == LOK_ROOM_ROWS - 1 ||
                  column == 0 || column == LOK_ROOM_COLUMNS - 1;
    bool vertical_path = column == 7 || column == 8;
    bool horizontal_path = row == 5;
    bool plaza = row >= 4 && row <= 6 && column >= 6 && column <= 9;

    if (room != NULL && room->kind == LOK_WORLD_CAVE) {
        if (border) return (column + row) % 3 == 0 ? 19 : 16;
        if (horizontal_path || vertical_path) return 25;
        return (column + row) % 5 == 0 ? 20 : 17;
    }
    if (room != NULL && room->kind == LOK_WORLD_LAIR) {
        if (border) return (column + row) % 4 == 0 ? 36 : 11;
        if (plaza) return room->boss ? 46 : 27;
        if (horizontal_path || vertical_path) return 28;
        return (column * 3 + row) % 7 == 0 ? 34 : 26;
    }
    if (room != NULL && room->kind == LOK_WORLD_SETTLEMENT) {
        if (plaza || vertical_path || horizontal_path) return 5;
        if (border) return (column + row) % 2 == 0 ? 40 : 35;
        return (column + row) % 4 == 0 ? 34 : 32;
    }
    if (plaza) {
        return 5;
    }
    if (vertical_path || horizontal_path) {
        return 2;
    }
    if (border) {
        return (column + row) % 3 == 0 ? 7 : 0;
    }
    return (column + row) % 4 == 0 ? 1 : 0;
}

static void lok_draw_room_tiles(lok_renderer *renderer,
                                const lok_game *game)
{
    ki_td_cell_bounds visible = {
        0, 0, LOK_ROOM_COLUMNS, LOK_ROOM_ROWS
    };
    int row;
    int column;
    const lok_world_room *room =
        lok_world_room_at(game->current_room);
    const lok_rgba_asset *tiles =
        room != NULL &&
        (room->kind == LOK_WORLD_CAVE ||
         room->kind == LOK_WORLD_LAIR) ?
        &renderer->assets->interiors_tiles :
        &renderer->assets->hearthside_tiles;

    (void)ki_td_view_visible_cells(
        &renderer->world_view,
        (ki_td_rect){
            0, renderer->hud_height, renderer->width,
            renderer->height - renderer->hud_height
        },
        0.0f, 0.0f, LOK_TILE_SIZE, LOK_TILE_SIZE,
        LOK_ROOM_COLUMNS, LOK_ROOM_ROWS, 1, &visible);
    for (row = visible.first_row;
         row < visible.first_row + visible.row_count; ++row) {
        for (column = visible.first_column;
             column < visible.first_column + visible.column_count; ++column) {
            int index = lok_room_tile_index(room, column, row);
            lok_draw_cell(
                renderer, &renderer->world_view,
                tiles, LOK_TILE_SIZE,
                LOK_TILE_SIZE, index, LOK_TILE_ATLAS_COLUMNS,
                (float)(column * LOK_TILE_SIZE),
                (float)(row * LOK_TILE_SIZE), 1.0f);
        }
    }
}

static void lok_enemy_render_position(const lok_game *game, int enemy_index,
                                      float *x, float *y)
{
    float dx;
    float dy;
    float length;
    float movement;

    if (!lok_game_enemy_position(game, enemy_index, x, y) ||
        game->enemy_attack_actor != enemy_index) {
        if (enemy_index == 0)
            *y -= (float)((game->simulation_tick / 10u) & 1u) * 2.0f;
        return;
    }

    dx = game->enemy_attack_target_x - *x;
    dy = game->enemy_attack_target_y - (*y - 24.0f);
    length = sqrtf(dx * dx + dy * dy);
    if (length < 0.001f) length = 1.0f;
    if (lok_game_enemy_is_ranged(game, enemy_index)) {
        if (game->enemy_attack_landed) {
            *x -= dx / length * 4.0f;
            *y -= dy / length * 4.0f;
        } else {
            *y -= 2.0f;
        }
        return;
    }

    if (game->enemy_attack_timer > LOK_ENEMY_ATTACK_IMPACT_SECONDS) {
        movement = (LOK_ENEMY_ATTACK_SECONDS -
                    game->enemy_attack_timer) /
                   (LOK_ENEMY_ATTACK_SECONDS -
                    LOK_ENEMY_ATTACK_IMPACT_SECONDS);
    } else {
        movement = game->enemy_attack_timer /
                   LOK_ENEMY_ATTACK_IMPACT_SECONDS;
    }
    if (movement < 0.0f) movement = 0.0f;
    if (movement > 1.0f) movement = 1.0f;
    *x += dx / length * 22.0f * movement;
    *y += dy / length * 22.0f * movement;
}

static size_t lok_collect_room_sprites(lok_scene_sprite *sprites,
                                       size_t capacity,
                                       const lok_game *game)
{
    static const lok_scene_sprite overworld_props[] = {
        {LOK_SCENE_PROP, 18, -1, 54.0f, 112.0f},
        {LOK_SCENE_PROP, 18, -1, 458.0f, 112.0f},
        {LOK_SCENE_PROP, 6, -1, 256.0f, 105.0f},
        {LOK_SCENE_PROP, 12, -1, 82.0f, 184.0f},
        {LOK_SCENE_PROP, 30, -1, 448.0f, 190.0f},
        {LOK_SCENE_PROP, 19, -1, 50.0f, 303.0f},
        {LOK_SCENE_PROP, 14, -1, 118.0f, 304.0f},
        {LOK_SCENE_PROP, 15, -1, 414.0f, 300.0f},
        {LOK_SCENE_PROP, 16, -1, 470.0f, 304.0f}
    };
    static const lok_scene_sprite settlement_props[] = {
        {LOK_SCENE_PROP, 13, -1, 256.0f, 94.0f},
        {LOK_SCENE_PROP, 14, -1, 256.0f, 184.0f},
        {LOK_SCENE_PROP, 15, -1, 82.0f, 266.0f},
        {LOK_SCENE_PROP, 16, -1, 430.0f, 276.0f}
    };
    static const lok_scene_sprite cave_props[] = {
        {LOK_SCENE_PROP, 21, -1, 82.0f, 118.0f},
        {LOK_SCENE_PROP, 22, -1, 430.0f, 118.0f},
        {LOK_SCENE_PROP, 23, -1, 82.0f, 294.0f},
        {LOK_SCENE_PROP, 21, -1, 430.0f, 294.0f}
    };
    const lok_world_room *room =
        lok_world_room_at(game->current_room);
    const lok_scene_sprite *room_props = overworld_props;
    size_t prop_count =
        sizeof overworld_props / sizeof overworld_props[0];
    size_t count = 0u;
    size_t index;

    if (sprites == NULL || game == NULL || room == NULL) {
        return 0u;
    }
    if (room->kind == LOK_WORLD_SETTLEMENT) {
        room_props = settlement_props;
        prop_count =
            sizeof settlement_props / sizeof settlement_props[0];
    } else if (room->kind == LOK_WORLD_CAVE ||
               room->kind == LOK_WORLD_LAIR) {
        room_props = cave_props;
        prop_count = sizeof cave_props / sizeof cave_props[0];
    }
    if (capacity < prop_count + room->npc_count +
                   room->pickup_count + game->enemy_count + 1u)
        return 0u;
    for (index = 0u; index < prop_count; ++index)
        sprites[count++] = room_props[index];
    for (index = 0u; index < room->npc_count; ++index) {
        sprites[count++] = (lok_scene_sprite){
            LOK_SCENE_NPC, room->npcs[index].atlas_index, -1,
            room->npcs[index].x, room->npcs[index].y
        };
    }
    for (index = 0u; index < room->pickup_count; ++index) {
        const lok_world_pickup *pickup = &room->pickups[index];
        int atlas_index;
        if (lok_game_pickup_collected(game, pickup->state_index))
            continue;
        switch (pickup->kind) {
        case LOK_PICKUP_SALVAGED_RIFLE: atlas_index = 0; break;
        case LOK_PICKUP_BEAM_EMITTER: atlas_index = 1; break;
        case LOK_PICKUP_ECHO_SCANNER: atlas_index = 16; break;
        case LOK_PICKUP_CIRCUIT_KEY: atlas_index = 24; break;
        case LOK_PICKUP_SPARKS: atlas_index = 34; break;
        case LOK_PICKUP_CHARGE: atlas_index = 41; break;
        case LOK_PICKUP_HEALTH: atlas_index = 40; break;
        default: atlas_index = 34; break;
        }
        sprites[count++] = (lok_scene_sprite){
            LOK_SCENE_PICKUP, atlas_index, -1,
            pickup->x, pickup->y
        };
    }
    for (index = 0u; index < game->enemy_count; ++index) {
        float x;
        float y;
        if (!lok_game_enemy_alive(game, (int)index)) continue;
        lok_enemy_render_position(game, (int)index, &x, &y);
        sprites[count] = (lok_scene_sprite){
            LOK_SCENE_ENEMY, game->enemies[index].atlas_index,
            (int)index, x, y
        };
        count += 1u;
    }
    sprites[count] = (lok_scene_sprite){
        LOK_SCENE_PLAYER, 0, -1, game->player_x, game->player_y
    };
    count += 1u;

    for (index = 1u; index < count; ++index) {
        lok_scene_sprite current = sprites[index];
        size_t insertion = index;

        while (insertion > 0u &&
               sprites[insertion - 1u].y > current.y) {
            sprites[insertion] = sprites[insertion - 1u];
            insertion -= 1u;
        }
        sprites[insertion] = current;
    }
    return count;
}

static int lok_clip_frame(uint64_t tick, const int *durations,
                          int duration_count)
{
    int total = 0;
    int elapsed;
    int index;

    for (index = 0; index < duration_count; ++index) {
        total += durations[index];
    }
    elapsed = (int)(((tick % UINT64_C(2160)) * UINT64_C(1000) /
                     (uint64_t)LOK_SIMULATION_HZ) % (uint64_t)total);
    for (index = 0; index < duration_count - 1; ++index) {
        if (elapsed < durations[index]) {
            return index;
        }
        elapsed -= durations[index];
    }
    return duration_count - 1;
}

static int lok_timed_clip_frame(float remaining, float total_seconds,
                                const int *durations, int duration_count)
{
    float elapsed_seconds = total_seconds - remaining;
    int elapsed;
    int index;

    if (elapsed_seconds < 0.0f) {
        elapsed_seconds = 0.0f;
    }
    elapsed = (int)lroundf(elapsed_seconds * 1000.0f);
    for (index = 0; index < duration_count - 1; ++index) {
        if (elapsed < durations[index]) {
            return index;
        }
        elapsed -= durations[index];
    }
    return duration_count - 1;
}

static int lok_player_local_frame(const lok_game *game)
{
    static const int fire_frames[] = {19, 20, 21, 22, 21, 19};
    static const int idle_durations[] = {180, 180, 180, 180};
    static const int butt_durations[] = {70, 70, 55, 55, 80, 110};
    static const int fire_durations[] = {50, 45, 45, 65, 80, 100};
    static const int hurt_durations[] = {90, 110};
    static const int death_durations[] = {240, 520};

    if (game->vitality <= 0) {
        return 28 + lok_timed_clip_frame(
            game->knockout_timer, LOK_KNOCKOUT_RECOVERY_SECONDS,
            death_durations, 2);
    }
    if (game->item_raise_timer > 0.0f) {
        return 26 + (game->item_raise_timer <
                     LOK_ITEM_RAISE_SECONDS * 0.45f ? 1 : 0);
    }
    if (game->attack_animation_timer > 0.0f &&
        game->last_attack == LOK_ATTACK_RIFLE_BUTT) {
        return 12 + lok_timed_clip_frame(
            game->attack_animation_timer,
            LOK_RIFLE_BUTT_ANIMATION_SECONDS, butt_durations, 6);
    }
    if (game->attack_animation_timer > 0.0f &&
        game->last_attack == LOK_ATTACK_LASER) {
        return fire_frames[lok_timed_clip_frame(
            game->attack_animation_timer,
            LOK_RIFLE_FIRE_ANIMATION_SECONDS, fire_durations, 6)];
    }
    if (game->hurt_animation_timer > 0.0f) {
        return 24 + lok_timed_clip_frame(
            game->hurt_animation_timer, LOK_HURT_ANIMATION_SECONDS,
            hurt_durations, 2);
    }
    return lok_clip_frame(game->simulation_tick, idle_durations, 4);
}

static bool lok_player_uses_walk_cycle(const lok_game *game)
{
    return game->vitality > 0 &&
           game->item_raise_timer <= 0.0f &&
           game->attack_animation_timer <= 0.0f &&
           game->hurt_animation_timer <= 0.0f &&
           game->player_moving;
}

static int lok_player_walk_phase(const lok_game *game)
{
    static const int durations[] = {120, 120, 120, 120};
    return lok_clip_frame(game->simulation_tick, durations, 4);
}

static void lok_direction_vector(lok_direction direction, float *x, float *y)
{
    *x = 0.0f;
    *y = 0.0f;
    if (direction == LOK_DIRECTION_LEFT) {
        *x = -1.0f;
    } else if (direction == LOK_DIRECTION_RIGHT) {
        *x = 1.0f;
    } else if (direction == LOK_DIRECTION_UP) {
        *y = -1.0f;
    } else {
        *y = 1.0f;
    }
}

static void lok_rifle_recoil_offset(const lok_game *game,
                                    float *offset_x, float *offset_y)
{
    float elapsed;
    float direction_x;
    float direction_y;
    float length;
    float strength;
    *offset_x = 0.0f;
    *offset_y = 0.0f;
    if (game->last_attack != LOK_ATTACK_LASER ||
        game->attack_animation_timer <= 0.0f)
        return;
    elapsed =
        LOK_RIFLE_FIRE_ANIMATION_SECONDS - game->attack_animation_timer;
    if (elapsed < 2.0f * LOK_TICK_SECONDS)
        strength = 5.0f;
    else if (elapsed < 4.0f * LOK_TICK_SECONDS)
        strength = 3.0f;
    else if (elapsed < 5.0f * LOK_TICK_SECONDS)
        strength = 1.0f;
    else if (elapsed < 6.0f * LOK_TICK_SECONDS)
        strength = -0.75f;
    else
        return;
    direction_x = game->laser.velocity_x;
    direction_y = game->laser.velocity_y;
    length = sqrtf(
        direction_x * direction_x + direction_y * direction_y);
    if (length < 0.001f) {
        lok_direction_vector(game->facing, &direction_x, &direction_y);
        length = 1.0f;
    }
    *offset_x = -direction_x / length * strength;
    *offset_y = -direction_y / length * strength;
}

static int lok_direction_turns(lok_direction direction)
{
    if (direction == LOK_DIRECTION_DOWN) {
        return 1;
    }
    if (direction == LOK_DIRECTION_LEFT) {
        return 2;
    }
    if (direction == LOK_DIRECTION_UP) {
        return 3;
    }
    return 0;
}

static float lok_player_opaque_bottom(const ki_td_rgba8 *frame)
{
    int bottom = -1;
    int y;
    if (!ki_td_rgba8_is_valid(frame)) return 60.0f;
    for (y = 0; y < frame->height; ++y) {
        const uint8_t *row =
            frame->pixels + (size_t)y * frame->stride;
        int x;
        for (x = 0; x < frame->width; ++x) {
            if (row[(size_t)x * 4u + 3u] >= UINT8_C(8)) {
                bottom = y;
                break;
            }
        }
    }
    return bottom >= 0 ? (float)bottom : 60.0f;
}

static float lok_player_head_anchor_x(const ki_td_rgba8 *frame)
{
    uint64_t x_total = 0u;
    uint64_t pixels = 0u;
    int top = frame ? frame->height : 0;
    int bottom = -1;
    int y;
    if (!ki_td_rgba8_is_valid(frame)) return 32.0f;
    for (y = 0; y < frame->height; ++y) {
        const uint8_t *row =
            frame->pixels + (size_t)y * frame->stride;
        int x;
        for (x = 0; x < frame->width; ++x) {
            if (row[(size_t)x * 4u + 3u] < UINT8_C(8)) continue;
            if (y < top) top = y;
            if (y > bottom) bottom = y;
        }
    }
    if (bottom < top) return 32.0f;
    {
        int head_bottom = top + (bottom - top + 1) * 2 / 5;
        for (y = top; y <= head_bottom; ++y) {
            const uint8_t *row =
                frame->pixels + (size_t)y * frame->stride;
            int x;
            for (x = 0; x < frame->width; ++x) {
                if (row[(size_t)x * 4u + 3u] < UINT8_C(8)) continue;
                x_total += (uint64_t)(unsigned int)x;
                ++pixels;
            }
        }
    }
    return pixels > 0u ?
        (float)((double)x_total / (double)pixels) :
        (float)frame->width * 0.5f;
}

static void lok_draw_player(lok_renderer *renderer, const lok_game *game)
{
    int direction = (int)game->facing;
    int column;
    int row;
    bool rifle_pose = false;
    float recoil_x;
    float recoil_y;
    float alpha;
    ki_td_rgba8 frame;

    if (direction < 0 || direction > 3) {
        direction = 0;
    }
    if (lok_player_uses_walk_cycle(game)) {
        int phase = lok_player_walk_phase(game);
        row = direction * 2;
        if (phase == 3 &&
            lok_player_opposite_step(
                renderer->assets, direction, &frame)) {
            /* The fourth phase is the generated opposite footfall. */
        } else {
            column = phase == 1 ? 4 : 0;
            frame = lok_rgba_asset_cell(
                &renderer->assets->player, LOK_PLAYER_CELL,
                LOK_PLAYER_CELL, column, row);
        }
    } else {
        int local_frame = lok_player_local_frame(game);
        column = local_frame % LOK_PLAYER_COLUMNS;
        row = direction * 2 + local_frame / LOK_PLAYER_COLUMNS;
        frame = lok_rgba_asset_cell(
            &renderer->assets->player, LOK_PLAYER_CELL,
            LOK_PLAYER_CELL, column, row);
        rifle_pose =
            local_frame >= 19 && local_frame <= 22 &&
            game->attack_animation_timer > 0.0f &&
            game->last_attack == LOK_ATTACK_LASER;
    }

    alpha = game->player_invulnerability_timer > 0.0f &&
            ((game->simulation_tick / UINT64_C(3)) & UINT64_C(1)) != 0u ?
            0.42f : 1.0f;
    lok_rifle_recoil_offset(game, &recoil_x, &recoil_y);
    ki_td_soft_fill_ellipse(&renderer->backend, &renderer->world_view,
                            game->player_x, game->player_y,
                            18.0f, 5.0f, 0x071017u, 0.38f);
    if (rifle_pose &&
        frame.width >= LOK_PLAYER_CELL &&
        frame.height >= LOK_RIFLE_SOURCE_HEIGHT) {
        float anchor_x;
        float anchor_y;
        frame = ki_td_rgba8_subimage(
            &frame, 0, 0, LOK_PLAYER_CELL, LOK_RIFLE_SOURCE_HEIGHT);
        anchor_x = lok_player_head_anchor_x(&frame);
        anchor_y = lok_player_opaque_bottom(&frame);
        ki_td_soft_rgba_resized(
            &renderer->backend, &renderer->world_view,
            game->player_x + recoil_x -
                anchor_x * (float)LOK_RIFLE_RENDER_WIDTH /
                (float)frame.width,
            game->player_y + recoil_y -
                anchor_y * (float)LOK_RIFLE_RENDER_HEIGHT /
                (float)frame.height,
            &frame, LOK_RIFLE_RENDER_WIDTH,
            LOK_RIFLE_RENDER_HEIGHT, alpha);
    } else {
        ki_td_soft_rgba_pixel_art(
            &renderer->backend, &renderer->world_view,
            game->player_x + recoil_x - 32.0f,
            game->player_y + recoil_y -
                lok_player_opaque_bottom(&frame), &frame, alpha);
    }
}

static void lok_draw_room_sprites(lok_renderer *renderer,
                                  const lok_game *game)
{
    lok_scene_sprite sprites[LOK_MAX_SCENE_SPRITES];
    size_t count = lok_collect_room_sprites(
        sprites, sizeof sprites / sizeof sprites[0], game);
    size_t index;

    for (index = 0u; index < count; ++index) {
        const lok_scene_sprite *sprite = &sprites[index];

        if (sprite->kind == LOK_SCENE_PLAYER) {
            lok_draw_player(renderer, game);
        } else if (sprite->kind == LOK_SCENE_PROP) {
            lok_draw_foot_sprite(renderer, &renderer->assets->world_props,
                                 sprite->index, 6, sprite->x, sprite->y,
                                 1.0f);
        } else if (sprite->kind == LOK_SCENE_NPC) {
            lok_draw_foot_sprite(renderer, &renderer->assets->npcs,
                                 sprite->index, 4, sprite->x, sprite->y,
                                 1.0f);
        } else if (sprite->kind == LOK_SCENE_PICKUP) {
            float bob = (float)((game->simulation_tick / UINT64_C(10)) &
                                UINT64_C(1)) * 2.0f;
            ki_td_soft_fill_ellipse(
                &renderer->backend, &renderer->world_view,
                sprite->x, sprite->y + 11.0f, 13.0f, 4.0f,
                UINT32_C(0x66eaff), 0.28f);
            lok_draw_cell(renderer, &renderer->world_view,
                          &renderer->assets->items, 32, 32,
                          sprite->index, 8, sprite->x - 16.0f,
                          sprite->y - 16.0f - bob, 1.0f);
        } else {
            const lok_enemy *enemy =
                &game->enemies[sprite->actor_index];
            float alpha =
                enemy->hurt_timer > 0.0f &&
                ((game->simulation_tick / UINT64_C(2)) &
                 UINT64_C(1)) != 0u ? 0.32f : 1.0f;
            lok_draw_foot_sprite(renderer, &renderer->assets->enemies,
                                 sprite->index, 6, sprite->x, sprite->y,
                                 alpha);
        }
    }
    if (game->item_raise_timer > 0.0f) {
        int item_index;
        switch (game->item_raise_kind) {
        case LOK_PICKUP_SALVAGED_RIFLE: item_index = 0; break;
        case LOK_PICKUP_BEAM_EMITTER: item_index = 1; break;
        case LOK_PICKUP_ECHO_SCANNER: item_index = 16; break;
        case LOK_PICKUP_CIRCUIT_KEY: item_index = 24; break;
        default: item_index = 34; break;
        }
        ki_td_soft_fill_circle(
            &renderer->backend, &renderer->world_view,
            game->player_x, game->player_y - 72.0f, 19.0f,
            UINT32_C(0xffd37a), 0.25f);
        lok_draw_cell(renderer, &renderer->world_view,
                      &renderer->assets->items, 32, 32,
                      item_index, 8, game->player_x - 16.0f,
                      game->player_y - 88.0f, 1.0f);
    }
}

static void lok_draw_enemy_attack(lok_renderer *renderer,
                                  const lok_game *game)
{
    float source_x;
    float source_y;
    float target_x;
    float target_y;
    float dx;
    float dy;
    float length;
    float progress;
    float projectile_x;
    float projectile_y;
    float pulse;
    bool ranged;

    if (game->enemy_attack_actor < 0 ||
        (size_t)game->enemy_attack_actor >= game->enemy_count ||
        !lok_game_enemy_alive(game, game->enemy_attack_actor))
        return;
    lok_enemy_render_position(game, game->enemy_attack_actor,
                              &source_x, &source_y);
    source_y -= 26.0f;
    target_x = game->enemy_attack_target_x;
    target_y = game->enemy_attack_target_y;
    dx = target_x - source_x;
    dy = target_y - source_y;
    length = sqrtf(dx * dx + dy * dy);
    if (length < 0.001f) length = 1.0f;
    ranged = lok_game_enemy_is_ranged(
        game, game->enemy_attack_actor);
    pulse = (float)((game->simulation_tick / 4u) & 1u);

    if (!game->enemy_attack_landed) {
        ki_td_soft_line(&renderer->backend, &renderer->world_view,
                        source_x, source_y, target_x, target_y,
                        3.0f, UINT32_C(0x19090d), 0.76f);
        ki_td_soft_line(&renderer->backend, &renderer->world_view,
                        source_x, source_y, target_x, target_y,
                        1.25f, UINT32_C(0xff5964), 0.86f);
        ki_td_soft_fill_circle(
            &renderer->backend, &renderer->world_view,
            target_x, target_y, 11.0f + pulse * 2.0f,
            UINT32_C(0xff5964), 0.18f);
        ki_td_soft_line(&renderer->backend, &renderer->world_view,
                        target_x - 10.0f, target_y,
                        target_x + 10.0f, target_y,
                        1.5f, UINT32_C(0xffd08a), 0.96f);
        ki_td_soft_line(&renderer->backend, &renderer->world_view,
                        target_x, target_y - 10.0f,
                        target_x, target_y + 10.0f,
                        1.5f, UINT32_C(0xffd08a), 0.96f);
    }

    if (ranged) {
        const float flight_start =
            LOK_ENEMY_ATTACK_IMPACT_SECONDS + 0.22f;
        if (game->enemy_attack_timer > flight_start) return;
        progress = (flight_start - game->enemy_attack_timer) /
                   (flight_start - LOK_ENEMY_ATTACK_IMPACT_SECONDS);
        if (progress < 0.0f) progress = 0.0f;
        if (progress > 1.0f) progress = 1.0f;
        projectile_x = source_x + dx * progress;
        projectile_y = source_y + dy * progress;
        ki_td_soft_line(
            &renderer->backend, &renderer->world_view,
            projectile_x - dx / length * 18.0f,
            projectile_y - dy / length * 18.0f,
            projectile_x, projectile_y, 4.0f,
            UINT32_C(0x78eaff), 0.88f);
        ki_td_soft_fill_circle(
            &renderer->backend, &renderer->world_view,
            projectile_x, projectile_y, 4.0f,
            UINT32_C(0xe9ffff), 1.0f);
    } else if (game->enemy_attack_timer <=
               LOK_ENEMY_ATTACK_IMPACT_SECONDS + 0.12f) {
        float perpendicular_x = -dy / length;
        float perpendicular_y = dx / length;
        ki_td_soft_line(
            &renderer->backend, &renderer->world_view,
            target_x - perpendicular_x * 18.0f,
            target_y - perpendicular_y * 18.0f,
            target_x + perpendicular_x * 18.0f,
            target_y + perpendicular_y * 18.0f,
            5.0f, UINT32_C(0x31120c), 0.72f);
        ki_td_soft_line(
            &renderer->backend, &renderer->world_view,
            target_x - perpendicular_x * 16.0f,
            target_y - perpendicular_y * 16.0f,
            target_x + perpendicular_x * 16.0f,
            target_y + perpendicular_y * 16.0f,
            2.0f, UINT32_C(0xffa54d), 1.0f);
    }

    if (game->enemy_attack_landed && game->enemy_attack_hit) {
        ki_td_soft_fill_circle(
            &renderer->backend, &renderer->world_view,
            game->player_x, game->player_y - 18.0f,
            13.0f, UINT32_C(0xfff0bc), 0.22f);
    }
}

static void lok_draw_attack_effect(lok_renderer *renderer,
                                   const lok_game *game)
{
    float direction_x;
    float direction_y;
    float effect_x;
    float effect_y;
    float recoil_x;
    float recoil_y;
    ki_td_rgba8 effect;

    if (game->last_attack == LOK_ATTACK_LASER &&
        game->laser.velocity_x != 0.0f &&
        game->laser.velocity_y != 0.0f) {
        float speed = sqrtf(
            game->laser.velocity_x * game->laser.velocity_x +
            game->laser.velocity_y * game->laser.velocity_y);
        direction_x = game->laser.velocity_x / speed;
        direction_y = game->laser.velocity_y / speed;
    } else {
        lok_direction_vector(game->facing, &direction_x, &direction_y);
    }
    effect_x = game->player_x + direction_x * 31.0f;
    effect_y = game->player_y + direction_y * 31.0f - 17.0f;
    lok_rifle_recoil_offset(game, &recoil_x, &recoil_y);
    effect_x += recoil_x;
    effect_y += recoil_y;
    if (game->muzzle_flash_timer > 0.0f) {
        effect = lok_atlas_cell(&renderer->assets->vfx, 64, 64, 2, 8);
        ki_td_soft_rgba_rotated(
            &renderer->backend, &renderer->world_view,
            effect_x - 32.0f, effect_y - 32.0f, &effect,
            lok_direction_turns(game->facing), 0.95f);
    } else if (game->rifle_butt_timer > 0.0f) {
        effect = lok_atlas_cell(&renderer->assets->vfx, 64, 64, 6, 8);
        ki_td_soft_rgba_rotated(
            &renderer->backend, &renderer->world_view,
            effect_x - 32.0f, effect_y - 32.0f, &effect,
            lok_direction_turns(game->facing), 0.8f);
    }
}

static void lok_draw_laser(lok_renderer *renderer, const lok_game *game)
{
    int turns;
    ki_td_rgba8 effect;

    if (!game->laser.active) {
        return;
    }
    {
        float speed = sqrtf(
            game->laser.velocity_x * game->laser.velocity_x +
            game->laser.velocity_y * game->laser.velocity_y);
        if (speed > 0.001f)
            ki_td_soft_line(
                &renderer->backend, &renderer->world_view,
                game->laser.x -
                    game->laser.velocity_x / speed * 22.0f,
                game->laser.y -
                    game->laser.velocity_y / speed * 22.0f,
                game->laser.x, game->laser.y, 2.0f,
                UINT32_C(0x66eaff), 0.78f);
    }
    if (fabsf(game->laser.velocity_x) > fabsf(game->laser.velocity_y)) {
        turns = game->laser.velocity_x < 0.0f ? 2 : 0;
    } else {
        turns = game->laser.velocity_y < 0.0f ? 3 : 1;
    }
    effect = lok_atlas_cell(&renderer->assets->vfx, 64, 64, 0, 8);
    ki_td_soft_rgba_rotated(
        &renderer->backend, &renderer->world_view,
        game->laser.x - 32.0f, game->laser.y - 32.0f, &effect, turns, 1.0f);
}

void lok_render_frame(lok_renderer *renderer, const lok_game *game)
{
    if (renderer == NULL || game == NULL ||
        !lok_renderer_assets_ready(renderer)) {
        return;
    }
    ki_td_soft_clear(&renderer->backend, 0x090c12u);
    lok_draw_hud(renderer, game);
    {
        ki_td_view unshaken_view = renderer->world_view;
        if (game->camera_shake_timer > 0.0f) {
            float magnitude =
                8.0f * game->camera_shake_timer /
                LOK_CAMERA_SHAKE_SECONDS;
            renderer->world_view.offset_x += ki_td_shake_axis(
                (uint32_t)game->simulation_tick, magnitude,
                UINT32_C(0x6d2b79f5));
            renderer->world_view.offset_y += ki_td_shake_axis(
                (uint32_t)game->simulation_tick, magnitude,
                UINT32_C(0x1b873593));
        }
    lok_draw_room_tiles(renderer, game);
    lok_draw_room_sprites(renderer, game);
    lok_draw_enemy_attack(renderer, game);
    lok_draw_laser(renderer, game);
    lok_draw_attack_effect(renderer, game);
        renderer->world_view = unshaken_view;
    }
    lok_draw_interaction_overlay(renderer, game);
}

static void lok_draw_cinematic_plate(lok_renderer *renderer,
                                     const kilix_asset_image *plate,
                                     float alpha)
{
    sr_canvas *canvas;
    int destination_width;
    int destination_height;
    int destination_x;
    int destination_y;
    int y;

    if (renderer == NULL || !kilix_asset_image_is_valid(plate)) {
        return;
    }
    canvas = ki_td_soft_canvas(&renderer->backend);
    if (canvas == NULL || canvas->px == NULL) {
        return;
    }
    if ((int64_t)renderer->width * (int64_t)plate->height <=
        (int64_t)renderer->height * (int64_t)plate->width) {
        destination_width = renderer->width;
        destination_height = (int)((int64_t)renderer->width *
                                   (int64_t)plate->height /
                                   (int64_t)plate->width);
    } else {
        destination_height = renderer->height;
        destination_width = (int)((int64_t)renderer->height *
                                  (int64_t)plate->width /
                                  (int64_t)plate->height);
    }
    destination_x = (renderer->width - destination_width) / 2;
    destination_y = (renderer->height - destination_height) / 2;
    if (alpha < 0.0f) {
        alpha = 0.0f;
    } else if (alpha > 1.0f) {
        alpha = 1.0f;
    }
    for (y = 0; y < destination_height; ++y) {
        uint32_t source_y =
            (uint32_t)((int64_t)y * (int64_t)plate->height /
                       (int64_t)destination_height);
        const uint8_t *source_row =
            plate->pixels + (size_t)source_y * plate->stride;
        uint32_t *destination_row =
            canvas->px + (size_t)(destination_y + y) *
                         (size_t)canvas->w +
                         (size_t)destination_x;
        int x;

        for (x = 0; x < destination_width; ++x) {
            uint32_t source_x =
                (uint32_t)((int64_t)x * (int64_t)plate->width /
                           (int64_t)destination_width);
            const uint8_t *pixel = source_row + (size_t)source_x * 4u;
            float coverage = alpha * ((float)pixel[3] / 255.0f);
            uint32_t red = (uint32_t)lroundf((float)pixel[0] * coverage);
            uint32_t green =
                (uint32_t)lroundf((float)pixel[1] * coverage);
            uint32_t blue = (uint32_t)lroundf((float)pixel[2] * coverage);

            destination_row[x] = UINT32_C(0xff000000) |
                                 (red << 16) | (green << 8) | blue;
        }
    }
}

static int lok_screen_text_scale(const lok_renderer *renderer)
{
    return renderer->width >= 1000 && renderer->height >= 650 ? 2 : 1;
}

void lok_render_title(lok_renderer *renderer, bool has_save,
                      bool continue_selected, const char *message)
{
    sr_canvas *canvas;
    int scale;
    float panel_x;
    float panel_y;
    float panel_width;
    float panel_height;
    if (renderer == NULL || !lok_renderer_assets_ready(renderer))
        return;
    ki_td_soft_clear(&renderer->backend, UINT32_C(0x020914));
    lok_draw_cinematic_plate(
        renderer, renderer->assets->title_screen, 1.0f);
    canvas = ki_td_soft_canvas(&renderer->backend);
    if (canvas == NULL) return;
    scale = lok_screen_text_scale(renderer);
    panel_x = (float)renderer->width * 0.10f;
    panel_y = (float)renderer->height * 0.66f;
    panel_width = (float)renderer->width * 0.34f;
    panel_height = (float)renderer->height * 0.25f;
    ki_td_soft_fill_rect_px(
        &renderer->backend, panel_x, panel_y,
        panel_width, panel_height, UINT32_C(0x06111e), 0.86f);
    ki_td_soft_fill_rect_px(
        &renderer->backend, panel_x, panel_y,
        panel_width, 3.0f * (float)scale,
        UINT32_C(0xe77c29), 1.0f);
    sr_text_shadow(
        canvas, panel_x + 14.0f * (float)scale,
        panel_y + 15.0f * (float)scale,
        "ONE SAVE SLOT", UINT32_C(0xffd37a), 1.0f, scale);
    sr_text_shadow(
        canvas, panel_x + 15.0f * (float)scale,
        panel_y + 42.0f * (float)scale,
        continue_selected ? "> CONTINUE" : "  CONTINUE",
        has_save ? UINT32_C(0xf4ead5) : UINT32_C(0x66727b),
        1.0f, scale);
    sr_text_shadow(
        canvas, panel_x + 15.0f * (float)scale,
        panel_y + 64.0f * (float)scale,
        continue_selected ? "  NEW GAME" : "> NEW GAME",
        UINT32_C(0xf4ead5), 1.0f, scale);
    sr_text_shadow(
        canvas, panel_x + 15.0f * (float)scale,
        panel_y + 91.0f * (float)scale,
        message != NULL && message[0] != '\0' ?
            message : "ARROWS + ENTER",
        UINT32_C(0x9bcbd1), 1.0f, scale);
}

void lok_render_map(lok_renderer *renderer, const lok_game *game)
{
    sr_canvas *canvas;
    const kilix_asset_image *map;
    ki_td_view map_view;
    size_t room_index;
    int scale;
    if (renderer == NULL || game == NULL ||
        !lok_renderer_assets_ready(renderer))
        return;
    ki_td_soft_clear(&renderer->backend, UINT32_C(0x02070c));
    map = renderer->assets->hearthside_map;
    lok_draw_cinematic_plate(renderer, map, 0.72f);
    canvas = ki_td_soft_canvas(&renderer->backend);
    if (canvas == NULL) return;
    scale = lok_screen_text_scale(renderer);
    map_view = (ki_td_view){
        renderer->width, renderer->height, 1.0f, 0, 0, 0, 0
    };
    for (room_index = 0u;
         room_index < lok_world_room_count; ++room_index) {
        const lok_world_room *room = &lok_world_rooms[room_index];
        float x;
        float y;
        uint32_t color;
        if (!lok_game_room_visited(game, room_index) ||
            strcmp(room->layer, "hearthside") != 0)
            continue;
        x = ((float)room->address_x + 0.5f) /
            (float)LOK_WORLD_COLUMNS * (float)renderer->width;
        y = ((float)room->address_y + 0.5f) /
            (float)LOK_WORLD_ROWS * (float)renderer->height;
        color = room_index == game->current_room ?
                UINT32_C(0xffd37a) :
                (lok_game_room_cleared(game, room_index) ?
                 UINT32_C(0x69f7b2) : UINT32_C(0x66eaff));
        ki_td_soft_fill_circle(
            &renderer->backend, &map_view, x, y,
            room_index == game->current_room ? 7.0f : 4.0f,
            color, 1.0f);
    }
    ki_td_soft_fill_rect_px(
        &renderer->backend, 0.0f, 0.0f,
        (float)renderer->width, 34.0f * (float)scale,
        UINT32_C(0x06111e), 0.88f);
    sr_text_shadow(
        canvas, 12.0f * (float)scale, 10.0f * (float)scale,
        "HEARTHSIDE MAP  GOLD: YOU  CYAN: VISITED  GREEN: CLEARED",
        UINT32_C(0xf4ead5), 1.0f, scale);
    sr_text_shadow(
        canvas, 12.0f * (float)scale,
        (float)renderer->height - 18.0f * (float)scale,
        "M / ESC: RETURN",
        UINT32_C(0x9bcbd1), 1.0f, scale);
}

void lok_render_pause(lok_renderer *renderer, const lok_game *game,
                      bool save_selected, const char *message)
{
    sr_canvas *canvas;
    int scale;
    float panel_x;
    float panel_y;
    (void)save_selected;
    if (renderer == NULL || game == NULL ||
        !lok_renderer_assets_ready(renderer))
        return;
    lok_render_frame(renderer, game);
    canvas = ki_td_soft_canvas(&renderer->backend);
    if (canvas == NULL) return;
    scale = lok_screen_text_scale(renderer);
    panel_x = (float)renderer->width * 0.28f;
    panel_y = (float)renderer->height * 0.27f;
    ki_td_soft_fill_rect_px(
        &renderer->backend, panel_x, panel_y,
        (float)renderer->width * 0.44f,
        (float)renderer->height * 0.44f,
        UINT32_C(0x06111e), 0.94f);
    ki_td_soft_fill_rect_px(
        &renderer->backend, panel_x, panel_y,
        (float)renderer->width * 0.44f, 3.0f * (float)scale,
        UINT32_C(0xe77c29), 1.0f);
    sr_text_shadow(
        canvas, panel_x + 18.0f * (float)scale,
        panel_y + 18.0f * (float)scale,
        "PAUSED", UINT32_C(0xffd37a), 1.0f, scale);
    sr_text_shadow(
        canvas, panel_x + 18.0f * (float)scale,
        panel_y + 49.0f * (float)scale,
        "> SAVE + RESUME", UINT32_C(0xf4ead5), 1.0f, scale);
    sr_text_shadow(
        canvas, panel_x + 18.0f * (float)scale,
        panel_y + 75.0f * (float)scale,
        "  P / ESC  RESUME", UINT32_C(0x9bcbd1), 1.0f, scale);
    if (message != NULL && message[0] != '\0')
        sr_text_shadow(
            canvas, panel_x + 18.0f * (float)scale,
            panel_y + 105.0f * (float)scale,
            message, UINT32_C(0xffd37a), 1.0f, scale);
}

static void lok_cinematic_display_name(const char *identifier,
                                       char *output, size_t output_size)
{
    size_t index;

    if (output_size == 0u) {
        return;
    }
    for (index = 0u;
         identifier[index] != '\0' && index + 1u < output_size;
         ++index) {
        unsigned char byte = (unsigned char)identifier[index];
        output[index] = byte == '-' ? ' ' :
                        (char)toupper(byte);
    }
    output[index] = '\0';
}

static void lok_cinematic_story_lines(const char *story, int maximum_chars,
                                      char *first, size_t first_size,
                                      char *second, size_t second_size)
{
    size_t length = strlen(story);
    size_t split;
    size_t maximum;

    first[0] = '\0';
    second[0] = '\0';
    if (maximum_chars < 8) {
        maximum_chars = 8;
    }
    maximum = (size_t)maximum_chars;
    if (length <= maximum) {
        (void)snprintf(first, first_size, "%s", story);
    } else {
        split = maximum;
        while (split > 0u && story[split] != ' ') {
            split -= 1u;
        }
        if (split == 0u) {
            split = maximum;
        }
        (void)snprintf(first, first_size, "%.*s", (int)split, story);
        while (story[split] == ' ') {
            split += 1u;
        }
        (void)snprintf(second, second_size, "%.*s", maximum_chars,
                       story + split);
    }
    if (first[0] != '\0') {
        first[0] = (char)toupper((unsigned char)first[0]);
    }
}

static void lok_draw_interaction_overlay(
    lok_renderer *renderer, const lok_game *game)
{
    sr_canvas *canvas;
    ki_td_view screen_view;
    int scale;
    int margin;
    if (!game->dialogue_active && !game->shop_active) return;
    canvas = ki_td_soft_canvas(&renderer->backend);
    if (canvas == NULL) return;
    scale = lok_screen_text_scale(renderer);
    margin = 12 * scale;
    screen_view = (ki_td_view){
        renderer->width, renderer->height, 1.0f, 0, 0, 0, 0
    };
    if (game->dialogue_active) {
        char first[192];
        char second[192];
        int panel_height = 126 * scale;
        int panel_y = renderer->height - panel_height;
        int text_x = margin + 108 * scale;
        int maximum_chars =
            (renderer->width - text_x - margin) /
            (SR_FONT_W * scale);
        lok_cinematic_story_lines(
            game->dialogue_text, maximum_chars,
            first, sizeof first, second, sizeof second);
        sr_fill_rect(
            canvas, 0.0f, (float)panel_y,
            (float)renderer->width, (float)panel_height,
            UINT32_C(0x071017), 0.94f);
        sr_fill_rect(
            canvas, 0.0f, (float)panel_y,
            (float)renderer->width, (float)(3 * scale),
            UINT32_C(0xe77c29), 1.0f);
        lok_draw_cell(
            renderer, &screen_view, &renderer->assets->portraits,
            96, 96, game->dialogue_portrait, 4,
            (float)margin, (float)(panel_y + 14 * scale), 1.0f);
        sr_text_shadow(
            canvas, (float)text_x,
            (float)(panel_y + 16 * scale),
            game->dialogue_speaker,
            UINT32_C(0xffa64d), 1.0f, scale);
        sr_text_shadow(
            canvas, (float)text_x,
            (float)(panel_y + 42 * scale),
            first, UINT32_C(0xf4ead5), 1.0f, scale);
        if (second[0] != '\0')
            sr_text_shadow(
                canvas, (float)text_x,
                (float)(panel_y + 64 * scale),
                second, UINT32_C(0xf4ead5), 1.0f, scale);
        sr_text(
            canvas, (float)text_x,
            (float)(panel_y + 98 * scale),
            "ENTER / ESC  CLOSE",
            UINT32_C(0xa8c9d2), 1.0f, scale);
    } else {
        int panel_width = renderer->width * 3 / 5;
        int panel_height = 230 * scale;
        int panel_x = (renderer->width - panel_width) / 2;
        int panel_y = (renderer->height - panel_height) / 2;
        bool canister_sold =
            (game->world_flags &
             (uint64_t)LOK_WORLD_FLAG_HEARTHMARKET_CANISTER) != 0u;
        char canister[96];
        char charge[96];
        char wallet[48];
        if (panel_height > renderer->height - margin * 2) {
            panel_height = renderer->height - margin * 2;
            panel_y = margin;
        }
        (void)snprintf(
            canister, sizeof canister, "%c EMBER CANISTER  %s",
            game->shop_selection == 0 ? '>' : ' ',
            canister_sold ? "SOLD" : "10 SPARKS");
        (void)snprintf(
            charge, sizeof charge, "%c CHARGE CELL +3  4 SPARKS",
            game->shop_selection == 1 ? '>' : ' ');
        (void)snprintf(
            wallet, sizeof wallet, "WALLET: %d SPARKS", game->sparks);
        sr_fill_rect(
            canvas, (float)panel_x, (float)panel_y,
            (float)panel_width, (float)panel_height,
            UINT32_C(0x071017), 0.96f);
        sr_fill_rect(
            canvas, (float)panel_x, (float)panel_y,
            (float)panel_width, (float)(3 * scale),
            UINT32_C(0xe77c29), 1.0f);
        sr_text_shadow(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 17 * scale), "PURL'S PRACTICALS",
            UINT32_C(0xffd37a), 1.0f, scale);
        sr_text_shadow(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 47 * scale), canister,
            UINT32_C(0xf4ead5), 1.0f, scale);
        sr_text_shadow(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 75 * scale), charge,
            UINT32_C(0xf4ead5), 1.0f, scale);
        sr_text_shadow(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 108 * scale), wallet,
            UINT32_C(0x69f7b2), 1.0f, scale);
        sr_text_shadow(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 139 * scale), game->shop_message,
            UINT32_C(0xa8c9d2), 1.0f, scale);
        sr_text(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 199 * scale),
            "UP / DOWN  SELECT   ENTER  BUY   ESC  LEAVE",
            UINT32_C(0xa8c9d2), 1.0f, scale);
    }
}

static void lok_draw_cinematic_ui(lok_renderer *renderer,
                                  const lok_cinematic *cinematic,
                                  const lok_cinematic_scene *scene,
                                  float alpha)
{
    sr_canvas *canvas = ki_td_soft_canvas(&renderer->backend);
    char display_name[LOK_CINEMATIC_ID_SIZE];
    char title[128];
    char first_line[LOK_CINEMATIC_STORY_BEAT_SIZE];
    char second_line[LOK_CINEMATIC_STORY_BEAT_SIZE];
    const char *controls =
        "SPACE next  LEFT previous  hold S skip  M motion  C close";
    int scale = renderer->width >= 1000 && renderer->height >= 625 ? 2 : 1;
    int margin = 12 * scale;
    int panel_height;
    int panel_y;
    int maximum_chars;

    if (canvas == NULL || scene == NULL) {
        return;
    }
    maximum_chars = (renderer->width - margin * 2) /
                    (SR_FONT_W * scale);
    lok_cinematic_story_lines(scene->story_beat, maximum_chars, first_line,
                              sizeof first_line, second_line,
                              sizeof second_line);
    panel_height = (second_line[0] != '\0' ? 92 : 74) * scale;
    if (panel_height > renderer->height / 2) {
        panel_height = renderer->height / 2;
    }
    panel_y = renderer->height - panel_height;
    lok_cinematic_display_name(scene->id, display_name,
                               sizeof display_name);
    (void)snprintf(title, sizeof title, "%02u / %02zu  %s",
                   scene->order, cinematic->scene_count, display_name);

    sr_fill_rect(canvas, 0.0f, (float)panel_y,
                 (float)renderer->width, (float)panel_height,
                 0x071017u, 0.78f * alpha);
    sr_fill_rect(canvas, 0.0f, (float)panel_y, (float)renderer->width,
                 (float)scale, 0xff8b2fu, alpha);
    sr_text_shadow(canvas, (float)margin,
                   (float)(panel_y + 9 * scale), title,
                   0xffa64du, alpha, scale);
    sr_text_shadow(canvas, (float)margin,
                   (float)(panel_y + 28 * scale), first_line,
                   0xf4ead5u, alpha, scale);
    if (second_line[0] != '\0') {
        sr_text_shadow(canvas, (float)margin,
                       (float)(panel_y + 46 * scale), second_line,
                       0xf4ead5u, alpha, scale);
    }
    sr_text(canvas, (float)margin,
            (float)(renderer->height - 18 * scale), controls,
            0xa8c9d2u, alpha, scale);
    if (cinematic->reduced_motion) {
        const char *label = "REDUCED MOTION";
        int label_width = sr_text_width(label, scale);

        sr_text_shadow(canvas,
                       (float)(renderer->width - margin - label_width),
                       (float)(9 * scale), label, 0x69eaffu,
                       alpha, scale);
    }
    if (cinematic->skip_hold_seconds > 0.0f) {
        float progress = cinematic->skip_hold_seconds /
                         LOK_CINEMATIC_SKIP_HOLD_SECONDS;
        float bar_width = (float)(renderer->width - margin * 2);

        if (progress > 1.0f) {
            progress = 1.0f;
        }
        sr_fill_rect(canvas, (float)margin, (float)(panel_y - 7 * scale),
                     bar_width, (float)(3 * scale), 0x10242du,
                     0.9f * alpha);
        sr_fill_rect(canvas, (float)margin, (float)(panel_y - 7 * scale),
                     bar_width * progress, (float)(3 * scale),
                     0x69eaffu, alpha);
    }
}

void lok_render_cinematic(lok_renderer *renderer,
                          const lok_cinematic *cinematic)
{
    const lok_cinematic_scene *scene;
    float alpha;

    if (renderer == NULL || cinematic == NULL || !cinematic->active) {
        return;
    }
    scene = lok_cinematic_current(cinematic);
    if (scene == NULL) {
        return;
    }
    alpha = lok_cinematic_plate_alpha(cinematic);
    ki_td_soft_clear(&renderer->backend, 0x030609u);
    lok_draw_cinematic_plate(renderer, &cinematic->plate, alpha);
    lok_draw_cinematic_ui(renderer, cinematic, scene, alpha);
}

const uint8_t *lok_renderer_pixels(lok_renderer *renderer)
{
    if (renderer == NULL) {
        return NULL;
    }
    return ki_td_soft_pack_rgba(&renderer->backend);
}

size_t lok_renderer_pixel_count(const lok_renderer *renderer)
{
    if (renderer == NULL || renderer->width <= 0 || renderer->height <= 0) {
        return 0u;
    }
    return (size_t)renderer->width * (size_t)renderer->height;
}

uint64_t lok_renderer_hash(lok_renderer *renderer)
{
    const uint8_t *pixels = lok_renderer_pixels(renderer);
    size_t byte_count = lok_renderer_pixel_count(renderer) * 4u;
    uint64_t hash = UINT64_C(1469598103934665603);
    size_t index;

    if (pixels == NULL) {
        return 0u;
    }
    for (index = 0u; index < byte_count; ++index) {
        hash ^= pixels[index];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

bool lok_renderer_write_ppm(lok_renderer *renderer, const char *path)
{
    const uint8_t *pixels;
    FILE *file;
    int x;
    int y;

    if (renderer == NULL || path == NULL) {
        return false;
    }
    pixels = lok_renderer_pixels(renderer);
    if (pixels == NULL) {
        return false;
    }
    file = fopen(path, "wb");
    if (file == NULL) {
        return false;
    }
    if (fprintf(file, "P6\n%d %d\n255\n", renderer->width,
                renderer->height) < 0) {
        (void)fclose(file);
        return false;
    }
    for (y = 0; y < renderer->height; ++y) {
        for (x = 0; x < renderer->width; ++x) {
            size_t offset = ((size_t)y * (size_t)renderer->width +
                             (size_t)x) * 4u;
            if (fwrite(pixels + offset, 1u, 3u, file) != 3u) {
                (void)fclose(file);
                return false;
            }
        }
    }
    return fclose(file) == 0;
}
