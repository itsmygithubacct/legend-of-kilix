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

typedef enum lok_scene_sprite_kind {
    LOK_SCENE_PROP = 0,
    LOK_SCENE_NPC = 1,
    LOK_SCENE_ENEMY = 2,
    LOK_SCENE_PLAYER = 3
} lok_scene_sprite_kind;

typedef struct lok_scene_sprite {
    lok_scene_sprite_kind kind;
    int index;
    float x;
    float y;
} lok_scene_sprite;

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
                                 int columns, float foot_x, float foot_y)
{
    ki_td_soft_fill_ellipse(&renderer->backend, &renderer->world_view,
                            foot_x, foot_y - 3.0f, 17.0f, 6.0f,
                            0x081117u, 0.32f);
    lok_draw_cell(renderer, &renderer->world_view, asset, 64, 64, index,
                  columns, foot_x - 32.0f, foot_y - 60.0f, 1.0f);
}

static void lok_draw_hud(lok_renderer *renderer, const lok_game *game)
{
    ki_td_view view = lok_hud_view(renderer);
    kilix_ui_style style;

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
                  240.0f, 8.0f,
                  game->beam_emitter_unlocked ? 1.0f : 0.35f);
    ki_td_soft_fill_circle(&renderer->backend, &view, 272.0f, 24.0f, 4.0f,
                           game->beam_emitter_unlocked ? 0x69eaffu :
                                                        0x4a4f57u,
                           1.0f);

    lok_draw_cell(renderer, &view, &renderer->assets->items, 32, 32, 41, 8,
                  336.0f, 8.0f, 1.0f);
    style.border_color = 0x2c798bu;
    style.meter_color = 0x66eaffu;
    kilix_ui_draw_meter(&renderer->backend, &view,
                        (ki_td_rect){376, 19, 112, 11}, &style,
                        (float)game->rifle_charge,
                        (float)game->maximum_rifle_charge, NULL);
}

static int lok_room_tile_index(int column, int row)
{
    bool border = row == 0 || row == LOK_ROOM_ROWS - 1 ||
                  column == 0 || column == LOK_ROOM_COLUMNS - 1;
    bool vertical_path = column == 7 || column == 8;
    bool horizontal_path = row == 5;
    bool plaza = row >= 4 && row <= 6 && column >= 6 && column <= 9;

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

static void lok_draw_room_tiles(lok_renderer *renderer)
{
    ki_td_cell_bounds visible = {
        0, 0, LOK_ROOM_COLUMNS, LOK_ROOM_ROWS
    };
    int row;
    int column;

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
            int index = lok_room_tile_index(column, row);
            lok_draw_cell(
                renderer, &renderer->world_view,
                &renderer->assets->hearthside_tiles, LOK_TILE_SIZE,
                LOK_TILE_SIZE, index, LOK_TILE_ATLAS_COLUMNS,
                (float)(column * LOK_TILE_SIZE),
                (float)(row * LOK_TILE_SIZE), 1.0f);
        }
    }
}

static size_t lok_collect_room_sprites(lok_scene_sprite *sprites,
                                       size_t capacity,
                                       const lok_game *game)
{
    static const lok_scene_sprite room_sprites[] = {
        {LOK_SCENE_PROP, 18, 54.0f, 112.0f},
        {LOK_SCENE_PROP, 18, 458.0f, 112.0f},
        {LOK_SCENE_PROP, 6, 256.0f, 105.0f},
        {LOK_SCENE_PROP, 12, 82.0f, 184.0f},
        {LOK_SCENE_PROP, 30, 448.0f, 190.0f},
        {LOK_SCENE_PROP, 19, 50.0f, 303.0f},
        {LOK_SCENE_PROP, 14, 118.0f, 304.0f},
        {LOK_SCENE_PROP, 15, 414.0f, 300.0f},
        {LOK_SCENE_PROP, 16, 470.0f, 304.0f},
        {LOK_SCENE_ENEMY, 2, 184.0f, 136.0f},
        {LOK_SCENE_ENEMY, 0, 374.0f, 166.0f},
        {LOK_SCENE_NPC, 3, 119.0f, 266.0f},
        {LOK_SCENE_NPC, 0, 414.0f, 263.0f},
    };
    size_t static_count = sizeof room_sprites / sizeof room_sprites[0];
    size_t count;
    size_t index;

    if (sprites == NULL || game == NULL || capacity < static_count + 1u) {
        return 0u;
    }
    for (index = 0u; index < static_count; ++index) {
        sprites[index] = room_sprites[index];
    }
    sprites[9].y -=
        (float)((game->simulation_tick / 10u) & 1u) * 2.0f;
    count = static_count;
    sprites[count] = (lok_scene_sprite){
        LOK_SCENE_PLAYER, 0, game->player_x, game->player_y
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
    static const int idle_durations[] = {180, 180, 180, 180};
    static const int walk_durations[] = {80, 80, 80, 80, 80, 80, 80, 80};
    static const int butt_durations[] = {70, 70, 55, 55, 80, 110};
    static const int fire_durations[] = {50, 45, 45, 65, 80, 100};
    static const int hurt_durations[] = {90, 110};
    static const int death_durations[] = {240, 520};

    if (game->vitality <= 0) {
        return 28 + lok_clip_frame(game->simulation_tick, death_durations, 2);
    }
    if (game->attack_animation_timer > 0.0f &&
        game->last_attack == LOK_ATTACK_RIFLE_BUTT) {
        return 12 + lok_timed_clip_frame(
            game->attack_animation_timer,
            LOK_RIFLE_BUTT_ANIMATION_SECONDS, butt_durations, 6);
    }
    if (game->attack_animation_timer > 0.0f &&
        game->last_attack == LOK_ATTACK_LASER) {
        return 18 + lok_timed_clip_frame(
            game->attack_animation_timer,
            LOK_RIFLE_FIRE_ANIMATION_SECONDS, fire_durations, 6);
    }
    if (game->hurt_animation_timer > 0.0f) {
        return 24 + lok_timed_clip_frame(
            game->hurt_animation_timer, LOK_HURT_ANIMATION_SECONDS,
            hurt_durations, 2);
    }
    if (game->player_moving) {
        return 4 + lok_clip_frame(game->simulation_tick, walk_durations, 8);
    }
    return lok_clip_frame(game->simulation_tick, idle_durations, 4);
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

static void lok_draw_player(lok_renderer *renderer, const lok_game *game)
{
    int direction = (int)game->facing;
    int local_frame = lok_player_local_frame(game);
    int column;
    int row;
    ki_td_rgba8 frame;

    if (direction < 0 || direction > 3) {
        direction = 0;
    }
    column = local_frame % LOK_PLAYER_COLUMNS;
    row = direction * 2 + local_frame / LOK_PLAYER_COLUMNS;
    frame = lok_rgba_asset_cell(&renderer->assets->player, LOK_PLAYER_CELL,
                                LOK_PLAYER_CELL, column, row);

    ki_td_soft_fill_ellipse(&renderer->backend, &renderer->world_view,
                            game->player_x, game->player_y - 3.0f,
                            18.0f, 6.0f, 0x071017u, 0.38f);
    ki_td_soft_rgba_pixel_art(
        &renderer->backend, &renderer->world_view,
        game->player_x - 32.0f, game->player_y - 60.0f, &frame, 1.0f);
}

static void lok_draw_room_sprites(lok_renderer *renderer,
                                  const lok_game *game)
{
    lok_scene_sprite sprites[14];
    size_t count = lok_collect_room_sprites(
        sprites, sizeof sprites / sizeof sprites[0], game);
    size_t index;

    for (index = 0u; index < count; ++index) {
        const lok_scene_sprite *sprite = &sprites[index];

        if (sprite->kind == LOK_SCENE_PLAYER) {
            lok_draw_player(renderer, game);
        } else if (sprite->kind == LOK_SCENE_PROP) {
            lok_draw_foot_sprite(renderer, &renderer->assets->world_props,
                                 sprite->index, 6, sprite->x, sprite->y);
        } else if (sprite->kind == LOK_SCENE_NPC) {
            lok_draw_foot_sprite(renderer, &renderer->assets->npcs,
                                 sprite->index, 4, sprite->x, sprite->y);
        } else {
            lok_draw_foot_sprite(renderer, &renderer->assets->enemies,
                                 sprite->index, 6, sprite->x, sprite->y);
        }
    }
}

static void lok_draw_attack_effect(lok_renderer *renderer,
                                   const lok_game *game)
{
    float direction_x;
    float direction_y;
    float effect_x;
    float effect_y;
    ki_td_rgba8 effect;

    lok_direction_vector(game->facing, &direction_x, &direction_y);
    effect_x = game->player_x + direction_x * 31.0f;
    effect_y = game->player_y + direction_y * 31.0f - 17.0f;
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
    lok_draw_room_tiles(renderer);
    lok_draw_room_sprites(renderer, game);
    lok_draw_laser(renderer, game);
    lok_draw_attack_effect(renderer, game);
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
