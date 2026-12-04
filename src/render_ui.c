/*
 * HUD, effects and the front-end screens. render.c owns the room and the
 * classic in-game overlays (dialogue, shop, Field Kit, transit, map); this
 * file owns everything the overhaul added around them.
 */
#include "render_internal.h"

#include "fx.h"
#include "kilix_ui.h"
#include "settings.h"
#include "shell.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LOK_UI_PANEL 0x08121cu
#define LOK_UI_PANEL_DEEP 0x050b12u
#define LOK_UI_COPPER 0xe77c29u
#define LOK_UI_COPPER_DIM 0x6e4424u
#define LOK_UI_GOLD 0xffd37au
#define LOK_UI_TEXT 0xf4ead5u
#define LOK_UI_MUTED 0x8fa6ad
#define LOK_UI_CYAN 0x66eaffu
#define LOK_UI_GREEN 0x69f7b2u
#define LOK_UI_RED 0xff6f61u

#define LOK_ICON_CONTINUE 0
#define LOK_ICON_NEW 1
#define LOK_ICON_SLOTS 2
#define LOK_ICON_SETTINGS 3
#define LOK_ICON_CONTROLS 4
#define LOK_ICON_GALLERY 5
#define LOK_ICON_RECORDS 6
#define LOK_ICON_QUIT 7
#define LOK_ICON_STORY 8
#define LOK_ICON_NORMAL 9
#define LOK_ICON_HARD 10
#define LOK_ICON_AUDIO 11

void lok_render_options_default(lok_render_options *options)
{
    if (options == NULL) return;
    options->screen_shake = true;
    options->flashes = true;
    options->reduced_motion = false;
    options->damage_numbers = true;
    options->show_hints = true;
}

void lok_render_options_from_settings(lok_render_options *options,
                                      const lok_settings *settings)
{
    if (options == NULL) return;
    lok_render_options_default(options);
    if (settings == NULL) return;
    options->screen_shake = settings->screen_shake;
    options->flashes = settings->flashes;
    options->reduced_motion = settings->reduced_motion;
    options->damage_numbers = settings->damage_numbers;
    options->show_hints = settings->show_hints;
}

/* ------------------------------------------------------------------ */
/* Small drawing helpers                                               */
/* ------------------------------------------------------------------ */

static sr_canvas *lok_ui_canvas(lok_renderer *renderer)
{
    sr_canvas *canvas = ki_td_soft_canvas(&renderer->backend);
    return canvas != NULL && canvas->px != NULL ? canvas : NULL;
}

static void lok_ui_hit(lok_renderer *renderer, int x, int y, int width,
                       int height, int id)
{
    lok_hit_rect *hit;
    if (renderer->hit_count >= LOK_MAX_HIT_RECTS) return;
    hit = &renderer->hits[renderer->hit_count++];
    hit->x = x;
    hit->y = y;
    hit->width = width;
    hit->height = height;
    hit->id = id;
}

int lok_renderer_hit_test(const lok_renderer *renderer, int x, int y)
{
    size_t index;
    if (renderer == NULL) return -1;
    for (index = renderer->hit_count; index > 0u; --index) {
        const lok_hit_rect *hit = &renderer->hits[index - 1u];
        if (x >= hit->x && y >= hit->y && x < hit->x + hit->width &&
            y < hit->y + hit->height)
            return hit->id;
    }
    return -1;
}

static bool lok_ui_pointer_in(const lok_renderer *renderer, int x, int y,
                              int width, int height)
{
    return renderer->pointer_active && renderer->pointer_x >= x &&
           renderer->pointer_y >= y && renderer->pointer_x < x + width &&
           renderer->pointer_y < y + height;
}

bool lok_renderer_screen_to_room(const lok_renderer *renderer, int x, int y,
                                 float *room_x, float *room_y)
{
    const ki_td_view *view;
    float lx;
    float ly;
    if (renderer == NULL || renderer->world_view.scale <= 0.0f) return false;
    view = &renderer->world_view;
    lx = ((float)x - (float)view->origin_x) / view->scale;
    ly = ((float)y - (float)view->origin_y) / view->scale;
    if (room_x != NULL) *room_x = lx;
    if (room_y != NULL) *room_y = ly;
    return lx >= 0.0f && ly >= 0.0f && lx < (float)LOK_ROOM_WIDTH &&
           ly < (float)LOK_ROOM_HEIGHT;
}

/* Darken the whole frame, for modal screens over a live picture. */
static void lok_ui_dim(lok_renderer *renderer, float alpha)
{
    sr_canvas *canvas = lok_ui_canvas(renderer);
    size_t count;
    size_t index;
    uint32_t keep;
    if (canvas == NULL) return;
    keep = (uint32_t)lroundf((1.0f - alpha) * 256.0f);
    count = (size_t)canvas->w * (size_t)canvas->h;
    for (index = 0u; index < count; ++index) {
        uint32_t pixel = canvas->px[index];
        uint32_t red = (((pixel >> 16) & 0xffu) * keep) >> 8;
        uint32_t green = (((pixel >> 8) & 0xffu) * keep) >> 8;
        uint32_t blue = ((pixel & 0xffu) * keep) >> 8;
        /* A cool tint keeps dimmed frames from going muddy brown. */
        blue += (24u * (256u - keep)) >> 8;
        if (blue > 255u) blue = 255u;
        canvas->px[index] = UINT32_C(0xff000000) | (red << 16) |
                            (green << 8) | blue;
    }
}

static void lok_ui_panel(lok_renderer *renderer, int x, int y, int width,
                         int height, uint32_t accent, float alpha)
{
    sr_canvas *canvas = lok_ui_canvas(renderer);
    int scale = lok_screen_text_scale(renderer);
    if (canvas == NULL) return;
    sr_fill_rect(canvas, (float)(x + 3 * scale), (float)(y + 4 * scale),
                 (float)width, (float)height, 0x000000u, 0.35f * alpha);
    sr_fill_rect(canvas, (float)x, (float)y, (float)width, (float)height,
                 LOK_UI_PANEL, 0.975f * alpha);
    sr_stroke_rect(canvas, (float)x + 0.5f, (float)y + 0.5f,
                   (float)width - 1.0f, (float)height - 1.0f,
                   (float)scale, LOK_UI_COPPER_DIM, alpha);
    sr_fill_rect(canvas, (float)x, (float)y, (float)width,
                 (float)(3 * scale), accent, alpha);
    /* Riveted corners, a nod to the salvaged-metal kit. */
    sr_fill_rect(canvas, (float)(x + 4 * scale), (float)(y + 7 * scale),
                 (float)(2 * scale), (float)(2 * scale), accent, 0.8f * alpha);
    sr_fill_rect(canvas, (float)(x + width - 6 * scale),
                 (float)(y + 7 * scale), (float)(2 * scale),
                 (float)(2 * scale), accent, 0.8f * alpha);
}

void lok_ui_draw_menu_icon(lok_renderer *renderer, int icon, int x, int y,
                           int size, float alpha)
{
    const kilix_asset_image *strip;
    ki_td_rgba8 cell;
    ki_td_view view;
    if (renderer == NULL || renderer->assets == NULL) return;
    strip = renderer->assets->menu_icons;
    if (!kilix_asset_image_is_valid(strip) || icon < 0 || icon >= 12) return;
    cell = ki_td_rgba8_make(strip->pixels + (size_t)icon * 32u * 4u, 32, 32);
    cell.stride = strip->stride;
    view = (ki_td_view){renderer->width, renderer->height, 1.0f, 0, 0, 0, 0};
    if (size == 32) {
        lok_draw_image(renderer, &view, (float)x, (float)y, &cell, alpha);
    } else if (size == 64) {
        view.scale = 2.0f;
        view.logical_width = renderer->width / 2;
        view.logical_height = renderer->height / 2;
        view.origin_x = x % 2;
        view.origin_y = y % 2;
        lok_draw_image(renderer, &view, (float)(x / 2), (float)(y / 2),
                       &cell, alpha);
    } else {
        ki_td_soft_rgba_resized(&renderer->backend, &view, (float)x,
                                (float)y, &cell, size, size, alpha);
    }
}

static int lok_ui_icon_size(const lok_renderer *renderer)
{
    return lok_screen_text_scale(renderer) >= 2 ? 32 : 16;
}

static void lok_ui_text(lok_renderer *renderer, int x, int y,
                        const char *text, uint32_t color, float alpha,
                        int scale)
{
    sr_canvas *canvas = lok_ui_canvas(renderer);
    if (canvas == NULL || text == NULL) return;
    lok_panel_text(canvas, (float)x, (float)y, text, color, alpha, scale);
}

static void lok_ui_text_center(lok_renderer *renderer, int center_x, int y,
                               const char *text, uint32_t color, float alpha,
                               int scale)
{
    lok_ui_text(renderer, center_x - sr_text_width(text, scale) / 2, y, text,
                color, alpha, scale);
}

static void lok_ui_text_right(lok_renderer *renderer, int right, int y,
                              const char *text, uint32_t color, float alpha,
                              int scale)
{
    lok_ui_text(renderer, right - sr_text_width(text, scale), y, text, color,
                alpha, scale);
}

/* Truncate with an ellipsis so text never leaves its box. */
static void lok_ui_fit(char *text, int max_width, int scale)
{
    size_t length = strlen(text);
    if (sr_text_width(text, scale) <= max_width) return;
    while (length > 3u) {
        text[length - 1u] = '\0';
        --length;
        if (sr_text_width(text, scale) +
                sr_text_width("..", scale) <= max_width) {
            (void)strcat(text, "..");
            return;
        }
    }
}

static void lok_ui_play_time(uint64_t ticks, char *buffer, size_t size)
{
    uint64_t seconds = ticks / (uint64_t)LOK_SIMULATION_HZ;
    (void)snprintf(buffer, size, "%u:%02u",
                   (unsigned)(seconds / 3600u),
                   (unsigned)((seconds / 60u) % 60u));
}

/* A labelled, selectable row. Returns the row rectangle's hover state. */
static void lok_ui_row(lok_renderer *renderer, int x, int y, int width,
                       int height, bool selected, bool enabled, int hit_id)
{
    sr_canvas *canvas = lok_ui_canvas(renderer);
    int scale = lok_screen_text_scale(renderer);
    bool hover = lok_ui_pointer_in(renderer, x, y, width, height);
    if (canvas == NULL) return;
    if (selected) {
        float pulse = 0.5f + 0.5f * sinf(renderer->ui_time * 5.0f);
        sr_fill_rect(canvas, (float)x, (float)y, (float)width,
                     (float)height, 0x1b3142u, 0.95f);
        sr_fill_rect(canvas, (float)x, (float)y, (float)(3 * scale),
                     (float)height, LOK_UI_COPPER, 1.0f);
        sr_stroke_rect(canvas, (float)x + 0.5f, (float)y + 0.5f,
                       (float)width - 1.0f, (float)height - 1.0f, 1.0f,
                       LOK_UI_COPPER, 0.35f + 0.35f * pulse);
    } else if (hover && enabled) {
        sr_fill_rect(canvas, (float)x, (float)y, (float)width,
                     (float)height, 0x13222f, 0.9f);
    }
    if (hit_id >= 0) lok_ui_hit(renderer, x, y, width, height, hit_id);
}

static void lok_ui_back_button(lok_renderer *renderer, int x, int y)
{
    int scale = lok_screen_text_scale(renderer);
    int width = sr_text_width("< BACK", scale) + 16 * scale;
    int height = 22 * scale;
    bool hover = lok_ui_pointer_in(renderer, x, y, width, height);
    sr_canvas *canvas = lok_ui_canvas(renderer);
    if (canvas == NULL) return;
    sr_fill_rect(canvas, (float)x, (float)y, (float)width, (float)height,
                 hover ? 0x1b3142u : 0x0d1a26u, 0.95f);
    sr_stroke_rect(canvas, (float)x + 0.5f, (float)y + 0.5f,
                   (float)width - 1.0f, (float)height - 1.0f, 1.0f,
                   LOK_UI_COPPER_DIM, 1.0f);
    lok_ui_text(renderer, x + 8 * scale, y + 3 * scale, "< BACK",
                hover ? LOK_UI_GOLD : LOK_UI_MUTED, 1.0f, scale);
    lok_ui_hit(renderer, x, y, width, height, LOK_HIT_BACK);
}

/* ------------------------------------------------------------------ */
/* HUD                                                                  */
/* ------------------------------------------------------------------ */

static void lok_ui_item(lok_renderer *renderer, const ki_td_view *view,
                        int index, float x, float y, float size, float alpha)
{
    float pixels = size * view->scale;
    if (fabsf(pixels - 32.0f) < 0.01f) {
        /* Native size: a straight pixel copy, no resampling. */
        ki_td_view screen = {renderer->width, renderer->height, 1.0f,
                             0, 0, 0, 0};
        lok_draw_cell(renderer, &screen, &renderer->assets->items, 32, 32,
                      index, 8, (float)ki_td_screen_x(view, x),
                      (float)ki_td_screen_y(view, y), alpha);
        return;
    }
    lok_draw_cell_resized(renderer, view, &renderer->assets->items, 32, 32,
                          index, 8, x, y, (int)lroundf(pixels),
                          (int)lroundf(pixels), alpha);
}

static void lok_ui_item_tinted(lok_renderer *renderer, const ki_td_view *view,
                               int index, float x, float y, float size,
                               uint32_t tint, float alpha)
{
    ki_td_rgba8 cell = lok_atlas_cell(&renderer->assets->items, 32, 32,
                                      index, 8);
    ki_td_soft_rgba_tinted(&renderer->backend, view, x, y, &cell,
                           (int)lroundf(size * view->scale),
                           (int)lroundf(size * view->scale), tint, alpha);
}

static int lok_ui_tool_icon(lok_tool tool)
{
    switch (tool) {
    case LOK_TOOL_ECHO_SCANNER: return 16;
    case LOK_TOOL_CINDER_CHARGES: return 17;
    case LOK_TOOL_FORGE_PAWS: return 18;
    case LOK_TOOL_MAGLINE: return 19;
    case LOK_TOOL_HEARTH_PRISM: return 20;
    case LOK_TOOL_ARCSTEP_SOLES: return 21;
    case LOK_TOOL_COUNT:
    default: return 16;
    }
}

static void lok_ui_minimap(lok_renderer *renderer, const ki_td_view *view,
                           const lok_game *game, float left, float top)
{
    const lok_world_room *current = lok_world_room_at(game->current_room);
    const int columns = 5;
    const int rows = 3;
    const float cell_w = 14.0f;
    const float cell_h = 8.0f;
    size_t index;
    if (current == NULL) return;
    ki_td_soft_fill_rect(&renderer->backend, view, left - 2.0f, top - 2.0f,
                         (float)columns * (cell_w + 2.0f) + 2.0f,
                         (float)rows * (cell_h + 2.0f) + 2.0f,
                         LOK_UI_PANEL_DEEP, 0.85f);
    for (index = 0u; index < lok_world_room_count; ++index) {
        const lok_world_room *room = lok_world_room_at(index);
        int dx;
        int dy;
        float x;
        float y;
        bool same_space;
        bool visited;
        uint32_t color;
        if (room == NULL) continue;
        if (current->kind == LOK_WORLD_LAIR) {
            same_space = room->kind == LOK_WORLD_LAIR &&
                         room->site != NULL && current->site != NULL &&
                         strcmp(room->site, current->site) == 0 &&
                         strcmp(room->layer, current->layer) == 0;
        } else if (current->kind == LOK_WORLD_CAVE) {
            same_space = index == game->current_room;
        } else {
            same_space = (room->kind == LOK_WORLD_OVERWORLD ||
                          room->kind == LOK_WORLD_SETTLEMENT) &&
                         strcmp(room->layer, current->layer) == 0;
        }
        if (!same_space) continue;
        dx = room->address_x - current->address_x;
        dy = room->address_y - current->address_y;
        if (dx < -columns / 2 || dx > columns / 2 || dy < -rows / 2 ||
            dy > rows / 2)
            continue;
        visited = lok_game_room_visited(game, index);
        x = left + (float)(dx + columns / 2) * (cell_w + 2.0f);
        y = top + (float)(dy + rows / 2) * (cell_h + 2.0f);
        if (index == game->current_room) {
            float pulse = 0.6f + 0.4f * sinf(renderer->ui_time * 6.0f);
            ki_td_soft_fill_rect(&renderer->backend, view, x, y, cell_w,
                                 cell_h, LOK_UI_GOLD, pulse);
            continue;
        }
        if (!visited) {
            ki_td_soft_fill_rect(&renderer->backend, view, x, y, cell_w,
                                 cell_h, 0x1c2a36u, 0.9f);
            continue;
        }
        color = room->kind == LOK_WORLD_SETTLEMENT ? 0x5fae7au :
                (lok_game_room_cleared(game, index) || room->enemy_count == 0u ?
                 0x2f6f86u : 0x8a4a3au);
        if (room->boss && !lok_game_room_cleared(game, index))
            color = 0xc0392bu;
        ki_td_soft_fill_rect(&renderer->backend, view, x, y, cell_w, cell_h,
                             color, 0.95f);
    }
}

void lok_ui_draw_hud(lok_renderer *renderer, const lok_game *game)
{
    ki_td_view view = lok_hud_view(renderer);
    sr_canvas *canvas = lok_ui_canvas(renderer);
    const lok_fx *fx = renderer->fx;
    int text_scale = view.scale >= 1.85f ? 2 : 1;
    int heart;
    int per_row;
    int rows;
    float heart_size = 16.0f;
    float heart_step = 15.0f;
    char label[64];
    const lok_world_room *room = lok_world_room_at(game->current_room);
    int left;
    int right;

    if (canvas == NULL) return;
    lok_fill_opaque_rect_px(renderer, 0, 0, renderer->width,
                            renderer->hud_height, 0x070d14u);
    /* Panel body from the shared UI kit, then a lit top edge and a copper
       floor line of our own. */
    {
        kilix_ui_style style;
        kilix_ui_style_init(&style);
        style.panel_color = 0x0c1620u;
        style.border_color = 0x0c1620u;
        style.accent_color = LOK_UI_COPPER;
        style.text_color = LOK_UI_TEXT;
        style.muted_color = LOK_UI_MUTED;
        style.panel_alpha = 1.0f;
        kilix_ui_draw_panel(&renderer->backend, &view,
                            (ki_td_rect){0, 0, LOK_ROOM_WIDTH,
                                         (int)LOK_HUD_LOGICAL_HEIGHT},
                            &style, NULL);
    }
    ki_td_soft_fill_rect(&renderer->backend, &view, 0.0f, 0.0f,
                         (float)LOK_ROOM_WIDTH, 1.0f, 0x23384au, 1.0f);
    ki_td_soft_fill_rect(&renderer->backend, &view, 0.0f,
                         LOK_HUD_LOGICAL_HEIGHT - 2.0f,
                         (float)LOK_ROOM_WIDTH, 2.0f, LOK_UI_COPPER, 1.0f);
    ki_td_soft_fill_rect(&renderer->backend, &view, 0.0f,
                         LOK_HUD_LOGICAL_HEIGHT - 3.0f,
                         (float)LOK_ROOM_WIDTH, 1.0f, 0x5a2e12u, 1.0f);

    /* Vitality: ember hearts, two rows once the bar grows past seven. */
    per_row = game->maximum_vitality > 7 ?
              (game->maximum_vitality + 1) / 2 : game->maximum_vitality;
    if (per_row < 1) per_row = 1;
    rows = game->maximum_vitality > per_row ? 2 : 1;
    if (per_row > 8) {
        heart_step = 112.0f / (float)per_row;
    }
    for (heart = 0; heart < game->maximum_vitality; ++heart) {
        int row = heart / per_row;
        int column = heart % per_row;
        float x = 6.0f + (float)column * heart_step;
        float y = (rows == 1 ? 9.0f : 2.0f) + (float)row * 15.0f;
        bool full = heart < game->vitality;
        bool fading = fx != NULL && !full &&
                      (float)heart < fx->vitality_lag;
        if (full) {
            float alpha = 1.0f;
            bool low = game->vitality * 3 <= game->maximum_vitality &&
                       game->vitality > 0;
            if (low && heart == game->vitality - 1) {
                alpha = 0.55f + 0.45f *
                        (0.5f + 0.5f * sinf(renderer->ui_time * 9.0f));
            }
            lok_ui_item(renderer, &view, 32, x, y, heart_size, alpha);
        } else if (fading) {
            lok_ui_item_tinted(renderer, &view, 32, x, y, heart_size,
                               0xffffffu, 0.7f);
        } else {
            lok_ui_item_tinted(renderer, &view, 32, x, y, heart_size,
                               0x2a3440u, 0.85f);
        }
    }

    /* Rifle charge: segmented cell bar with a laser-ready lamp. */
    {
        float bar_x = 8.0f;
        float bar_y = 38.0f;
        float bar_w = 104.0f;
        int cells = game->maximum_rifle_charge > 0 ?
                    game->maximum_rifle_charge : 1;
        float cell_w = bar_w / (float)cells;
        int cell;
        bool ready = lok_game_can_fire_laser(game);
        ki_td_soft_fill_rect(&renderer->backend, &view, bar_x - 1.0f,
                             bar_y - 1.0f, bar_w + 2.0f, 6.0f,
                             LOK_UI_PANEL_DEEP, 1.0f);
        for (cell = 0; cell < cells; ++cell) {
            bool lit = cell < game->rifle_charge;
            ki_td_soft_fill_rect(
                &renderer->backend, &view,
                bar_x + (float)cell * cell_w, bar_y,
                cell_w - (cell_w > 3.0f ? 1.0f : 0.0f), 4.0f,
                lit ? (game->beam_emitter_unlocked ? LOK_UI_CYAN :
                                                     0x3f7f8cu) :
                      0x1b2733u, 1.0f);
        }
        ki_td_soft_fill_circle(
            &renderer->backend, &view, bar_x + bar_w + 7.0f, bar_y + 2.0f,
            3.0f, ready ? LOK_UI_GREEN :
                  (game->beam_emitter_unlocked ? 0xffb347u : 0x3a4450u),
            1.0f);
        if (ready)
            ki_td_soft_fill_circle(
                &renderer->backend, &view, bar_x + bar_w + 7.0f,
                bar_y + 2.0f, 6.0f, LOK_UI_GREEN,
                0.18f + 0.12f * sinf(renderer->ui_time * 6.0f));
    }

    /* Equipped tool. */
    {
        float box_x = 132.0f;
        float box_y = 5.0f;
        bool unlocked = lok_game_tool_unlocked(game, game->selected_tool);
        ki_td_soft_fill_rect(&renderer->backend, &view, box_x, box_y, 36.0f,
                             36.0f, LOK_UI_PANEL_DEEP, 1.0f);
        ki_td_soft_fill_rect(&renderer->backend, &view, box_x, box_y, 36.0f,
                             1.0f, LOK_UI_COPPER, 1.0f);
        ki_td_soft_fill_rect(&renderer->backend, &view, box_x, box_y + 35.0f,
                             36.0f, 1.0f, LOK_UI_COPPER_DIM, 1.0f);
        ki_td_soft_fill_rect(&renderer->backend, &view, box_x, box_y, 1.0f,
                             36.0f, LOK_UI_COPPER_DIM, 1.0f);
        ki_td_soft_fill_rect(&renderer->backend, &view, box_x + 35.0f, box_y,
                             1.0f, 36.0f, LOK_UI_COPPER_DIM, 1.0f);
        if (unlocked) {
            lok_draw_cell(renderer, &view, &renderer->assets->items, 32, 32,
                          lok_ui_tool_icon(game->selected_tool), 8,
                          box_x + 2.0f, box_y + 2.0f,
                          game->tool_cooldown > 0.0f ? 0.45f : 1.0f);
        }
        left = ki_td_screen_x(&view, 174.0f);
        right = ki_td_screen_x(&view, 300.0f);
        lok_panel_guard_begin(left, right);
        (void)snprintf(label, sizeof label, "%s",
                       unlocked ? lok_game_tool_name(game->selected_tool) :
                                  "NO TOOL");
        lok_ui_fit(label, right - left, text_scale);
        lok_ui_text(renderer, left, ki_td_screen_y(&view, 6.0f), label,
                    unlocked ? LOK_UI_GOLD : LOK_UI_MUTED, 1.0f, text_scale);
        if (renderer->options.show_hints) {
            bool armed = (game->world_flags &
                          (uint64_t)LOK_WORLD_FLAG_SALVAGED_RIFLE) != 0u;
            bool laser = lok_game_can_fire_laser(game);
            /* The long hint, else a short one, else none: never clipped. */
            (void)snprintf(label, sizeof label, "%s",
                           !armed ? "FIND THE RIFLE" :
                           laser ? "Z LASER  E TOOL" : "Z STRIKE  E TOOL");
            if (sr_text_width(label, 1) > right - left)
                (void)snprintf(label, sizeof label, "%s",
                               !armed ? "NO RIFLE" :
                               laser ? "Z LASER" : "Z STRIKE");
            if (sr_text_width(label, 1) <= right - left)
                lok_ui_text(renderer, left,
                            ki_td_screen_y(&view,
                                           text_scale == 2 ? 26.0f : 24.0f),
                            label, LOK_UI_MUTED, 1.0f, 1);
        }
        lok_panel_guard_end();
    }

    /* Sparks and keys. */
    {
        int keys = game->circuit_keys;
        if (room != NULL && room->site_index >= 0 &&
            room->site_index < LOK_LAIR_SITE_COUNT)
            keys = game->lair_keys[room->site_index];
        lok_ui_item(renderer, &view, 34, 306.0f, 5.0f, 16.0f, 1.0f);
        lok_ui_item(renderer, &view, 24, 306.0f, 24.0f, 16.0f,
                    keys > 0 ? 1.0f : 0.35f);
        (void)snprintf(label, sizeof label, "%d", game->sparks);
        lok_ui_text(renderer, ki_td_screen_x(&view, 325.0f),
                    ki_td_screen_y(&view, 6.0f), label, LOK_UI_GOLD, 1.0f,
                    text_scale);
        (void)snprintf(label, sizeof label, "%d", keys);
        lok_ui_text(renderer, ki_td_screen_x(&view, 325.0f),
                    ki_td_screen_y(&view, 25.0f), label,
                    keys > 0 ? LOK_UI_TEXT : LOK_UI_MUTED, 1.0f, text_scale);
    }

    /* Minimap and the room name. */
    lok_ui_minimap(renderer, &view, game, 424.0f, 6.0f);
    /* Below double scale the name would sit on the minimap; the area
       banner already names each room on arrival. */
    if (room != NULL && view.scale >= 1.5f) {
        char name[48];
        int name_right = ki_td_screen_x(&view, 506.0f);
        int name_left = ki_td_screen_x(&view, 360.0f);
        lok_world_room_display_name(room, name, sizeof name);
        {
            /* "ROOTGLASS FOUNDRY BOSS" is a slug; the bar names the boss. */
            size_t length = strlen(name);
            if (length > 5u && strcmp(name + length - 5u, " BOSS") == 0)
                name[length - 5u] = '\0';
        }
        lok_ui_fit(name, name_right - name_left, 1);
        lok_panel_guard_begin(name_left, name_right);
        lok_ui_text_right(renderer, name_right,
                          ki_td_screen_y(&view, 38.0f) - 4, name,
                          LOK_UI_MUTED, 1.0f, 1);
        lok_panel_guard_end();
    }
}

/* ------------------------------------------------------------------ */
/* World and screen effects                                             */
/* ------------------------------------------------------------------ */

void lok_ui_enemy_flash(lok_renderer *renderer, const lok_game *game,
                        int enemy_index, const ki_td_rgba8 *image, float x,
                        float y)
{
    const lok_fx *fx = renderer->fx;
    sr_canvas *canvas;
    const ki_td_view *view = &renderer->world_view;
    float alpha;
    int row;
    int column;
    (void)game;
    if (fx == NULL || image == NULL || enemy_index < 0 ||
        enemy_index >= LOK_MAX_ROOM_ENEMIES ||
        fx->enemy_flash[enemy_index] <= 0.0f || !renderer->options.flashes ||
        !ki_td_rgba8_is_valid(image))
        return;
    canvas = lok_ui_canvas(renderer);
    if (canvas == NULL) return;
    alpha = fx->enemy_flash[enemy_index] / 0.14f;
    if (alpha > 1.0f) alpha = 1.0f;
    alpha *= 0.85f;
    for (row = 0; row < image->height; ++row) {
        const uint8_t *source = image->pixels + (size_t)row * image->stride;
        for (column = 0; column < image->width; ++column) {
            if (source[(size_t)column * 4u + 3u] < 96u) continue;
            {
                float sx = (float)ki_td_screen_x(view, x + (float)column);
                float sy = (float)ki_td_screen_y(view, y + (float)row);
                sr_fill_rect(canvas, sx, sy, view->scale, view->scale,
                             0xffffffu, alpha);
            }
        }
    }
}

void lok_ui_draw_world_fx(lok_renderer *renderer, const lok_game *game)
{
    const lok_fx *fx = renderer->fx;
    const ki_td_view *view = &renderer->world_view;
    sr_canvas *canvas = lok_ui_canvas(renderer);
    size_t index;
    (void)game;
    if (fx == NULL || canvas == NULL) return;
    for (index = 0u; index < fx->particle_count; ++index) {
        const lok_particle *particle = &fx->particles[index];
        float t = particle->max_life > 0.0f ?
                  particle->life / particle->max_life : 0.0f;
        float sx = (float)ki_td_screen_x(view, particle->x);
        float sy = (float)ki_td_screen_y(view, particle->y);
        float size = particle->size * view->scale;
        switch ((lok_particle_kind)particle->kind) {
        case LOK_PARTICLE_SPARK:
            sr_line(canvas, sx, sy,
                    sx - particle->vx * 0.03f * view->scale,
                    sy - particle->vy * 0.03f * view->scale,
                    size * 0.7f, particle->color, t, 0, 0);
            break;
        case LOK_PARTICLE_EMBER:
            sr_fill_circle(canvas, sx, sy, size * 2.2f, particle->color,
                           0.18f * t);
            sr_fill_circle(canvas, sx, sy, size * 0.8f, 0xfff0c0u, t);
            break;
        case LOK_PARTICLE_DUST:
            sr_fill_circle(canvas, sx, sy, size * (1.6f - t * 0.6f),
                           particle->color, 0.35f * t);
            break;
        case LOK_PARTICLE_GLINT:
            {
                float arm = size * (0.6f + 0.6f * t);
                sr_line(canvas, sx - arm, sy, sx + arm, sy, view->scale * 0.8f,
                        particle->color, t, 0, 0);
                sr_line(canvas, sx, sy - arm, sx, sy + arm, view->scale * 0.8f,
                        particle->color, t, 0, 0);
            }
            break;
        case LOK_PARTICLE_RING:
            sr_ring(canvas, sx, sy, size * (1.0f - t * 0.8f) + 2.0f,
                    view->scale * 1.5f * t + 1.0f, particle->color, t * 0.8f);
            break;
        case LOK_PARTICLE_AMBIENT:
        default:
            {
                float fade = t < 0.2f ? t / 0.2f :
                             (t > 0.8f ? (1.0f - t) / 0.2f : 1.0f);
                sr_fill_circle(canvas, sx, sy, size, particle->color,
                               0.55f * fade);
            }
            break;
        }
    }
    for (index = 0u; index < fx->popup_count; ++index) {
        const lok_popup *popup = &fx->popups[index];
        float t = popup->life / popup->max_life;
        int scale = lok_screen_text_scale(renderer) + (popup->large ? 1 : 0);
        float alpha = t > 0.3f ? 1.0f : t / 0.3f;
        float pop = 1.0f - t;
        int sx = ki_td_screen_x(view, popup->x);
        int sy = ki_td_screen_y(view, popup->y);
        if (pop < 0.12f && !renderer->options.reduced_motion)
            sy -= (int)lroundf((0.12f - pop) * 40.0f);
        sr_text_outlined(canvas,
                         (float)(sx - sr_text_width(popup->text, scale) / 2),
                         (float)sy, popup->text, popup->color, alpha, scale);
    }
}

static void lok_ui_vignette(lok_renderer *renderer, uint32_t color,
                            float strength)
{
    sr_canvas *canvas = lok_ui_canvas(renderer);
    int band;
    int bands = 10;
    int top = renderer->hud_height;
    int height = renderer->height - top;
    if (canvas == NULL || strength <= 0.0f) return;
    for (band = 0; band < bands; ++band) {
        float t = 1.0f - (float)band / (float)bands;
        float alpha = strength * t * t * 0.32f;
        int inset_x = band * renderer->width / 60;
        int inset_y = band * height / 40;
        int thickness_x = renderer->width / 60 + 1;
        int thickness_y = height / 40 + 1;
        sr_fill_rect(canvas, (float)inset_x, (float)(top + inset_y),
                     (float)(renderer->width - 2 * inset_x),
                     (float)thickness_y, color, alpha);
        sr_fill_rect(canvas, (float)inset_x,
                     (float)(top + height - inset_y - thickness_y),
                     (float)(renderer->width - 2 * inset_x),
                     (float)thickness_y, color, alpha);
        sr_fill_rect(canvas, (float)inset_x,
                     (float)(top + inset_y + thickness_y),
                     (float)thickness_x,
                     (float)(height - 2 * inset_y - 2 * thickness_y), color,
                     alpha);
        sr_fill_rect(canvas, (float)(renderer->width - inset_x - thickness_x),
                     (float)(top + inset_y + thickness_y),
                     (float)thickness_x,
                     (float)(height - 2 * inset_y - 2 * thickness_y), color,
                     alpha);
    }
}

static void lok_ui_notice_toast(lok_renderer *renderer, const lok_game *game)
{
    int scale = lok_screen_text_scale(renderer);
    int width;
    int height = 24 * scale;
    int x;
    int y;
    float alpha;
    char text[72];
    if (game->notice_timer <= 0.0f || game->notice[0] == '\0') return;
    if (game->dialogue_active || game->shop_active || game->inventory_active ||
        game->transit_active)
        return;
    alpha = game->notice_timer > 0.3f ? 1.0f : game->notice_timer / 0.3f;
    (void)snprintf(text, sizeof text, "%s", game->notice);
    lok_ui_fit(text, renderer->width - 40 * scale, scale);
    width = sr_text_width(text, scale) + 28 * scale;
    x = (renderer->width - width) / 2;
    y = renderer->hud_height + 10 * scale;
    {
        sr_canvas *canvas = lok_ui_canvas(renderer);
        if (canvas == NULL) return;
        sr_fill_rect(canvas, (float)x, (float)y, (float)width,
                     (float)height, LOK_UI_PANEL, 0.88f * alpha);
        sr_fill_rect(canvas, (float)x, (float)(y + height - scale),
                     (float)width, (float)scale, LOK_UI_GOLD, 0.8f * alpha);
    }
    lok_panel_guard_begin(x, x + width);
    lok_ui_text(renderer, x + 14 * scale, y + 4 * scale, text, LOK_UI_GOLD,
                alpha, scale);
    lok_panel_guard_end();
}

static void lok_ui_banner(lok_renderer *renderer, const lok_fx *fx)
{
    sr_canvas *canvas = lok_ui_canvas(renderer);
    int scale = lok_screen_text_scale(renderer);
    float t = fx->banner_timer;
    float alpha;
    int center = renderer->width / 2;
    int y = renderer->hud_height + (renderer->height - renderer->hud_height) /
                                   5;
    int title_scale = scale + 1;
    int width;
    if (canvas == NULL || t <= 0.0f || fx->banner_title[0] == '\0') return;
    if (fx->transition != LOK_TRANSITION_NONE) return;
    alpha = t > LOK_FX_BANNER_SECONDS - 0.4f ?
            (LOK_FX_BANNER_SECONDS - t) / 0.4f :
            (t < 0.6f ? t / 0.6f : 1.0f);
    if (sr_text_width(fx->banner_title, title_scale) >
        renderer->width - 40 * scale)
        title_scale = scale;
    width = sr_text_width(fx->banner_title, title_scale) + 80 * scale;
    if (width > renderer->width) width = renderer->width;
    sr_fill_rect(canvas, (float)(center - width / 2), (float)(y - 8 * scale),
                 (float)width, (float)(54 * scale), 0x02060au, 0.55f * alpha);
    sr_fill_rect(canvas, (float)(center - width / 2 + 20 * scale),
                 (float)(y + 16 * title_scale + 2 * scale),
                 (float)(width - 40 * scale), (float)scale, LOK_UI_COPPER,
                 alpha);
    lok_panel_guard_begin(center - width / 2, center + width / 2);
    lok_ui_text_center(renderer, center, y, fx->banner_title, LOK_UI_GOLD,
                       alpha, title_scale);
    lok_ui_text_center(renderer, center,
                       y + 16 * title_scale + 8 * scale,
                       fx->banner_subtitle, LOK_UI_MUTED, alpha, scale);
    lok_panel_guard_end();
}

static void lok_ui_boss_bar(lok_renderer *renderer, const lok_fx *fx)
{
    sr_canvas *canvas = lok_ui_canvas(renderer);
    int scale = lok_screen_text_scale(renderer);
    int width;
    int x;
    int y;
    int height = 7 * scale;
    float alpha = fx->boss_alpha;
    if (canvas == NULL || alpha <= 0.0f) return;
    width = renderer->width * 3 / 5;
    x = (renderer->width - width) / 2;
    y = renderer->height - 30 * scale;
    sr_fill_rect(canvas, (float)(x - 3 * scale), (float)(y - 20 * scale),
                 (float)(width + 6 * scale), (float)(height + 24 * scale),
                 0x02060au, 0.6f * alpha);
    lok_panel_guard_begin(x, x + width);
    lok_ui_text(renderer, x, y - 18 * scale, fx->boss_name, LOK_UI_GOLD,
                alpha, scale);
    {
        char phase[24];
        (void)snprintf(phase, sizeof phase, "PHASE %d", fx->boss_phase);
        lok_ui_text_right(renderer, x + width, y - 18 * scale, phase,
                          LOK_UI_MUTED, alpha, scale);
    }
    lok_panel_guard_end();
    sr_fill_rect(canvas, (float)x, (float)y, (float)width, (float)height,
                 0x1a0e10u, alpha);
    sr_fill_rect(canvas, (float)x, (float)y,
                 (float)width * fx->boss_ratio_lag, (float)height,
                 0xffe0a0u, 0.8f * alpha);
    sr_fill_rect(canvas, (float)x, (float)y, (float)width * fx->boss_ratio,
                 (float)height, 0xd9452bu, alpha);
    sr_fill_rect(canvas, (float)x, (float)y, (float)width * fx->boss_ratio,
                 (float)scale, 0xff9a6bu, alpha);
    sr_stroke_rect(canvas, (float)x - 0.5f, (float)y - 0.5f,
                   (float)width + 1.0f, (float)height + 1.0f, 1.0f,
                   LOK_UI_COPPER_DIM, alpha);
}

static void lok_ui_knockout(lok_renderer *renderer, const lok_game *game,
                            const lok_fx *fx)
{
    int scale = lok_screen_text_scale(renderer);
    float progress;
    float alpha;
    int y;
    if (game->knockout_timer <= 0.0f) return;
    progress = 1.0f - game->knockout_timer / LOK_KNOCKOUT_RECOVERY_SECONDS;
    alpha = progress < 0.2f ? progress / 0.2f : 1.0f;
    lok_ui_vignette(renderer, 0x2a0000u, 2.4f * alpha);
    {
        sr_canvas *canvas = lok_ui_canvas(renderer);
        if (canvas != NULL)
            sr_fill_rect(canvas, 0.0f, (float)renderer->hud_height,
                         (float)renderer->width,
                         (float)(renderer->height - renderer->hud_height),
                         0x120408u, 0.45f * alpha);
    }
    y = renderer->hud_height + (renderer->height - renderer->hud_height) / 3;
    lok_ui_text_center(renderer, renderer->width / 2, y, "KNOCKED DOWN",
                       LOK_UI_RED, alpha, scale + 1);
    lok_ui_text_center(renderer, renderer->width / 2, y + 40 * scale,
                       "KILIX SHAKES IT OFF AND GETS BACK UP...",
                       LOK_UI_TEXT, alpha, scale);
    if (fx != NULL && fx->knockout_spark_loss > 0) {
        char lost[48];
        (void)snprintf(lost, sizeof lost, "DROPPED %d SPARKS",
                       fx->knockout_spark_loss);
        lok_ui_text_center(renderer, renderer->width / 2, y + 62 * scale,
                           lost, LOK_UI_GOLD, alpha, scale);
    }
}

static void lok_ui_demo_badge(lok_renderer *renderer)
{
    sr_canvas *canvas = lok_ui_canvas(renderer);
    int scale = lok_screen_text_scale(renderer);
    float pulse = 0.55f + 0.45f * sinf(renderer->demo_time * 3.0f);
    int width = sr_text_width("PRESS ANY KEY", scale) + 30 * scale;
    int x = (renderer->width - width) / 2;
    int y = renderer->height - 40 * scale;
    if (canvas == NULL) return;
    sr_fill_rect(canvas, (float)x, (float)y, (float)width, (float)(26 * scale),
                 0x02060au, 0.7f);
    lok_ui_text_center(renderer, renderer->width / 2, y + 5 * scale,
                       "PRESS ANY KEY", LOK_UI_GOLD, pulse, scale);
    {
        /* Inside the play field's corner, never out in the letterbox. */
        int badge_x = ki_td_screen_x(&renderer->world_view, 0.0f) +
                      10 * scale;
        int badge_y = ki_td_screen_y(&renderer->world_view, 0.0f) +
                      10 * scale;
        sr_fill_rect(canvas, (float)badge_x, (float)badge_y,
                     (float)(sr_text_width("DEMO", scale) + 16 * scale),
                     (float)(22 * scale), LOK_UI_COPPER, 0.9f);
        lok_ui_text(renderer, badge_x + 8 * scale, badge_y + 3 * scale,
                    "DEMO", 0x1a0d05u, 1.0f, scale);
    }
}

void lok_ui_draw_screen_fx(lok_renderer *renderer, const lok_game *game)
{
    const lok_fx *fx = renderer->fx;
    sr_canvas *canvas = lok_ui_canvas(renderer);
    if (canvas == NULL) return;
    if (game->minigame_kind == LOK_MINIGAME_NONE) {
        lok_ui_notice_toast(renderer, game);
    }
    if (fx == NULL) {
        lok_ui_knockout(renderer, game, NULL);
        if (renderer->demo_overlay) lok_ui_demo_badge(renderer);
        return;
    }
    if (game->minigame_kind == LOK_MINIGAME_NONE) {
        bool low = game->vitality > 0 &&
                   game->vitality * 3 <= game->maximum_vitality;
        float glow = renderer->options.flashes ? fx->hurt_glow : 0.0f;
        if (low)
            glow += 0.35f + 0.25f * sinf(fx->time * 4.5f);
        lok_ui_vignette(renderer, 0xb0141eu, glow);
        if (fx->white_flash > 0.0f && renderer->options.flashes)
            sr_fill_rect(canvas, 0.0f, (float)renderer->hud_height,
                         (float)renderer->width,
                         (float)(renderer->height - renderer->hud_height),
                         0xfff6e0u, fx->white_flash * 0.6f);
        lok_ui_boss_bar(renderer, fx);
        lok_ui_banner(renderer, fx);
        lok_ui_knockout(renderer, game, fx);
    }
    if (renderer->demo_overlay) lok_ui_demo_badge(renderer);
}

/* ------------------------------------------------------------------ */
/* Room transitions                                                     */
/* ------------------------------------------------------------------ */

static bool lok_ui_transition_buffers(lok_renderer *renderer)
{
    size_t pixels = (size_t)renderer->width * (size_t)renderer->height;
    if (renderer->transition_from != NULL &&
        renderer->transition_pixels == pixels)
        return true;
    free(renderer->transition_from);
    free(renderer->transition_scratch);
    renderer->transition_from = malloc(pixels * sizeof(uint32_t));
    renderer->transition_scratch = malloc(pixels * sizeof(uint32_t));
    renderer->transition_pixels = pixels;
    if (renderer->transition_from == NULL ||
        renderer->transition_scratch == NULL) {
        free(renderer->transition_from);
        free(renderer->transition_scratch);
        renderer->transition_from = NULL;
        renderer->transition_scratch = NULL;
        renderer->transition_pixels = 0u;
        return false;
    }
    return true;
}

void lok_ui_capture_transition(lok_renderer *renderer)
{
    sr_canvas *canvas = lok_ui_canvas(renderer);
    struct lok_fx *fx = renderer->fx;
    if (fx == NULL || !fx->transition_pending) return;
    fx->transition_pending = false;
    if (canvas == NULL || !lok_ui_transition_buffers(renderer)) {
        fx->transition = LOK_TRANSITION_NONE;
        return;
    }
    (void)memcpy(renderer->transition_from, canvas->px,
                 renderer->transition_pixels * sizeof(uint32_t));
}

static float lok_ui_ease(float t)
{
    /* Keep acceleration continuous as the room camera leaves and settles. */
    return t * t * t * (t * (6.0f * t - 15.0f) + 10.0f);
}

void lok_ui_apply_transition(lok_renderer *renderer)
{
    const lok_fx *fx = renderer->fx;
    sr_canvas *canvas = lok_ui_canvas(renderer);
    int x0;
    int y0;
    int width;
    int height;
    int row;
    float progress;
    if (fx == NULL || canvas == NULL ||
        fx->transition == LOK_TRANSITION_NONE ||
        renderer->transition_from == NULL ||
        renderer->transition_pixels !=
            (size_t)renderer->width * (size_t)renderer->height)
        return;
    progress = lok_ui_ease(lok_fx_transition_progress(fx));
    x0 = renderer->world_view.origin_x;
    y0 = renderer->world_view.origin_y;
    width = (int)lroundf((float)LOK_ROOM_WIDTH * renderer->world_view.scale);
    height = (int)lroundf((float)LOK_ROOM_HEIGHT * renderer->world_view.scale);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x0 + width > renderer->width) width = renderer->width - x0;
    if (y0 + height > renderer->height) height = renderer->height - y0;
    if (width <= 0 || height <= 0) return;
    if (fx->transition == LOK_TRANSITION_FADE) {
        /* Old frame fades to black, then the new one fades up. */
        float alpha;
        bool old_half = progress < 0.5f;
        int column;
        alpha = old_half ? 1.0f - progress * 2.0f : (progress - 0.5f) * 2.0f;
        for (row = y0; row < y0 + height; ++row) {
            uint32_t *line = canvas->px + (size_t)row * (size_t)canvas->w;
            const uint32_t *from = renderer->transition_from +
                                   (size_t)row * (size_t)renderer->width;
            uint32_t keep = (uint32_t)lroundf(alpha * 256.0f);
            for (column = x0; column < x0 + width; ++column) {
                uint32_t pixel = old_half ? from[column] : line[column];
                uint32_t red = (((pixel >> 16) & 0xffu) * keep) >> 8;
                uint32_t green = (((pixel >> 8) & 0xffu) * keep) >> 8;
                uint32_t blue = ((pixel & 0xffu) * keep) >> 8;
                line[column] = UINT32_C(0xff000000) | (red << 16) |
                               (green << 8) | blue;
            }
        }
        return;
    }
    /* Slide: copy the freshly drawn room aside, then lay both out. */
    for (row = y0; row < y0 + height; ++row)
        (void)memcpy(renderer->transition_scratch +
                         (size_t)row * (size_t)renderer->width + (size_t)x0,
                     canvas->px + (size_t)row * (size_t)canvas->w +
                         (size_t)x0,
                     (size_t)width * sizeof(uint32_t));
    if (fx->transition_dx != 0) {
        int shift = (int)lroundf(progress * (float)width);
        for (row = y0; row < y0 + height; ++row) {
            uint32_t *line = canvas->px + (size_t)row * (size_t)canvas->w;
            const uint32_t *from = renderer->transition_from +
                                   (size_t)row * (size_t)renderer->width;
            const uint32_t *to = renderer->transition_scratch +
                                 (size_t)row * (size_t)renderer->width;
            int column;
            for (column = 0; column < width; ++column) {
                int source;
                if (fx->transition_dx > 0) {
                    source = column + shift;
                    line[x0 + column] = source < width ?
                        from[x0 + source] : to[x0 + source - width];
                } else {
                    source = column - shift;
                    line[x0 + column] = source >= 0 ?
                        from[x0 + source] : to[x0 + source + width];
                }
            }
        }
    } else {
        int shift = (int)lroundf(progress * (float)height);
        for (row = 0; row < height; ++row) {
            uint32_t *line = canvas->px + (size_t)(y0 + row) *
                                          (size_t)canvas->w + (size_t)x0;
            int source;
            const uint32_t *from_line;
            if (fx->transition_dy > 0) {
                source = row + shift;
                from_line = source < height ?
                    renderer->transition_from +
                        (size_t)(y0 + source) * (size_t)renderer->width :
                    renderer->transition_scratch +
                        (size_t)(y0 + source - height) *
                        (size_t)renderer->width;
            } else {
                source = row - shift;
                from_line = source >= 0 ?
                    renderer->transition_from +
                        (size_t)(y0 + source) * (size_t)renderer->width :
                    renderer->transition_scratch +
                        (size_t)(y0 + source + height) *
                        (size_t)renderer->width;
            }
            (void)memcpy(line, from_line + x0,
                         (size_t)width * sizeof(uint32_t));
        }
    }
}

/* ------------------------------------------------------------------ */
/* Front-end screens                                                    */
/* ------------------------------------------------------------------ */

static uint32_t lok_ui_hash(uint32_t value)
{
    value ^= value >> 16;
    value *= UINT32_C(0x7feb352d);
    value ^= value >> 15;
    value *= UINT32_C(0x846ca68b);
    value ^= value >> 16;
    return value;
}

/* Embers rising over the title art; a pure function of time. */
static void lok_ui_title_embers(lok_renderer *renderer, float time)
{
    sr_canvas *canvas = lok_ui_canvas(renderer);
    int index;
    int count = renderer->options.reduced_motion ? 18 : 56;
    if (canvas == NULL) return;
    for (index = 0; index < count; ++index) {
        uint32_t seed = lok_ui_hash((uint32_t)index * 2654435761u + 17u);
        float x0 = (float)(seed % 1000u) / 1000.0f;
        float speed = 18.0f + (float)((seed >> 10) % 40u);
        float phase = (float)((seed >> 16) % 997u);
        float span = (float)renderer->height + 40.0f;
        float y = (float)renderer->height + 20.0f -
                  fmodf(time * speed + phase, span);
        float x = x0 * (float)renderer->width +
                  sinf(time * 0.7f + (float)index) * 14.0f;
        float life = 1.0f - (((float)renderer->height + 20.0f - y) / span);
        float radius = 1.0f + (float)((seed >> 4) % 3u) * 0.6f;
        uint32_t color = (seed & 1u) != 0u ? 0xffa040u : 0xffd37au;
        if (renderer->height >= 650) radius *= 1.6f;
        sr_fill_circle(canvas, x, y, radius * 3.0f, color, 0.10f * life);
        sr_fill_circle(canvas, x, y, radius, color, 0.85f * life);
    }
}

static void lok_ui_title_backdrop(lok_renderer *renderer, float time,
                                  bool dim)
{
    ki_td_soft_clear(&renderer->backend, UINT32_C(0x020914));
    lok_draw_cinematic_plate(renderer, renderer->assets->title_screen, 1.0f);
    lok_ui_title_embers(renderer, time);
    if (dim) lok_ui_dim(renderer, 0.55f);
}

static int lok_ui_title_icon(lok_title_item item)
{
    switch (item) {
    case LOK_TITLE_CONTINUE: return LOK_ICON_CONTINUE;
    case LOK_TITLE_NEW_GAME: return LOK_ICON_NEW;
    case LOK_TITLE_LOAD_GAME: return LOK_ICON_SLOTS;
    case LOK_TITLE_SETTINGS: return LOK_ICON_SETTINGS;
    case LOK_TITLE_CONTROLS: return LOK_ICON_CONTROLS;
    case LOK_TITLE_RECORDS: return LOK_ICON_RECORDS;
    case LOK_TITLE_GALLERY: return LOK_ICON_GALLERY;
    case LOK_TITLE_QUIT: return LOK_ICON_QUIT;
    case LOK_TITLE_ITEM_COUNT:
    default: return LOK_ICON_CONTINUE;
    }
}

static void lok_ui_slot_line(const lok_slot_summary *summary, char *buffer,
                             size_t size)
{
    char time[16];
    if (summary->unreadable) {
        (void)snprintf(buffer, size, "UNREADABLE SAVE");
        return;
    }
    if (!summary->exists) {
        (void)snprintf(buffer, size, "EMPTY");
        return;
    }
    lok_ui_play_time(summary->play_ticks, time, sizeof time);
    (void)snprintf(buffer, size, "%s  %d%%  BEACONS %d/6", time,
                   summary->completion_percent, summary->beacons);
}

static void lok_ui_render_title(lok_renderer *renderer,
                                const lok_shell *shell)
{
    int scale = lok_screen_text_scale(renderer);
    int icon = lok_ui_icon_size(renderer);
    int row_height = icon + 8 * scale;
    int panel_x = renderer->width / 12;
    int panel_width;
    int panel_height;
    int panel_y;
    int item;
    int y;
    char detail[96];

    lok_ui_title_backdrop(renderer, shell->clock, false);
    panel_width = 300 * scale;
    if (panel_width > renderer->width - 2 * panel_x)
        panel_width = renderer->width - 2 * panel_x;
    panel_height = LOK_TITLE_ITEM_COUNT * row_height + 46 * scale;
    panel_y = renderer->height - panel_height - renderer->height / 40;
    if (panel_y < renderer->height * 2 / 5)
        panel_y = renderer->height * 2 / 5;
    /*
     * Short windows at text scale 2 (1000x650, 1152x720) cannot hold eight
     * full-height rows below the logo: QUIT and the detail line used to run
     * off the bottom. Close the rows up first, down to the icon's own height,
     * and only then lift the panel.
     */
    if (panel_y + panel_height > renderer->height - 2) {
        int fit = (renderer->height - 2 - panel_y - 46 * scale) /
                  LOK_TITLE_ITEM_COUNT;
        int least = icon + 2 * scale;
        row_height = fit > least ? fit : least;
        panel_height = LOK_TITLE_ITEM_COUNT * row_height + 46 * scale;
        if (panel_y + panel_height > renderer->height - 2)
            panel_y = renderer->height - 2 - panel_height;
        if (panel_y < 0) panel_y = 0;
    }
    lok_ui_panel(renderer, panel_x, panel_y, panel_width, panel_height,
                 LOK_UI_COPPER, 1.0f);
    lok_panel_guard_begin(panel_x, panel_x + panel_width);
    y = panel_y + 10 * scale;
    for (item = 0; item < LOK_TITLE_ITEM_COUNT; ++item) {
        bool enabled = lok_shell_title_item_enabled(shell,
                                                    (lok_title_item)item);
        bool selected = shell->title_cursor == item;
        lok_ui_row(renderer, panel_x + 6 * scale, y,
                   panel_width - 12 * scale, row_height - 2 * scale,
                   selected, enabled, enabled ? LOK_HIT_ROW(item) : -1);
        lok_ui_draw_menu_icon(renderer,
                              lok_ui_title_icon((lok_title_item)item),
                              panel_x + 14 * scale,
                              y + (row_height - 2 * scale - icon) / 2, icon,
                              enabled ? 1.0f : 0.3f);
        lok_ui_text(renderer, panel_x + 22 * scale + icon,
                    y + (row_height - 2 * scale - 16 * scale) / 2,
                    lok_shell_title_label((lok_title_item)item),
                    !enabled ? 0x4a5560u :
                    selected ? LOK_UI_GOLD : LOK_UI_TEXT, 1.0f, scale);
        y += row_height;
    }
    detail[0] = '\0';
    switch ((lok_title_item)shell->title_cursor) {
    case LOK_TITLE_CONTINUE: {
        unsigned int slot = lok_shell_continue_slot(shell);
        if (slot != 0u) {
            char line[64];
            lok_ui_slot_line(&shell->slots[slot - 1u], line, sizeof line);
            (void)snprintf(detail, sizeof detail, "SLOT %u  %s", slot, line);
        }
        break;
    }
    case LOK_TITLE_NEW_GAME:
        (void)snprintf(detail, sizeof detail, "BEGIN AT THE COLD SPARK");
        break;
    case LOK_TITLE_LOAD_GAME:
        (void)snprintf(detail, sizeof detail, "THREE JOURNEY SLOTS");
        break;
    case LOK_TITLE_SETTINGS:
        (void)snprintf(detail, sizeof detail,
                       "AUDIO, DIFFICULTY, MOTION, DISPLAY");
        break;
    case LOK_TITLE_CONTROLS:
        (void)snprintf(detail, sizeof detail, "KEYBOARD, MOUSE, GAMEPAD");
        break;
    case LOK_TITLE_RECORDS:
        (void)snprintf(detail, sizeof detail, "PROGRESS AND BEST SCORES");
        break;
    case LOK_TITLE_GALLERY:
        (void)snprintf(detail, sizeof detail, "REPLAY THE STORY PLATES");
        break;
    case LOK_TITLE_QUIT:
    case LOK_TITLE_ITEM_COUNT:
    default:
        break;
    }
    lok_ui_fit(detail, panel_width - 28 * scale, scale);
    lok_ui_text(renderer, panel_x + 14 * scale, y + 6 * scale, detail,
                LOK_UI_CYAN, 1.0f, scale);
    lok_panel_guard_end();
    if (shell->message[0] != '\0') {
        char message[96];
        (void)snprintf(message, sizeof message, "%s", shell->message);
        lok_ui_fit(message, renderer->width - panel_x - panel_width -
                                24 * scale, 1);
        lok_ui_text_right(renderer, renderer->width - 12 * scale,
                          renderer->height - 40 * scale, message,
                          LOK_UI_GOLD, 1.0f, 1);
    }
    lok_ui_text_right(renderer, renderer->width - 10 * scale,
                      renderer->height - 20 * scale,
                      "V0.2.4  ARROWS  MOUSE  GAMEPAD", 0x6f8790u, 1.0f, 1);
}

static void lok_ui_render_slots(lok_renderer *renderer,
                                const lok_shell *shell)
{
    int scale = lok_screen_text_scale(renderer);
    int width = renderer->width * 3 / 5;
    int card_height = 58 * scale;
    int height;
    int x;
    int y;
    unsigned int slot;
    if (width < 420 * scale) width = 420 * scale;
    if (width > renderer->width - 24 * scale)
        width = renderer->width - 24 * scale;
    height = 3 * (card_height + 8 * scale) + 80 * scale;
    if (height > renderer->height - 8) height = renderer->height - 8;
    x = (renderer->width - width) / 2;
    y = (renderer->height - height) / 2;
    lok_ui_title_backdrop(renderer, shell->clock, true);
    lok_ui_panel(renderer, x, y, width, height, LOK_UI_COPPER, 1.0f);
    lok_panel_guard_begin(x, x + width);
    lok_ui_text(renderer, x + 16 * scale, y + 12 * scale,
                shell->slots_for_new_game ? "NEW JOURNEY - CHOOSE A SLOT" :
                                            "LOAD JOURNEY",
                LOK_UI_GOLD, 1.0f, scale);
    for (slot = 0u; slot < 3u; ++slot) {
        const lok_slot_summary *summary = &shell->slots[slot];
        int card_y = y + 40 * scale + (int)slot * (card_height + 8 * scale);
        bool selected = shell->slot_cursor == (int)slot;
        bool usable = shell->slots_for_new_game || summary->exists;
        char line[96];
        char time[16];
        lok_ui_row(renderer, x + 10 * scale, card_y, width - 20 * scale,
                   card_height, selected, usable, LOK_HIT_ROW(slot));
        lok_ui_draw_menu_icon(renderer,
                              summary->exists ? LOK_ICON_CONTINUE :
                                                LOK_ICON_NEW,
                              x + 18 * scale, card_y + 6 * scale,
                              lok_ui_icon_size(renderer),
                              usable ? 1.0f : 0.3f);
        (void)snprintf(line, sizeof line, "SLOT %u", slot + 1u);
        lok_ui_text(renderer, x + 26 * scale + lok_ui_icon_size(renderer),
                    card_y + 6 * scale, line,
                    selected ? LOK_UI_GOLD : LOK_UI_TEXT, 1.0f, scale);
        if (summary->exists) {
            (void)snprintf(line, sizeof line, "%s", summary->area);
            lok_ui_fit(line, width / 2 - 20 * scale, scale);
            lok_ui_text_right(renderer, x + width - 20 * scale,
                              card_y + 6 * scale, line, LOK_UI_CYAN, 1.0f,
                              scale);
            lok_ui_play_time(summary->play_ticks, time, sizeof time);
            (void)snprintf(line, sizeof line,
                           "TIME %s   BEACONS %d/6   TOOLS %d/6   %d%%",
                           time, summary->beacons, summary->tools,
                           summary->completion_percent);
        } else if (summary->unreadable) {
            (void)snprintf(line, sizeof line,
                           "UNREADABLE - A NEW JOURNEY WILL REPLACE IT");
        } else {
            (void)snprintf(line, sizeof line,
                           shell->slots_for_new_game ?
                           "EMPTY - BEGIN THE COLD SPARK" : "EMPTY");
        }
        lok_ui_fit(line, width - 60 * scale - lok_ui_icon_size(renderer),
                   scale);
        lok_ui_text(renderer, x + 26 * scale + lok_ui_icon_size(renderer),
                    card_y + 30 * scale, line,
                    summary->exists ? LOK_UI_TEXT : LOK_UI_MUTED, 1.0f,
                    scale);
    }
    lok_panel_guard_end();
    lok_ui_back_button(renderer, x + 12 * scale,
                       y + height - 30 * scale);
}

static void lok_ui_volume_bar(lok_renderer *renderer, int x, int y,
                              int volume, bool selected)
{
    sr_canvas *canvas = lok_ui_canvas(renderer);
    int scale = lok_screen_text_scale(renderer);
    int step;
    if (canvas == NULL) return;
    for (step = 0; step < LOK_SETTINGS_VOLUME_MAX; ++step) {
        float h = (float)(6 + step) * (float)scale;
        bool lit = step < volume;
        sr_fill_rect(canvas, (float)(x + step * 9 * scale),
                     (float)y + 16.0f * (float)scale - h,
                     (float)(6 * scale), h,
                     lit ? (selected ? LOK_UI_GOLD : LOK_UI_COPPER) :
                           0x22303cu, 1.0f);
    }
}

static void lok_ui_render_settings(lok_renderer *renderer,
                                   const lok_shell *shell,
                                   const lok_settings *settings,
                                   const lok_game *game)
{
    int scale = lok_screen_text_scale(renderer);
    int row_height = 24 * scale;
    int width = 520 * scale;
    int height = LOK_SETTING_ROW_COUNT * row_height + 110 * scale;
    int x;
    int y;
    int row;
    int value_x;
    if (width > renderer->width - 16) width = renderer->width - 16;
    if (height > renderer->height - 8) {
        row_height = (renderer->height - 8 - 110 * scale) /
                     LOK_SETTING_ROW_COUNT;
        height = renderer->height - 8;
    }
    x = (renderer->width - width) / 2;
    y = (renderer->height - height) / 2;
    if (shell->back_screen != LOK_SHELL_TITLE && game != NULL) {
        lok_render_frame(renderer, game);
        lok_ui_dim(renderer, 0.6f);
    } else {
        lok_ui_title_backdrop(renderer, shell->clock, true);
    }
    lok_ui_panel(renderer, x, y, width, height, LOK_UI_CYAN, 1.0f);
    lok_panel_guard_begin(x, x + width);
    lok_ui_draw_menu_icon(renderer, LOK_ICON_SETTINGS, x + 12 * scale,
                          y + 8 * scale, 16 * scale, 1.0f);
    lok_ui_text(renderer, x + 34 * scale, y + 10 * scale, "SETTINGS",
                LOK_UI_GOLD, 1.0f, scale);
    value_x = x + width / 2;
    for (row = 0; row < LOK_SETTING_ROW_COUNT; ++row) {
        int row_y = y + 34 * scale + row * row_height;
        bool selected = shell->settings_cursor == row;
        char value[64];
        int arrow_w = 16 * scale;
        int text_y = row_y + (row_height - 16 * scale) / 2;
        lok_ui_row(renderer, x + 8 * scale, row_y, width - 16 * scale,
                   row_height - 2 * scale, selected, true, LOK_HIT_ROW(row));
        lok_ui_text(renderer, x + 18 * scale, text_y,
                    lok_setting_row_label((lok_setting_row)row),
                    selected ? LOK_UI_GOLD : LOK_UI_TEXT, 1.0f, scale);
        /* < value > with clickable arrows. */
        lok_ui_text(renderer, value_x, text_y, "<",
                    selected ? LOK_UI_COPPER : 0x4a5560u, 1.0f, scale);
        lok_ui_hit(renderer, value_x - 4 * scale, row_y, arrow_w + 4 * scale,
                   row_height, LOK_HIT_DECREMENT(row));
        lok_ui_text_right(renderer, x + width - 18 * scale, text_y, ">",
                          selected ? LOK_UI_COPPER : 0x4a5560u, 1.0f, scale);
        lok_ui_hit(renderer, x + width - 18 * scale - arrow_w, row_y,
                   arrow_w + 8 * scale, row_height, LOK_HIT_INCREMENT(row));
        if (row == LOK_SETTING_MUSIC || row == LOK_SETTING_EFFECTS ||
            row == LOK_SETTING_AMBIENCE) {
            int volume = row == LOK_SETTING_MUSIC ? settings->music_volume :
                         row == LOK_SETTING_EFFECTS ?
                         settings->effects_volume : settings->ambience_volume;
            char percent[8];
            lok_ui_volume_bar(renderer, value_x + 18 * scale, text_y, volume,
                              selected);
            (void)snprintf(percent, sizeof percent, "%d%%", volume * 10);
            lok_ui_text_right(renderer, x + width - 40 * scale, text_y,
                              percent, LOK_UI_TEXT, 1.0f, scale);
        } else {
            int icon = -1;
            lok_setting_row_value(settings, (lok_setting_row)row, value,
                                  sizeof value);
            if (row == LOK_SETTING_DIFFICULTY)
                icon = settings->difficulty == LOK_DIFFICULTY_STORY ?
                       LOK_ICON_STORY :
                       settings->difficulty == LOK_DIFFICULTY_HARD ?
                       LOK_ICON_HARD : LOK_ICON_NORMAL;
            lok_ui_fit(value, x + width - 44 * scale - value_x - 18 * scale -
                                  (icon >= 0 ? 20 * scale : 0), scale);
            if (icon >= 0)
                lok_ui_draw_menu_icon(renderer, icon, value_x + 18 * scale,
                                      row_y + (row_height - 16 * scale) / 2,
                                      16 * scale, 1.0f);
            lok_ui_text(renderer,
                        value_x + 18 * scale + (icon >= 0 ? 20 * scale : 0),
                        text_y, value,
                        strcmp(value, "OFF") == 0 ? LOK_UI_MUTED : LOK_UI_CYAN,
                        1.0f, scale);
        }
    }
    {
        int help_y = y + 40 * scale + LOK_SETTING_ROW_COUNT * row_height;
        char help[96];
        lok_setting_row row_id = (lok_setting_row)shell->settings_cursor;
        (void)snprintf(help, sizeof help, "%s",
                       row_id == LOK_SETTING_DIFFICULTY ?
                       lok_difficulty_summary(settings->difficulty) :
                       lok_setting_row_help(row_id));
        lok_ui_fit(help, width - 32 * scale, scale);
        lok_ui_text(renderer, x + 16 * scale, help_y, help, LOK_UI_MUTED,
                    1.0f, scale);
        lok_ui_text_right(renderer, x + width - 16 * scale,
                          y + height - 26 * scale, "LEFT/RIGHT CHANGE",
                          0x6f8790u, 1.0f, 1);
    }
    lok_panel_guard_end();
    lok_ui_back_button(renderer, x + 12 * scale, y + height - 30 * scale);
}

static void lok_ui_render_controls(lok_renderer *renderer,
                                   const lok_shell *shell,
                                   const lok_game *game)
{
    static const char *const keyboard[][2] = {
        {"ARROWS / WASD", "MOVE, MENUS"},
        {"SPACE / Z", "LASER OR STRIKE"},
        {"E", "USE TOOL"},
        {"[ / ]", "CYCLE TOOLS"},
        {"ENTER / X", "TALK, BUY, CONFIRM"},
        {"TAB / I", "FIELD KIT"},
        {"M", "FIELD MAP"},
        {"P / ESC", "PAUSE"},
        {"H / ?", "CONTROLS"},
        {"V", "MUTE"},
        {"C", "CINEMATICS"},
        {"Q", "SAVE AND QUIT"},
    };
    static const char *const pointer[][2] = {
        {"LEFT CLICK", "AIM AND ATTACK"},
        {"RIGHT CLICK", "AIM AND USE TOOL"},
        {"WHEEL", "CYCLE TOOLS"},
        {"MIDDLE CLICK", "TALK"},
        {"STICK / DPAD", "MOVE"},
        {"PAD A", "ATTACK, CONFIRM"},
        {"PAD B", "TALK, BACK"},
        {"PAD X / Y", "TOOL / FIELD KIT"},
        {"START / BACK", "PAUSE / MAP"},
        {"LB / RB", "CYCLE TOOLS"},
    };
    int scale = lok_screen_text_scale(renderer);
    int line = 19 * scale;
    int width = renderer->width - 40 * scale;
    int height = renderer->height - 30 * scale;
    int x = 20 * scale;
    int y = 15 * scale;
    int column_width;
    size_t index;
    if (shell->back_screen != LOK_SHELL_TITLE && game != NULL) {
        lok_render_frame(renderer, game);
        lok_ui_dim(renderer, 0.6f);
    } else {
        lok_ui_title_backdrop(renderer, shell->clock, true);
    }
    lok_ui_panel(renderer, x, y, width, height, LOK_UI_CYAN, 1.0f);
    column_width = (width - 48 * scale) / 2;
    lok_panel_guard_begin(x, x + width);
    lok_ui_draw_menu_icon(renderer, LOK_ICON_CONTROLS, x + 12 * scale,
                          y + 8 * scale, 16 * scale, 1.0f);
    lok_ui_text(renderer, x + 34 * scale, y + 10 * scale, "CONTROLS",
                LOK_UI_GOLD, 1.0f, scale);
    lok_ui_text(renderer, x + 16 * scale, y + 38 * scale, "KEYBOARD",
                LOK_UI_CYAN, 1.0f, scale);
    lok_ui_text(renderer, x + 32 * scale + column_width, y + 38 * scale,
                "MOUSE AND GAMEPAD", LOK_UI_CYAN, 1.0f, scale);
    {
        /* Keys and actions share a scale; the key column is as wide as its
           widest key, so nothing collides at the smallest window. */
        int text_scale = scale;
        int key_width = 0;
        int column;
        for (index = 0u; index < sizeof keyboard / sizeof keyboard[0];
             ++index) {
            int w = sr_text_width(keyboard[index][0], text_scale) +
                    sr_text_width(keyboard[index][1], text_scale);
            if (w + 16 * text_scale * 2 > column_width && text_scale > 1)
                text_scale = 1;
        }
        for (column = 0; column < 2; ++column) {
            const char *const (*rows)[2] = column == 0 ? keyboard : pointer;
            size_t count = column == 0 ?
                           sizeof keyboard / sizeof keyboard[0] :
                           sizeof pointer / sizeof pointer[0];
            int column_x = column == 0 ? x + 16 * scale :
                                         x + 32 * scale + column_width;
            key_width = 0;
            for (index = 0u; index < count; ++index) {
                int w = sr_text_width(rows[index][0], text_scale);
                if (w > key_width) key_width = w;
            }
            key_width += 12 * text_scale;
            for (index = 0u; index < count; ++index) {
                int row_y = y + 62 * scale + (int)index * line;
                char text[64];
                lok_ui_text(renderer, column_x, row_y, rows[index][0],
                            LOK_UI_GOLD, 1.0f, text_scale);
                (void)snprintf(text, sizeof text, "%s", rows[index][1]);
                lok_ui_fit(text, column_width - key_width, text_scale);
                lok_ui_text(renderer, column_x + key_width, row_y, text,
                            LOK_UI_TEXT, 1.0f, text_scale);
            }
        }
    }
    if (shell->back_screen != LOK_SHELL_TITLE && game != NULL) {
        char objective[160];
        (void)snprintf(objective, sizeof objective, "OBJECTIVE: %s",
                       lok_game_objective(game));
        lok_ui_fit(objective, width - 32 * scale, 1);
        lok_ui_text(renderer, x + 16 * scale, y + height - 56 * scale,
                    objective, LOK_UI_CYAN, 1.0f, 1);
    }
    lok_ui_text_right(renderer, x + width - 16 * scale,
                      y + height - 26 * scale,
                      "REBIND KEYS WITH LOK_BIND_* (SEE README)", 0x6f8790u,
                      1.0f, 1);
    lok_panel_guard_end();
    lok_ui_back_button(renderer, x + 12 * scale, y + height - 30 * scale);
}

static void lok_ui_render_records(lok_renderer *renderer,
                                  const lok_shell *shell)
{
    static const char *const games[LOK_MINIGAME_COUNT - 1] = {
        "EMBER RANGE", "CIRCUIT WEAVE", "RELAY RUN"};
    int scale = lok_screen_text_scale(renderer);
    int width = renderer->width - 40 * scale;
    int height = renderer->height - 30 * scale;
    int x = 20 * scale;
    int y = 15 * scale;
    int column_width = (width - 32 * scale) / 3;
    unsigned int slot;
    lok_ui_title_backdrop(renderer, shell->clock, true);
    lok_ui_panel(renderer, x, y, width, height, LOK_UI_GOLD, 1.0f);
    lok_panel_guard_begin(x, x + width);
    lok_ui_draw_menu_icon(renderer, LOK_ICON_RECORDS, x + 12 * scale,
                          y + 8 * scale, 16 * scale, 1.0f);
    lok_ui_text(renderer, x + 34 * scale, y + 10 * scale, "RECORDS",
                LOK_UI_GOLD, 1.0f, scale);
    for (slot = 0u; slot < 3u; ++slot) {
        const lok_slot_summary *summary = &shell->slots[slot];
        int cx = x + 16 * scale + (int)slot * column_width;
        int cy = y + 40 * scale;
        int line = 18 * scale;
        int text_scale = column_width >= 170 * scale ? scale : 1;
        char text[80];
        char time[16];
        int game_index;
        sr_canvas *canvas = lok_ui_canvas(renderer);
        if (canvas != NULL)
            sr_fill_rect(canvas, (float)cx, (float)cy,
                         (float)(column_width - 10 * scale),
                         (float)(height - 80 * scale), 0x0d1a26u, 0.9f);
        lok_panel_guard_begin(cx, cx + column_width - 10 * scale);
        (void)snprintf(text, sizeof text, "SLOT %u", slot + 1u);
        lok_ui_text(renderer, cx + 8 * scale, cy + 6 * scale, text,
                    LOK_UI_GOLD, 1.0f, scale);
        if (!summary->exists) {
            lok_ui_text(renderer, cx + 8 * scale, cy + 6 * scale + line,
                        summary->unreadable ? "UNREADABLE" : "EMPTY",
                        LOK_UI_MUTED, 1.0f, text_scale);
            lok_panel_guard_end();
            continue;
        }
        lok_ui_play_time(summary->play_ticks, time, sizeof time);
        {
            const char *labels[7];
            char values[7][32];
            int index;
            labels[0] = "PLAY TIME";
            (void)snprintf(values[0], sizeof values[0], "%s", time);
            labels[1] = "COMPLETE";
            (void)snprintf(values[1], sizeof values[1], "%d%%",
                           summary->completion_percent);
            labels[2] = "BEACONS";
            (void)snprintf(values[2], sizeof values[2], "%d/6",
                           summary->beacons);
            labels[3] = "TOOLS";
            (void)snprintf(values[3], sizeof values[3], "%d/6",
                           summary->tools);
            labels[4] = "GUARDIANS";
            (void)snprintf(values[4], sizeof values[4], "%d/6",
                           summary->bosses);
            labels[5] = "ROOMS SEEN";
            (void)snprintf(values[5], sizeof values[5], "%d/%zu",
                           summary->rooms_visited, lok_world_room_count);
            labels[6] = "SPARKS";
            (void)snprintf(values[6], sizeof values[6], "%d",
                           summary->sparks);
            for (index = 0; index < 7; ++index) {
                int row_y = cy + 8 * scale + line * (index + 1);
                lok_ui_text(renderer, cx + 8 * scale, row_y, labels[index],
                            LOK_UI_MUTED, 1.0f, text_scale);
                lok_ui_text_right(renderer, cx + column_width - 20 * scale,
                                  row_y, values[index], LOK_UI_TEXT, 1.0f,
                                  text_scale);
            }
            for (game_index = 0; game_index < LOK_MINIGAME_COUNT - 1;
                 ++game_index) {
                int row_y = cy + 8 * scale + line * (9 + game_index);
                (void)snprintf(text, sizeof text, "%u",
                               (unsigned)summary->records[game_index]);
                lok_ui_text(renderer, cx + 8 * scale, row_y,
                            games[game_index], LOK_UI_CYAN, 1.0f, text_scale);
                lok_ui_text_right(renderer, cx + column_width - 20 * scale,
                                  row_y,
                                  summary->records[game_index] > 0u ? text :
                                                                      "-",
                                  LOK_UI_GOLD, 1.0f, text_scale);
            }
        }
        lok_panel_guard_end();
    }
    if (shell->cinematics_total > 0) {
        char seen[48];
        (void)snprintf(seen, sizeof seen, "CINEMATICS SEEN %d/%d",
                       shell->cinematics_seen, shell->cinematics_total);
        lok_ui_text_right(renderer, x + width - 16 * scale,
                          y + height - 26 * scale, seen, LOK_UI_MUTED, 1.0f,
                          1);
    }
    lok_panel_guard_end();
    lok_ui_back_button(renderer, x + 12 * scale, y + height - 30 * scale);
}

static int lok_ui_pause_icon(lok_pause_item item)
{
    switch (item) {
    case LOK_PAUSE_RESUME: return LOK_ICON_CONTINUE;
    case LOK_PAUSE_SAVE: return LOK_ICON_SLOTS;
    case LOK_PAUSE_MAP: return LOK_ICON_GALLERY;
    case LOK_PAUSE_SETTINGS: return LOK_ICON_SETTINGS;
    case LOK_PAUSE_CONTROLS: return LOK_ICON_CONTROLS;
    case LOK_PAUSE_QUIT_TITLE: return LOK_ICON_QUIT;
    case LOK_PAUSE_SAVE_QUIT: return LOK_ICON_QUIT;
    case LOK_PAUSE_ITEM_COUNT:
    default: return LOK_ICON_CONTINUE;
    }
}

static void lok_ui_render_pause(lok_renderer *renderer,
                                const lok_shell *shell,
                                const lok_settings *settings,
                                const lok_game *game)
{
    int scale = lok_screen_text_scale(renderer);
    int icon = 16 * scale;
    int row_height = icon + 8 * scale;
    int width = 520 * scale;
    int height = LOK_PAUSE_ITEM_COUNT * row_height + 60 * scale;
    int x;
    int y;
    int menu_width;
    int item;
    if (width > renderer->width - 16) width = renderer->width - 16;
    if (height > renderer->height - 8) height = renderer->height - 8;
    x = (renderer->width - width) / 2;
    y = (renderer->height - height) / 2;
    menu_width = width * 11 / 20;
    if (game != NULL) lok_render_frame(renderer, game);
    lok_ui_dim(renderer, 0.55f);
    lok_ui_panel(renderer, x, y, width, height, LOK_UI_COPPER, 1.0f);
    lok_panel_guard_begin(x, x + width);
    lok_ui_text(renderer, x + 16 * scale, y + 12 * scale, "PAUSED",
                LOK_UI_GOLD, 1.0f, scale);
    for (item = 0; item < LOK_PAUSE_ITEM_COUNT; ++item) {
        int row_y = y + 38 * scale + item * row_height;
        bool selected = shell->pause_cursor == item;
        lok_ui_row(renderer, x + 8 * scale, row_y, menu_width,
                   row_height - 2 * scale, selected, true, LOK_HIT_ROW(item));
        lok_ui_draw_menu_icon(renderer,
                              lok_ui_pause_icon((lok_pause_item)item),
                              x + 14 * scale, row_y + 2 * scale, icon, 1.0f);
        lok_ui_text(renderer, x + 20 * scale + icon,
                    row_y + (row_height - 18 * scale) / 2,
                    lok_shell_pause_label((lok_pause_item)item),
                    selected ? LOK_UI_GOLD : LOK_UI_TEXT, 1.0f, scale);
    }
    if (game != NULL) {
        int info_x = x + menu_width + 20 * scale;
        int info_right = x + width - 12 * scale;
        int info_y = y + 40 * scale;
        int line = 18 * scale;
        char text[160];
        char time[16];
        lok_slot_summary summary;
        lok_slot_summary_from_game(&summary, game);
        lok_panel_guard_begin(info_x, info_right);
        (void)snprintf(text, sizeof text, "%s", summary.area);
        lok_ui_fit(text, info_right - info_x, 1);
        lok_ui_text(renderer, info_x, info_y, text, LOK_UI_CYAN, 1.0f, 1);
        lok_ui_play_time(summary.play_ticks, time, sizeof time);
        (void)snprintf(text, sizeof text, "TIME %s", time);
        lok_ui_text(renderer, info_x, info_y + line, text, LOK_UI_TEXT, 1.0f,
                    1);
        (void)snprintf(text, sizeof text, "BEACONS %d/6  %d%%",
                       summary.beacons, summary.completion_percent);
        lok_ui_text(renderer, info_x, info_y + 2 * line, text, LOK_UI_TEXT,
                    1.0f, 1);
        (void)snprintf(text, sizeof text, "DIFFICULTY %s",
                       lok_difficulty_name(settings != NULL ?
                                           settings->difficulty :
                                           LOK_DIFFICULTY_NORMAL));
        lok_ui_text(renderer, info_x, info_y + 3 * line, text, LOK_UI_TEXT,
                    1.0f, 1);
        lok_ui_text(renderer, info_x, info_y + 5 * line, "OBJECTIVE",
                    LOK_UI_GOLD, 1.0f, 1);
        /* Wrap the objective over up to four lines. */
        {
            const char *objective = lok_game_objective(game);
            int max_chars = (info_right - info_x) / 8;
            int row;
            size_t offset = 0u;
            size_t length = strlen(objective);
            if (max_chars < 8) max_chars = 8;
            for (row = 0; row < 4 && offset < length; ++row) {
                size_t take = length - offset;
                if (take > (size_t)max_chars) {
                    take = (size_t)max_chars;
                    while (take > 0u && objective[offset + take] != ' ')
                        --take;
                    if (take == 0u) take = (size_t)max_chars;
                }
                (void)snprintf(text, sizeof text, "%.*s", (int)take,
                               objective + offset);
                lok_ui_text(renderer, info_x, info_y + (6 + row) * line,
                            text, LOK_UI_TEXT, 1.0f, 1);
                offset += take;
                while (offset < length && objective[offset] == ' ') ++offset;
            }
        }
        lok_panel_guard_end();
    }
    if (shell->message[0] != '\0') {
        char message[96];
        (void)snprintf(message, sizeof message, "%s", shell->message);
        lok_ui_fit(message, width - 32 * scale, 1);
        lok_ui_text(renderer, x + 16 * scale, y + height - 20 * scale,
                    message, LOK_UI_GREEN, 1.0f, 1);
    }
    lok_panel_guard_end();
}

static void lok_ui_render_confirm(lok_renderer *renderer,
                                  const lok_shell *shell,
                                  const lok_settings *settings,
                                  const lok_game *game)
{
    int scale = lok_screen_text_scale(renderer);
    int width = 420 * scale;
    int height = 104 * scale;
    int x;
    int y;
    int button_w = 110 * scale;
    int button_h = 26 * scale;
    int option;
    const char *question = "ARE YOU SURE?";
    const char *detail = "";
    char detail_buffer[96];
    lok_shell copy;
    if (width > renderer->width - 16) width = renderer->width - 16;
    x = (renderer->width - width) / 2;
    y = (renderer->height - height) / 2;
    /* Draw what the prompt was opened over, then dim it. */
    copy = *shell;
    copy.screen = shell->confirm_return;
    if (copy.screen == LOK_SHELL_PAUSE)
        lok_ui_render_pause(renderer, &copy, settings, game);
    else if (copy.screen == LOK_SHELL_SLOTS)
        lok_ui_render_slots(renderer, &copy);
    else
        lok_ui_render_title(renderer, &copy);
    renderer->hit_count = 0u;
    lok_ui_dim(renderer, 0.5f);
    switch (shell->confirm) {
    case LOK_CONFIRM_OVERWRITE_SLOT:
        question = "START OVER IN THIS SLOT?";
        (void)snprintf(detail_buffer, sizeof detail_buffer,
                       "SLOT %u WILL BE REPLACED", shell->confirm_slot);
        detail = detail_buffer;
        break;
    case LOK_CONFIRM_QUIT_TO_TITLE:
        question = "RETURN TO THE TITLE?";
        detail = "YOUR JOURNEY IS SAVED FIRST";
        break;
    case LOK_CONFIRM_QUIT_GAME:
        question = "QUIT LEGEND OF KILIX?";
        detail = "";
        break;
    case LOK_CONFIRM_NONE:
    default:
        break;
    }
    lok_ui_panel(renderer, x, y, width, height, LOK_UI_RED, 1.0f);
    lok_panel_guard_begin(x, x + width);
    lok_ui_text_center(renderer, x + width / 2, y + 14 * scale, question,
                       LOK_UI_GOLD, 1.0f, scale);
    lok_ui_text_center(renderer, x + width / 2, y + 36 * scale, detail,
                       LOK_UI_MUTED, 1.0f, 1);
    for (option = 0; option < 2; ++option) {
        int bx = x + width / 2 + (option == 0 ? -button_w - 10 * scale :
                                                10 * scale);
        int by = y + height - button_h - 14 * scale;
        bool selected = shell->confirm_cursor == option;
        lok_ui_row(renderer, bx, by, button_w, button_h, selected, true,
                   LOK_HIT_ROW(option));
        lok_ui_text_center(renderer, bx + button_w / 2, by + 5 * scale,
                           option == 0 ? "YES" : "NO",
                           selected ? LOK_UI_GOLD : LOK_UI_TEXT, 1.0f, scale);
    }
    lok_panel_guard_end();
}

void lok_render_shell(lok_renderer *renderer, const lok_shell *shell,
                      const lok_settings *settings, const lok_game *game)
{
    if (renderer == NULL || shell == NULL || settings == NULL ||
        !lok_renderer_assets_ready(renderer))
        return;
    renderer->hit_count = 0u;
    renderer->ui_time = shell->clock;
    switch (shell->screen) {
    case LOK_SHELL_TITLE:
        lok_ui_render_title(renderer, shell);
        break;
    case LOK_SHELL_SLOTS:
        lok_ui_render_slots(renderer, shell);
        break;
    case LOK_SHELL_SETTINGS:
        lok_ui_render_settings(renderer, shell, settings, game);
        break;
    case LOK_SHELL_CONTROLS:
        lok_ui_render_controls(renderer, shell, game);
        break;
    case LOK_SHELL_RECORDS:
        lok_ui_render_records(renderer, shell);
        break;
    case LOK_SHELL_PAUSE:
        lok_ui_render_pause(renderer, shell, settings, game);
        break;
    case LOK_SHELL_CONFIRM:
        lok_ui_render_confirm(renderer, shell, settings, game);
        break;
    case LOK_SHELL_PLAYING:
    case LOK_SHELL_SCREEN_COUNT:
    default:
        if (game != NULL) lok_render_frame(renderer, game);
        break;
    }
}
