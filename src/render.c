#include "legend_of_kilix.h"

#include "assets.h"
#include "kilix_ui.h"

#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LOK_HUD_LOGICAL_HEIGHT 48.0f
#define LOK_PLAYER_CELL 64
#define LOK_PLAYER_COLUMNS 16
#define LOK_TILE_PAGE_COLUMNS 32
#define LOK_TILE_PAGE_CELLS 576
#define LOK_SURFACE_BAND_CELLS 96
#define LOK_INTERIOR_BAND_CELLS 64
#define LOK_SURFACE_ANIMATED_FIRST 88
#define LOK_SURFACE_ANIMATED_LAST 95
#define LOK_INTERIOR_ANIMATED_FIRST 38
#define LOK_INTERIOR_ANIMATED_LAST 45
#define LOK_RIFLE_SOURCE_HEIGHT 44
#define LOK_RIFLE_RENDER_WIDTH 93
#define LOK_RIFLE_RENDER_HEIGHT 64
#define LOK_MAX_SCENE_SPRITES 96
#define LOK_PICKUP_FOOT_OFFSET 16.0f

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
    uint64_t stable_key;
} lok_scene_sprite;

static uint64_t lok_scene_text_key(const char *text)
{
    uint64_t hash = UINT64_C(1469598103934665603);
    if (text == NULL) return hash;
    while (*text != '\0') {
        hash ^= (uint64_t)(unsigned char)*text;
        hash *= UINT64_C(1099511628211);
        ++text;
    }
    return hash;
}

static void lok_draw_interaction_overlay(
    lok_renderer *renderer, const lok_game *game);
static void lok_draw_cinematic_plate(
    lok_renderer *renderer, const kilix_asset_image *plate, float alpha);
static void lok_draw_minigame(
    lok_renderer *renderer, const lok_game *game);

static void lok_panel_guard_note_dropped(const char *text, size_t dropped);
static void lok_panel_guard_begin(int left, int right);
static void lok_panel_guard_end(void);
static void lok_panel_text(sr_canvas *canvas, float x, float y,
                           const char *text, uint32_t colour, float alpha,
                           int scale);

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
    size_t background_pixels;
    if (renderer == NULL || width <= 0 || height <= 0) {
        return false;
    }
    if ((size_t)width > SIZE_MAX / (size_t)height ||
        (size_t)width * (size_t)height >
            SIZE_MAX / sizeof renderer->room_background[0])
        return false;
    background_pixels = (size_t)width * (size_t)height;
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
    renderer->room_background = malloc(
        background_pixels * sizeof renderer->room_background[0]);
    renderer->room_background_pixels = background_pixels;
    renderer->room_background_room = SIZE_MAX;
    if (renderer->room_background == NULL ||
        !lok_renderer_configure_view(renderer)) {
        free(renderer->room_background);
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
    lok_renderer candidate;
    uint32_t *background;
    size_t background_pixels;
    if (renderer == NULL || width <= 0 || height <= 0 ||
        (size_t)width > SIZE_MAX / (size_t)height ||
        (size_t)width * (size_t)height >
            SIZE_MAX / sizeof renderer->room_background[0]) {
        return false;
    }
    background_pixels = (size_t)width * (size_t)height;
    background = malloc(
        background_pixels * sizeof background[0]);
    if (background == NULL) return false;
    candidate = *renderer;
    candidate.width = width;
    candidate.height = height;
    if (!lok_renderer_configure_view(&candidate) ||
        !ki_td_soft_renderer_resize(
            &renderer->backend, width, height)) {
        free(background);
        return false;
    }
    free(renderer->room_background);
    renderer->width = width;
    renderer->height = height;
    renderer->hud_height = candidate.hud_height;
    renderer->world_view = candidate.world_view;
    renderer->room_background = background;
    renderer->room_background_pixels = background_pixels;
    renderer->room_background_room = SIZE_MAX;
    renderer->room_background_flags = 0u;
    renderer->room_background_valid = false;
    return true;
}

void lok_renderer_destroy(lok_renderer *renderer)
{
    if (renderer == NULL) {
        return;
    }
    lok_runtime_assets_destroy(renderer->assets);
    free(renderer->assets);
    free(renderer->room_background);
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

/*
 * ---------------------------------------------------------------------------
 * Integer-scale pixel-art blit
 * ---------------------------------------------------------------------------
 *
 * ki_td_soft_rgba_pixel_art() reaches the canvas one destination pixel at a
 * time: an opaque source pixel becomes a scale x scale sr_fill_rect(), which
 * recomputes float edge coverage per pixel before calling the shared blend,
 * and a translucent one becomes scale*scale sr_blend() calls.  Composing a
 * room background is ~261 cells of 32x32 source pixels, so at view scale 2
 * that is roughly a million trips through that path per recompose and it
 * dominates the frame.
 *
 * lok_blit_pixel_art() writes the same pixels directly.  It is a byte-exact
 * substitute, not an approximation:
 *
 *   - The destination rectangle of a source pixel is
 *     [origin + index * scale, origin + (index + 1) * scale) on both axes,
 *     exactly as the engine computes it, and the engine's fill_rect covers
 *     that rectangle with edge coverage 1.0 because every edge is an integer.
 *   - Effective coverage is the engine's: ai = (int)(a * 256 + 0.5) clamped
 *     to [0, 256] with a = alpha * (source_alpha / 255).  Scaling by 256 is
 *     exact in binary floating point, so no rounding difference can hide
 *     here.  Coverage 256 is an opaque store, which is what the fully opaque
 *     ground layer hits.
 *   - lok_blend_pixel_value() is the engine's fixed-point blend verbatim.
 *   - Clipping is the canvas clip rectangle, which the engine already
 *     enforces per pixel and which sr_canvas_set_clip() keeps inside the
 *     canvas.
 *
 * Anything the fast path cannot claim - a fractional view scale, a degenerate
 * canvas, coordinates that would overflow - returns false so the caller falls
 * back to the engine.
 */

/* First source index whose scaled span reaches clip_low. */
static int lok_blit_first_index(int origin, int clip_low, int scale,
                                int count)
{
    int64_t delta = (int64_t)clip_low - (int64_t)origin;
    int64_t index;

    if (delta <= 0) return 0;
    index = delta / (int64_t)scale;
    return index >= (int64_t)count ? count : (int)index;
}

/* One past the last source index whose scaled span starts before clip_high. */
static int lok_blit_end_index(int origin, int clip_high, int scale, int count)
{
    int64_t delta = (int64_t)clip_high - (int64_t)origin;
    int64_t index;

    if (delta <= 0) return 0;
    index = (delta + (int64_t)scale - 1) / (int64_t)scale;
    return index >= (int64_t)count ? count : (int)index;
}

/* The soft rasterizer's coverage blend, reproduced exactly. */
static uint32_t lok_blend_pixel_value(uint32_t destination, uint32_t rgb,
                                      int coverage)
{
    int dr = (int)((destination >> 16) & 255u);
    int dg = (int)((destination >> 8) & 255u);
    int db = (int)(destination & 255u);
    int da = (int)(destination >> 24);
    int r = (int)((rgb >> 16) & 255u);
    int g = (int)((rgb >> 8) & 255u);
    int b = (int)(rgb & 255u);

    dr += ((r - dr) * coverage) >> 8;
    dg += ((g - dg) * coverage) >> 8;
    db += ((b - db) * coverage) >> 8;
    da += ((255 - da) * coverage) >> 8;
    return ((uint32_t)da << 24) | ((uint32_t)dr << 16) |
           ((uint32_t)dg << 8) | (uint32_t)db;
}

static int lok_blit_coverage(float alpha, unsigned int source_alpha)
{
    float weight = alpha * ((float)source_alpha / 255.0f);
    int coverage = (int)(weight * 256.0f + 0.5f);

    return coverage > 256 ? 256 : coverage;
}

/* True when every source pixel in the span stores opaquely at this alpha. */
static bool lok_blit_row_is_opaque(const uint8_t *row, int first, int end,
                                   float alpha)
{
    int column;

    if (alpha < 1.0f) return false;
    for (column = first; column < end; ++column) {
        if (row[(size_t)column * 4u + 3u] != 255u) return false;
    }
    return true;
}

static uint32_t lok_blit_source_rgb(const uint8_t *pixel)
{
    return ((uint32_t)pixel[0] << 16) | ((uint32_t)pixel[1] << 8) |
           (uint32_t)pixel[2];
}

static bool lok_blit_pixel_art(lok_renderer *renderer, const ki_td_view *view,
                               float x, float y, const ki_td_rgba8 *image,
                               float alpha)
{
    sr_canvas *canvas;
    int scale;
    int origin_x;
    int origin_y;
    int first_column;
    int end_column;
    int first_row;
    int end_row;
    int span_start;
    int span_end;
    int source_row;

    if (renderer == NULL || view == NULL || image == NULL ||
        !ki_td_rgba8_is_valid(image))
        return false;
    canvas = ki_td_soft_canvas(&renderer->backend);
    if (canvas == NULL || canvas->px == NULL || canvas->w <= 0 ||
        canvas->h <= 0)
        return false;
    /*
     * Keeping alpha inside [0, 1] is what bounds the coverage arithmetic
     * below to [0, 256]; every caller draws in that range and anything else
     * is handed back to the engine rather than reasoned about here.
     */
    if (!(alpha >= 0.0f) || alpha > 1.0f || !isfinite(x) || !isfinite(y) ||
        !isfinite(view->scale) || view->scale <= 0.0f ||
        view->scale > 1024.0f)
        return false;
    scale = (int)(view->scale + 0.5f);
    if (scale < 1 || fabsf(view->scale - (float)scale) > 0.01f) return false;
    origin_x = ki_td_screen_x(view, x);
    origin_y = ki_td_screen_y(view, y);
    first_column = lok_blit_first_index(origin_x, canvas->clip_x0, scale,
                                        image->width);
    end_column = lok_blit_end_index(origin_x, canvas->clip_x1, scale,
                                    image->width);
    first_row = lok_blit_first_index(origin_y, canvas->clip_y0, scale,
                                     image->height);
    end_row = lok_blit_end_index(origin_y, canvas->clip_y1, scale,
                                 image->height);
    if (first_column >= end_column || first_row >= end_row) return true;
    {
        int64_t left = (int64_t)origin_x + (int64_t)first_column * scale;
        int64_t right = (int64_t)origin_x + (int64_t)end_column * scale;
        int64_t top = (int64_t)origin_y + (int64_t)first_row * scale;
        int64_t bottom = (int64_t)origin_y + (int64_t)end_row * scale;

        if (left < INT_MIN || right > INT_MAX || top < INT_MIN ||
            bottom > INT_MAX)
            return false;
        span_start = (int)left < canvas->clip_x0 ? canvas->clip_x0
                                                 : (int)left;
        span_end = (int)right > canvas->clip_x1 ? canvas->clip_x1
                                                : (int)right;
    }
    if (span_end <= span_start) return true;
    for (source_row = first_row; source_row < end_row; ++source_row) {
        const uint8_t *row =
            image->pixels + (size_t)source_row * image->stride;
        int top = origin_y + source_row * scale;
        int row_start = top < canvas->clip_y0 ? canvas->clip_y0 : top;
        int row_end = top + scale > canvas->clip_y1 ? canvas->clip_y1
                                                    : top + scale;
        int destination_row;

        if (row_end <= row_start) continue;
        if (lok_blit_row_is_opaque(row, first_column, end_column, alpha)) {
            /*
             * Every destination row of an opaque source row ends up with the
             * same bytes, so build one and copy it down.  This is the ground
             * layer's whole cost.
             */
            uint32_t *line =
                canvas->px + (size_t)row_start * (size_t)canvas->w;
            int source_column;

            for (source_column = first_column; source_column < end_column;
                 ++source_column) {
                uint32_t value = UINT32_C(0xff000000) |
                                 lok_blit_source_rgb(
                                     row + (size_t)source_column * 4u);
                int left = origin_x + source_column * scale;
                int right = left + scale;
                int column;

                if (left < span_start) left = span_start;
                if (right > span_end) right = span_end;
                for (column = left; column < right; ++column)
                    line[column] = value;
            }
            for (destination_row = row_start + 1; destination_row < row_end;
                 ++destination_row) {
                (void)memcpy(
                    canvas->px + (size_t)destination_row *
                                     (size_t)canvas->w + (size_t)span_start,
                    line + span_start,
                    (size_t)(span_end - span_start) * sizeof line[0]);
            }
            continue;
        }
        for (destination_row = row_start; destination_row < row_end;
             ++destination_row) {
            uint32_t *line =
                canvas->px + (size_t)destination_row * (size_t)canvas->w;
            int source_column;

            for (source_column = first_column; source_column < end_column;
                 ++source_column) {
                const uint8_t *pixel = row + (size_t)source_column * 4u;
                unsigned int source_alpha = pixel[3];
                uint32_t rgb;
                int coverage;
                int left;
                int right;
                int column;

                if (source_alpha < 8u) continue;
                coverage = lok_blit_coverage(alpha, source_alpha);
                if (coverage <= 0) continue;
                rgb = lok_blit_source_rgb(pixel);
                left = origin_x + source_column * scale;
                right = left + scale;
                if (left < span_start) left = span_start;
                if (right > span_end) right = span_end;
                if (coverage >= 256) {
                    uint32_t value = UINT32_C(0xff000000) | rgb;

                    for (column = left; column < right; ++column)
                        line[column] = value;
                    continue;
                }
                for (column = left; column < right; ++column) {
                    line[column] = lok_blend_pixel_value(line[column], rgb,
                                                         coverage);
                }
            }
        }
    }
    return true;
}

/*
 * Opaque canvas-pixel rectangle fill.
 *
 * sr_fill_rect() derives anti-aliased edge coverage for every pixel it
 * touches, but an integer-edged rectangle at alpha 1.0 has coverage exactly
 * 1 everywhere, so the shared blend collapses to a store of
 * 0xff000000 | rgb.  The HUD strip is repainted at full canvas width every
 * frame, which made that per-pixel float path one of the largest remaining
 * costs in a cached frame.
 */
static void lok_fill_opaque_rect_px(lok_renderer *renderer, int x, int y,
                                    int width, int height, uint32_t rgb)
{
    sr_canvas *canvas;
    uint32_t value = UINT32_C(0xff000000) | (rgb & UINT32_C(0x00ffffff));
    int64_t right;
    int64_t bottom;
    int x0;
    int x1;
    int y0;
    int y1;
    int row;

    if (renderer == NULL || width <= 0 || height <= 0) return;
    canvas = ki_td_soft_canvas(&renderer->backend);
    if (canvas == NULL || canvas->px == NULL) return;
    right = (int64_t)x + (int64_t)width;
    bottom = (int64_t)y + (int64_t)height;
    x0 = x < canvas->clip_x0 ? canvas->clip_x0 : x;
    y0 = y < canvas->clip_y0 ? canvas->clip_y0 : y;
    x1 = right > (int64_t)canvas->clip_x1 ? canvas->clip_x1 : (int)right;
    y1 = bottom > (int64_t)canvas->clip_y1 ? canvas->clip_y1 : (int)bottom;
    for (row = y0; row < y1; ++row) {
        uint32_t *line = canvas->px + (size_t)row * (size_t)canvas->w;
        int column;

        for (column = x0; column < x1; ++column) line[column] = value;
    }
}

static void lok_draw_image(lok_renderer *renderer, const ki_td_view *view,
                           float x, float y, const ki_td_rgba8 *image,
                           float alpha)
{
    if (lok_blit_pixel_art(renderer, view, x, y, image, alpha)) return;
    ki_td_soft_rgba_pixel_art(&renderer->backend, view, x, y, image, alpha);
}

static void lok_draw_cell(lok_renderer *renderer, const ki_td_view *view,
                          const lok_rgba_asset *asset, int cell_width,
                          int cell_height, int index, int columns, float x,
                          float y, float alpha)
{
    ki_td_rgba8 cell = lok_atlas_cell(asset, cell_width, cell_height, index,
                                      columns);

    lok_draw_image(renderer, view, x, y, &cell, alpha);
}

static void lok_draw_cell_resized(
    lok_renderer *renderer, const ki_td_view *view,
    const lok_rgba_asset *asset, int cell_width, int cell_height,
    int index, int columns, float x, float y,
    int destination_width, int destination_height, float alpha)
{
    ki_td_rgba8 cell = lok_atlas_cell(
        asset, cell_width, cell_height, index, columns);

    ki_td_soft_rgba_resized(
        &renderer->backend, view, x, y, &cell,
        destination_width, destination_height, alpha);
}

static void lok_draw_contact_shadow(lok_renderer *renderer, float foot_x,
                                    float foot_y)
{
    ki_td_soft_fill_ellipse(&renderer->backend, &renderer->world_view,
                            foot_x, foot_y - 3.0f, 17.0f, 6.0f,
                            0x081117u, 0.32f);
}

static void lok_draw_foot_sprite(lok_renderer *renderer,
                                 const lok_rgba_asset *asset, int index,
                                 int columns, float foot_x, float foot_y,
                                 float alpha)
{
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
    int hint_x;
    char inventory_label[96];
    char status_label[96];

    lok_fill_opaque_rect_px(renderer, 0, 0, renderer->width,
                            renderer->hud_height, 0x0d141cu);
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
    /*
     * The scale was chosen from the view alone, never from whether the line
     * fits. The longest notice - ARCHIVE BODY BROKEN - KEEP BOTH ROADS OPEN -
     * is 672 pixels at scale 2 against the 602 a 1000-wide window leaves
     * beside it, so the HUD, the one surface on screen for the whole game,
     * ran its own text off the right edge. Fall back to the smaller face when
     * the larger one will not fit.
     */
    hint_x = ki_td_screen_x(&view, 204.0f);
    hint_scale = view.scale >= 1.85f ? 2 : 1;
    if (hint_scale > 1 &&
        hint_x + sr_text_width(hint, hint_scale) >
            renderer->width - 8 * hint_scale) {
        hint_scale = 1;
    }
    lok_panel_guard_begin(hint_x, renderer->width - 8);
    lok_panel_text(
        canvas, (float)hint_x,
        (float)ki_td_screen_y(&view, 30.0f), hint,
        hint_color, 1.0f, hint_scale);
    lok_panel_guard_end();
    (void)snprintf(
        inventory_label, sizeof inventory_label,
        "E %s", lok_game_tool_name(game->selected_tool));
    (void)snprintf(
        status_label, sizeof status_label,
        "V %d/%d  SP %d  K %d",
        game->vitality, game->maximum_vitality,
        game->sparks, game->circuit_keys);
    sr_text_shadow(
        canvas, (float)ki_td_screen_x(&view, 48.0f),
        (float)ki_td_screen_y(&view, 7.0f), status_label,
        UINT32_C(0xf4ead5), 1.0f, 1);
    sr_text_shadow(
        canvas, (float)ki_td_screen_x(&view, 204.0f),
        (float)ki_td_screen_y(&view, 12.0f), inventory_label,
        UINT32_C(0xf4ead5), 1.0f, 1);
}

static uint64_t lok_region_restored_flag(const lok_world_room *room)
{
    if (room == NULL || strcmp(room->layer, "hearthside") != 0)
        return LOK_WORLD_FLAG_NONE;
    if (strcmp(room->region, "sootbloom-canopy") == 0)
        return LOK_WORLD_FLAG_LEAF_SIGIL;
    if (strcmp(room->region, "copperwash-delta") == 0)
        return LOK_WORLD_FLAG_WAVE_SIGIL;
    if (strcmp(room->region, "glasswind-mesa") == 0)
        return LOK_WORLD_FLAG_PEAK_SIGIL;
    if (strcmp(room->region, "cinderrail-barrens") == 0)
        return LOK_WORLD_FLAG_RAIL_CORE;
    if (strcmp(room->region, "frostline-crown") == 0)
        return LOK_WORLD_FLAG_CROWN_CORE;
    if (strcmp(room->region, "embercross-basin") == 0)
        return LOK_WORLD_FLAG_COMMON_HEARTH_LIT;
    return LOK_WORLD_FLAG_NONE;
}

static const lok_rgba_asset *lok_tile_page_asset(
    const lok_runtime_assets *assets, lok_world_tile_page page)
{
    switch (page) {
    case LOK_TILE_PAGE_ECHO:
        return &assets->echo_tiles;
    case LOK_TILE_PAGE_INTERIORS:
        return &assets->interiors_tiles;
    case LOK_TILE_PAGE_HEARTHSIDE:
    default:
        return &assets->hearthside_tiles;
    }
}

static void lok_draw_tile_layer(lok_renderer *renderer,
                                const lok_rgba_asset *page,
                                const int16_t *cells)
{
    int row;
    int column;

    if (cells == NULL) return;
    for (row = 0; row < LOK_ROOM_ROWS; ++row) {
        for (column = 0; column < LOK_ROOM_COLUMNS; ++column) {
            int cell = cells[row * LOK_ROOM_COLUMNS + column];
            if (cell < 0 || cell >= LOK_TILE_PAGE_CELLS) continue;
            lok_draw_cell(
                renderer, &renderer->world_view, page, LOK_TILE_SIZE,
                LOK_TILE_SIZE, cell, LOK_TILE_PAGE_COLUMNS,
                (float)(column * LOK_TILE_SIZE),
                (float)(row * LOK_TILE_SIZE), 1.0f);
        }
    }
}

/*
 * Ground, structure, and decoration_low never change while the room and the
 * world flags hold, so this runs inside the room background cache capture and
 * costs one blit per steady-state frame. decoration_high and the animated
 * cells are deliberately excluded: they have to redraw over the actors.
 */
static void lok_draw_room_background(lok_renderer *renderer,
                                     const lok_game *game)
{
    const lok_world_room *room =
        lok_world_room_at(game->current_room);
    const lok_world_layers *layers = lok_world_room_layers(room);
    const lok_rgba_asset *page;

    if (layers == NULL) return;
    page = lok_tile_page_asset(renderer->assets, layers->page);
    lok_draw_tile_layer(renderer, page, layers->ground);
    lok_draw_tile_layer(renderer, page, layers->structure);
    lok_draw_tile_layer(renderer, page, layers->decoration_low);
}

static void lok_draw_room_decoration_high(lok_renderer *renderer,
                                          const lok_game *game)
{
    const lok_world_room *room =
        lok_world_room_at(game->current_room);
    const lok_world_layers *layers = lok_world_room_layers(room);

    if (layers == NULL) return;
    lok_draw_tile_layer(
        renderer, lok_tile_page_asset(renderer->assets, layers->page),
        layers->decoration_high);
}

/*
 * Animated cells live in the tile pages rather than the prop atlas, so the
 * world compiler places them as prop instances carrying a page index. The
 * band-resolved global index is the authored form; the band-local slot is
 * accepted too because band zero makes the two spellings identical and the
 * ranges never collide with a world-props index.
 */
static bool lok_layer_animated_cell(const lok_world_layers *layers,
                                    int atlas_index, int *cell)
{
    int band_cells;
    int first;
    int last;
    int base;

    if (layers == NULL || cell == NULL) return false;
    if (layers->page == LOK_TILE_PAGE_INTERIORS) {
        band_cells = LOK_INTERIOR_BAND_CELLS;
        first = LOK_INTERIOR_ANIMATED_FIRST;
        last = LOK_INTERIOR_ANIMATED_LAST;
    } else {
        band_cells = LOK_SURFACE_BAND_CELLS;
        first = LOK_SURFACE_ANIMATED_FIRST;
        last = LOK_SURFACE_ANIMATED_LAST;
    }
    if (layers->band < 0 ||
        layers->band >= LOK_TILE_PAGE_CELLS / band_cells)
        return false;
    base = layers->band * band_cells;
    if (atlas_index >= base + first && atlas_index <= base + last)
        *cell = atlas_index;
    else if (atlas_index >= first && atlas_index <= last)
        *cell = base + atlas_index;
    else
        return false;
    return *cell < LOK_TILE_PAGE_CELLS;
}

static void lok_draw_room_animated_cells(lok_renderer *renderer,
                                         const lok_game *game)
{
    const lok_world_room *room =
        lok_world_room_at(game->current_room);
    const lok_world_layers *layers = lok_world_room_layers(room);
    const lok_world_prop *props;
    const lok_rgba_asset *page;
    size_t prop_count = 0u;
    size_t index;

    if (layers == NULL) return;
    props = lok_world_room_props(room, &prop_count);
    if (props == NULL) return;
    page = lok_tile_page_asset(renderer->assets, layers->page);
    for (index = 0u; index < prop_count; ++index) {
        float x = props[index].x - (float)(LOK_TILE_SIZE / 2);
        float y = props[index].y - (float)LOK_TILE_SIZE;
        int cell;

        if (!lok_layer_animated_cell(
                layers, props[index].atlas_index, &cell))
            continue;
        if (x < 0.0f || y < 0.0f ||
            x + (float)LOK_TILE_SIZE > (float)LOK_ROOM_WIDTH ||
            y + (float)LOK_TILE_SIZE > (float)LOK_ROOM_HEIGHT)
            continue;
        lok_draw_cell(renderer, &renderer->world_view, page,
                      LOK_TILE_SIZE, LOK_TILE_SIZE, cell,
                      LOK_TILE_PAGE_COLUMNS, x, y, 1.0f);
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

static int lok_pickup_atlas_index(lok_world_pickup_kind kind)
{
    switch (kind) {
    case LOK_PICKUP_SALVAGED_RIFLE: return 0;
    case LOK_PICKUP_BEAM_EMITTER: return 1;
    case LOK_PICKUP_FOCUSING_COIL: return 2;
    case LOK_PICKUP_EMBERGUARD_PLATE: return 4;
    case LOK_PICKUP_CAPACITOR_SHARD: return 6;
    case LOK_PICKUP_ECHO_STABILIZER: return 7;
    case LOK_PICKUP_CURRENT_PROOF: return 8;
    case LOK_PICKUP_TUNER_WHISTLE: return 9;
    case LOK_PICKUP_PHASE_DIAL: return 14;
    case LOK_PICKUP_ECHO_SCANNER: return 16;
    case LOK_PICKUP_CINDER_CHARGES: return 17;
    case LOK_PICKUP_FORGE_PAWS: return 18;
    case LOK_PICKUP_MAGLINE: return 19;
    case LOK_PICKUP_HEARTH_PRISM: return 20;
    case LOK_PICKUP_ARCSTEP_SOLES: return 21;
    case LOK_PICKUP_CIRCUIT_KEY: return 24;
    case LOK_PICKUP_SITE_SCHEMATIC: return 26;
    case LOK_PICKUP_PULSE_LOCATOR: return 27;
    case LOK_PICKUP_LEAF_SIGIL: return 28;
    case LOK_PICKUP_WAVE_SIGIL: return 29;
    case LOK_PICKUP_PEAK_SIGIL: return 30;
    case LOK_PICKUP_RAIL_CORE:
    case LOK_PICKUP_CROWN_CORE: return 31;
    case LOK_PICKUP_HEARTH_CORE: return 32;
    case LOK_PICKUP_CORE_FRAGMENT: return 33;
    case LOK_PICKUP_SPARKS: return 34;
    case LOK_PICKUP_CHARGE: return 41;
    case LOK_PICKUP_HEALTH: return 40;
    default: return 34;
    }
}

static int lok_canister_atlas_index(lok_canister_content content)
{
    switch (content) {
    case LOK_CANISTER_EMBER_GEL: return 11;
    case LOK_CANISTER_CHARGE_COOLANT: return 12;
    case LOK_CANISTER_UTILITY_MOTE: return 13;
    case LOK_CANISTER_EMPTY:
    case LOK_CANISTER_CONTENT_COUNT:
    default:
        return 10;
    }
}

static size_t lok_collect_room_sprites(lok_scene_sprite *sprites,
                                       size_t capacity,
                                       const lok_game *game)
{
    const lok_world_room *room =
        lok_world_room_at(game->current_room);
    const lok_world_layers *layers;
    const lok_world_prop *room_props;
    size_t prop_count = 0u;
    size_t prop_limit;
    size_t reserved;
    size_t surplus;
    size_t count = 0u;
    size_t index;

    if (sprites == NULL || game == NULL || room == NULL ||
        capacity == 0u) {
        return 0u;
    }
    layers = lok_world_room_layers(room);
    room_props = lok_world_room_props(room, &prop_count);
    if (room_props == NULL) prop_count = 0u;
    /*
     * Kilix, the enemies, and the room's actors always keep a slot. A room
     * that overruns the scene buffer loses scenery instead, decorative props
     * without a collision footprint first, so that nothing the player can
     * walk into ever becomes invisible.
     */
    reserved = room->npc_count + room->pickup_count +
               game->enemy_count + 1u;
    prop_limit = capacity > reserved ? capacity - reserved : 0u;
    surplus = prop_count > prop_limit ? prop_count - prop_limit : 0u;
    for (index = 0u; index < prop_count; ++index) {
        const lok_world_prop *prop = &room_props[index];
        int cell;
        if (lok_layer_animated_cell(layers, prop->atlas_index, &cell))
            continue;
        if (surplus > 0u &&
            prop->collision_half_width <= 0.0f &&
            prop->collision_height <= 0.0f) {
            surplus -= 1u;
            continue;
        }
        if (count >= prop_limit) break;
        sprites[count++] = (lok_scene_sprite){
            LOK_SCENE_PROP, prop->atlas_index, -1, prop->x, prop->y,
            prop->stable_key
        };
    }
    for (index = 0u; index < room->npc_count; ++index) {
        if (count + 1u >= capacity) break;
        sprites[count++] = (lok_scene_sprite){
            LOK_SCENE_NPC, room->npcs[index].atlas_index, -1,
            room->npcs[index].x, room->npcs[index].y,
            lok_scene_text_key(room->npcs[index].id)
        };
    }
    for (index = 0u; index < room->pickup_count; ++index) {
        const lok_world_pickup *pickup = &room->pickups[index];
        if (lok_game_pickup_collected(game, pickup->state_index))
            continue;
        if (count + 1u >= capacity) break;
        /* Pickups sort on the same foot anchor as every other sprite. */
        sprites[count++] = (lok_scene_sprite){
                LOK_SCENE_PICKUP, lok_pickup_atlas_index(pickup->kind), -1,
                pickup->x, pickup->y + LOK_PICKUP_FOOT_OFFSET,
                pickup->state_index
        };
    }
    for (index = 0u; index < game->enemy_count; ++index) {
        float x;
        float y;
        if (!lok_game_enemy_alive(game, (int)index)) continue;
        if (count + 1u >= capacity) break;
        lok_enemy_render_position(game, (int)index, &x, &y);
        sprites[count++] = (lok_scene_sprite){
            LOK_SCENE_ENEMY, game->enemies[index].atlas_index,
            (int)index, x, y, game->enemies[index].stable_key
        };
    }
    sprites[count] = (lok_scene_sprite){
        LOK_SCENE_PLAYER, 0, -1, game->player_x, game->player_y, 0u
    };
    count += 1u;

    for (index = 1u; index < count; ++index) {
        lok_scene_sprite current = sprites[index];
        size_t insertion = index;

        while (insertion > 0u &&
               (sprites[insertion - 1u].y > current.y ||
                (sprites[insertion - 1u].y == current.y &&
                 (sprites[insertion - 1u].kind > current.kind ||
                  (sprites[insertion - 1u].kind == current.kind &&
                   sprites[insertion - 1u].stable_key >
                       current.stable_key))))) {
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
        lok_draw_image(
            renderer, &renderer->world_view,
            game->player_x + recoil_x - 32.0f,
            game->player_y + recoil_y -
                lok_player_opaque_bottom(&frame), &frame, alpha);
    }
}

/*
 * Contact marks form one pass under the whole scene so that a nearer sprite's
 * shadow cannot fall across an actor standing behind it.
 */
static void lok_draw_room_shadows(lok_renderer *renderer,
                                  const lok_scene_sprite *sprites,
                                  size_t count, const lok_game *game)
{
    size_t index;

    for (index = 0u; index < count; ++index) {
        const lok_scene_sprite *sprite = &sprites[index];

        if (sprite->kind == LOK_SCENE_PLAYER) {
            ki_td_soft_fill_ellipse(
                &renderer->backend, &renderer->world_view,
                game->player_x, game->player_y, 18.0f, 5.0f,
                UINT32_C(0x071017), 0.38f);
        } else if (sprite->kind == LOK_SCENE_PICKUP) {
            ki_td_soft_fill_ellipse(
                &renderer->backend, &renderer->world_view,
                sprite->x, sprite->y - 5.0f, 13.0f, 4.0f,
                UINT32_C(0x66eaff), 0.28f);
        } else if (sprite->kind == LOK_SCENE_ENEMY &&
                   game->enemies[sprite->actor_index]
                       .boss_atlas_index >= 0) {
            ki_td_soft_fill_ellipse(
                &renderer->backend, &renderer->world_view,
                sprite->x, sprite->y - 5.0f, 62.0f, 15.0f,
                UINT32_C(0x03070b), 0.52f);
        } else {
            lok_draw_contact_shadow(renderer, sprite->x, sprite->y);
        }
    }
}

static void lok_draw_room_sprites(lok_renderer *renderer,
                                  const lok_scene_sprite *sprites,
                                  size_t count, const lok_game *game)
{
    size_t index;

    for (index = 0u; index < count; ++index) {
        const lok_scene_sprite *sprite = &sprites[index];
        if (sprite->kind == LOK_SCENE_PLAYER) {
            ki_td_soft_fill_ellipse(
                &renderer->backend, &renderer->world_view,
                sprite->x, sprite->y, 18.0f, 5.0f,
                UINT32_C(0x071017), 0.38f);
        } else if (sprite->kind == LOK_SCENE_PICKUP) {
            ki_td_soft_fill_ellipse(
                &renderer->backend, &renderer->world_view,
                sprite->x, sprite->y + 11.0f, 13.0f, 4.0f,
                UINT32_C(0x66eaff), 0.28f);
        } else if (sprite->kind == LOK_SCENE_ENEMY &&
                   game->enemies[sprite->actor_index].boss_atlas_index >= 0) {
            ki_td_soft_fill_ellipse(
                &renderer->backend, &renderer->world_view,
                sprite->x, sprite->y - 5.0f, 62.0f, 15.0f,
                UINT32_C(0x03070b), 0.52f);
        } else {
            ki_td_soft_fill_ellipse(
                &renderer->backend, &renderer->world_view,
                sprite->x, sprite->y - 3.0f, 17.0f, 6.0f,
                UINT32_C(0x081117), 0.32f);
        }
    }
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
            lok_draw_cell(renderer, &renderer->world_view,
                          &renderer->assets->items, 32, 32,
                          sprite->index, 8, sprite->x - 16.0f,
                          sprite->y - 32.0f - bob, 1.0f);
        } else {
            const lok_enemy *enemy =
                &game->enemies[sprite->actor_index];
            float alpha =
                enemy->hurt_timer > 0.0f &&
                ((game->simulation_tick / UINT64_C(2)) &
                 UINT64_C(1)) != 0u ? 0.32f : 1.0f;
            if (enemy->boss_atlas_index >= 0) {
                lok_draw_cell(
                    renderer, &renderer->world_view,
                    &renderer->assets->bosses, 192, 192,
                    enemy->boss_atlas_index, 3,
                    sprite->x - 96.0f, sprite->y - 174.0f, alpha);
            } else {
                lok_draw_foot_sprite(
                    renderer, &renderer->assets->enemies,
                    sprite->index, 6, sprite->x, sprite->y, alpha);
            }
        }
    }
    if (game->item_raise_timer > 0.0f) {
        int item_index =
            lok_pickup_atlas_index(game->item_raise_kind);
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

static void lok_draw_tool_effect(lok_renderer *renderer,
                                 const lok_game *game)
{
    static const uint32_t colors[LOK_TOOL_COUNT] = {
        UINT32_C(0x66eaff), UINT32_C(0xff793d),
        UINT32_C(0xffc857), UINT32_C(0x6af2c8),
        UINT32_C(0xffd37a), UINT32_C(0xb68cff),
    };
    const lok_world_room *room =
        lok_world_room_at(game->current_room);
    if (game->scanner_timer > 0.0f && room != NULL) {
        size_t index;
        for (index = 0u; index < room->exit_count; ++index) {
            const lok_world_exit *exit = &room->exits[index];
            float x = 256.0f;
            float y = 176.0f;
            switch (exit->direction) {
            case LOK_WORLD_NORTH: y = 28.0f; break;
            case LOK_WORLD_SOUTH: y = 324.0f; break;
            case LOK_WORLD_WEST: x = 28.0f; break;
            case LOK_WORLD_EAST: x = 484.0f; break;
            default: break;
            }
            ki_td_soft_fill_circle(
                &renderer->backend, &renderer->world_view,
                x, y, 10.0f,
                exit->required_flags != 0u || exit->circuit_lock ?
                UINT32_C(0xffd37a) : UINT32_C(0x66eaff),
                0.48f);
        }
        if (room->phase_gate)
            ki_td_soft_fill_circle(
                &renderer->backend, &renderer->world_view,
                256.0f, 176.0f,
                24.0f + (float)(game->simulation_tick % UINT64_C(8)),
                UINT32_C(0x9f8cff), 0.16f);
    }
    if (game->tool_effect_timer > 0.0f &&
        game->selected_tool >= LOK_TOOL_ECHO_SCANNER &&
        game->selected_tool < LOK_TOOL_COUNT) {
        float elapsed =
            1.0f - game->tool_effect_timer / LOK_TOOL_EFFECT_SECONDS;
        float radius = 24.0f + elapsed * 82.0f;
        ki_td_soft_fill_circle(
            &renderer->backend, &renderer->world_view,
            game->player_x, game->player_y - 14.0f,
            radius, colors[game->selected_tool],
            0.22f * (1.0f - elapsed));
    }
}

/*
 * First canvas row the cached background has to restore.
 *
 * lok_draw_hud() opens by repainting rows [0, hud_height) opaquely across the
 * full canvas width, so whatever those rows hold when the frame starts is
 * discarded before the frame is read.  Restoring them from the cache is
 * therefore wasted traffic - an eighth of a 1280x800 canvas.  World passes may
 * still blend into the strip on their way past the top of the room; that only
 * changes intermediate pixels the HUD then overwrites.
 */
static int lok_background_restore_first_row(const lok_renderer *renderer)
{
    int first = renderer->hud_height;

    if (first < 0) first = 0;
    if (first > renderer->height) first = renderer->height;
    return first;
}

/*
 * Copy the cached room background onto the canvas displaced by whole pixels.
 * Camera shake is a rigid translation of an already-composed image, so the
 * layered background never has to be redrawn while the screen is shaking.
 * Exposed edges take the clear colour.
 */
static void lok_blit_cached_background(lok_renderer *renderer,
                                       sr_canvas *canvas,
                                       int offset_x, int offset_y)
{
    const int width = renderer->width;
    const int height = renderer->height;
    int row;

    for (row = lok_background_restore_first_row(renderer); row < height;
         ++row) {
        int source_row = row - offset_y;
        uint32_t *destination = canvas->px + (size_t)row * (size_t)width;
        if (source_row < 0 || source_row >= height) {
            int column;
            for (column = 0; column < width; ++column)
                destination[column] = UINT32_C(0x090c12);
            continue;
        }
        {
            const uint32_t *source =
                renderer->room_background +
                (size_t)source_row * (size_t)width;
            int copy_start = offset_x > 0 ? offset_x : 0;
            int copy_end = width + (offset_x < 0 ? offset_x : 0);
            int column;
            for (column = 0; column < copy_start; ++column)
                destination[column] = UINT32_C(0x090c12);
            for (column = copy_end; column < width; ++column)
                destination[column] = UINT32_C(0x090c12);
            if (copy_end > copy_start) {
                (void)memcpy(
                    destination + copy_start,
                    source + copy_start - offset_x,
                    (size_t)(copy_end - copy_start) *
                    sizeof destination[0]);
            }
        }
    }
}

void lok_render_frame(lok_renderer *renderer, const lok_game *game)
{
    lok_scene_sprite sprites[LOK_MAX_SCENE_SPRITES];
    sr_canvas *canvas;
    ki_td_view unshaken_view;
    size_t sprite_count;
    int shake_pixels_x = 0;
    int shake_pixels_y = 0;
    if (renderer == NULL || game == NULL ||
        !lok_renderer_assets_ready(renderer)) {
        return;
    }
    if (game->minigame_kind != LOK_MINIGAME_NONE) {
        lok_draw_minigame(renderer, game);
        return;
    }
    canvas = ki_td_soft_canvas(&renderer->backend);
    if (canvas == NULL || canvas->px == NULL) return;
    unshaken_view = renderer->world_view;
    if (game->camera_shake_timer > 0.0f) {
        float magnitude =
            8.0f * game->camera_shake_timer /
            LOK_CAMERA_SHAKE_SECONDS;
        /*
         * The view offset is a whole-canvas-pixel displacement, so a shaking
         * frame is a rigid translation of an already-composed image.  Copying
         * the cached background at that offset is pixel-identical to redrawing
         * every layer through the shaken view, and keeps the cache useful for
         * the whole shake instead of bypassing it.
         */
        shake_pixels_x = ki_td_shake_axis(
            (uint32_t)game->simulation_tick, magnitude,
            UINT32_C(0x6d2b79f5));
        shake_pixels_y = ki_td_shake_axis(
            (uint32_t)game->simulation_tick, magnitude,
            UINT32_C(0x1b873593));
        renderer->world_view.offset_x += shake_pixels_x;
        renderer->world_view.offset_y += shake_pixels_y;
    }
    if (renderer->room_background_valid &&
        renderer->room_background_room == game->current_room &&
        renderer->room_background_flags == game->world_flags &&
        renderer->room_background_pixels ==
            (size_t)renderer->width * (size_t)renderer->height) {
        if (shake_pixels_x == 0 && shake_pixels_y == 0) {
            size_t skipped =
                (size_t)lok_background_restore_first_row(renderer) *
                (size_t)renderer->width;

            (void)memcpy(
                canvas->px + skipped,
                renderer->room_background + skipped,
                (renderer->room_background_pixels - skipped) *
                sizeof renderer->room_background[0]);
        } else {
            lok_blit_cached_background(
                renderer, canvas, shake_pixels_x, shake_pixels_y);
        }
    } else {
        /*
         * Compose the background through the unshaken view so the cache
         * never bakes in a displacement, then apply the shake by copying it
         * back displaced.
         */
        ki_td_view shaken_view = renderer->world_view;
        renderer->world_view = unshaken_view;
        ki_td_soft_clear(&renderer->backend, UINT32_C(0x090c12));
        lok_draw_room_background(renderer, game);
        renderer->world_view = shaken_view;
        if (renderer->room_background != NULL) {
            (void)memcpy(
                renderer->room_background, canvas->px,
                renderer->room_background_pixels *
                sizeof renderer->room_background[0]);
            renderer->room_background_room = game->current_room;
            renderer->room_background_flags = game->world_flags;
            renderer->room_background_valid = true;
            if (shake_pixels_x != 0 || shake_pixels_y != 0) {
                lok_blit_cached_background(
                    renderer, canvas, shake_pixels_x, shake_pixels_y);
            }
        }
    }
    sprite_count = lok_collect_room_sprites(
        sprites, sizeof sprites / sizeof sprites[0], game);
    lok_draw_room_shadows(renderer, sprites, sprite_count, game);
    lok_draw_room_sprites(renderer, sprites, sprite_count, game);
    lok_draw_enemy_attack(renderer, game);
    lok_draw_laser(renderer, game);
    lok_draw_attack_effect(renderer, game);
    lok_draw_tool_effect(renderer, game);
    lok_draw_room_decoration_high(renderer, game);
    lok_draw_room_animated_cells(renderer, game);
    renderer->world_view = unshaken_view;
    lok_draw_hud(renderer, game);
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

static void lok_draw_minigame(lok_renderer *renderer,
                              const lok_game *game)
{
    const kilix_asset_image *background;
    sr_canvas *canvas;
    ki_td_view view;
    char title[64];
    char status[96];
    float board_unit;
    int index;
    int scale =
        renderer->width >= 1000 && renderer->height >= 650 ? 2 : 1;
    int background_index = (int)game->minigame_kind - 1;
    if (background_index < 0 || background_index >= 3)
        return;
    background =
        renderer->assets->minigame_backgrounds[background_index];
    ki_td_soft_clear(&renderer->backend, UINT32_C(0x02070c));
    lok_draw_cinematic_plate(renderer, background, 1.0f);
    canvas = ki_td_soft_canvas(&renderer->backend);
    if (canvas == NULL) return;
    view = (ki_td_view){
        renderer->width, renderer->height, 1.0f, 0, 0, 0, 0
    };
    switch (game->minigame_kind) {
    case LOK_MINIGAME_EMBER_RANGE:
        (void)snprintf(title, sizeof title, "EMBER RANGE");
        break;
    case LOK_MINIGAME_CIRCUIT_WEAVE:
        (void)snprintf(title, sizeof title, "CIRCUIT WEAVE");
        break;
    case LOK_MINIGAME_RELAY_RUN:
        (void)snprintf(title, sizeof title, "RELAY RUN");
        break;
    case LOK_MINIGAME_NONE:
    case LOK_MINIGAME_COUNT:
    default:
        title[0] = '\0';
        break;
    }
    if (game->minigame_practice)
        (void)snprintf(
            status, sizeof status, "SCORE %02d   UNTIMED PRACTICE",
            game->minigame_score);
    else
        (void)snprintf(
            status, sizeof status, "SCORE %02d   TIME %02d",
            game->minigame_score, (int)ceilf(game->minigame_timer));
    ki_td_soft_fill_rect_px(
        &renderer->backend, 0.0f, 0.0f,
        (float)renderer->width, (float)(54 * scale),
        UINT32_C(0x06111e), 0.88f);
    sr_text_shadow(
        canvas, (float)(16 * scale), (float)(12 * scale),
        title, UINT32_C(0xffd37a), 1.0f, scale);
    sr_text_shadow(
        canvas, (float)(16 * scale), (float)(34 * scale),
        status, UINT32_C(0xf4ead5), 1.0f, scale);
    if (game->minigame_phase != LOK_MINIGAME_PHASE_PLAY &&
        game->minigame_phase != LOK_MINIGAME_PHASE_RETRY) {
        const char *heading;
        const char *line;
        const char *controls;
        int panel_width = renderer->width * 7 / 10;
        int panel_height = 150 * scale;
        int panel_x;
        int panel_y;
        int widest;
        if (game->minigame_phase == LOK_MINIGAME_PHASE_RESULT) {
            heading = game->minigame_result_medal ?
                      "MEDAL EARNED" :
                      game->minigame_practice ?
                      "PRACTICE COMPLETE" : "RUN COMPLETE";
            line = game->minigame_result_medal ?
                   "20 SPARKS AWARDED ON FIRST MEDAL" :
                   game->minigame_practice ?
                   "PRACTICE DOES NOT CHANGE RECORDS OR REWARDS" :
                   "TRY AGAIN TO REACH THE MEDAL THRESHOLD";
            controls = "ENTER RETRY   ESC RETURN TO TOWN";
        } else {
            heading = "BRIEFING";
            if (game->minigame_kind == LOK_MINIGAME_EMBER_RANGE)
                line = "TRACK THE MARKED LANE AND FIRE EIGHT SHOTS";
            else if (game->minigame_kind ==
                     LOK_MINIGAME_CIRCUIT_WEAVE)
                line = "LINK SIX MARKED NODES WITHOUT OVERHEATING";
            else
                line = "CARRY THE EMBER; MOVE AND BOOST AT CHECKPOINTS";
            controls =
                /*
                 * Was "ENTER BEGIN   I DURING PLAY: UNTIMED PRACTICE   ESC
                 * EXIT" - 56 characters, 896 pixels, wider than a 1000-pixel
                 * window can give a centred panel however it is sized. The
                 * shorter form says the same thing: I toggles practice.
                 */
                "ENTER BEGIN   I UNTIMED PRACTICE   ESC EXIT";
        }
        /*
         * The briefing controls line is the longest string in the interface:
         * ENTER BEGIN / I DURING PLAY: UNTIMED PRACTICE / ESC EXIT needs 896
         * pixels, while seven tenths of a 1280-wide window affords 824.  This
         * one overflowed at the size everything else was laid out for, and
         * only fitted from 1600 across.
         */
        widest = sr_text_width(controls, scale);
        if (sr_text_width(line, scale) > widest)
            widest = sr_text_width(line, scale);
        if (sr_text_width(heading, scale) > widest)
            widest = sr_text_width(heading, scale);
        if (widest + 36 * scale > panel_width)
            panel_width = widest + 36 * scale;
        if (panel_width > renderer->width - 24 * scale)
            panel_width = renderer->width - 24 * scale;
        panel_x = (renderer->width - panel_width) / 2;
        panel_y = (renderer->height - panel_height) / 2;
        lok_panel_guard_begin(panel_x + 18 * scale,
                              panel_x + panel_width - 18 * scale);
        sr_fill_rect(
            canvas, (float)panel_x, (float)panel_y,
            (float)panel_width, (float)panel_height,
            UINT32_C(0x06111e), 0.94f);
        sr_fill_rect(
            canvas, (float)panel_x, (float)panel_y,
            (float)panel_width, (float)(3 * scale),
            UINT32_C(0xe77c29), 1.0f);
        lok_panel_text(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 22 * scale), heading,
            UINT32_C(0xffd37a), 1.0f, scale);
        lok_panel_text(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 57 * scale), line,
            UINT32_C(0xf4ead5), 1.0f, scale);
        lok_panel_text(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 105 * scale), controls,
            UINT32_C(0xa8c9d2), 1.0f, scale);
        lok_panel_guard_end();
        return;
    }
    /*
     * Positions are fractions of the window but the pieces drawn at them were
     * fixed pixel sizes, so a board laid out for 1280 had targets half again
     * too large at 1000 and two thirds too small at 1920. Scale the pieces by
     * the same window the positions use.
     */
    board_unit = (float)renderer->width / 1280.0f;
    if (board_unit < 0.6f) {
        board_unit = 0.6f;
    }
    if (game->minigame_kind == LOK_MINIGAME_EMBER_RANGE) {
        for (index = 0; index < 5; ++index) {
            float x = (float)renderer->width *
                      (0.18f + (float)index * 0.16f);
            float y = (float)renderer->height * 0.58f;
            ki_td_soft_fill_circle(
                &renderer->backend, &view, x, y,
                (index == game->minigame_cursor ? 25.0f : 19.0f) *
                    board_unit,
                index == game->minigame_target ?
                UINT32_C(0xff5964) : UINT32_C(0x24394c),
                0.86f);
            if (index == game->minigame_cursor)
                ki_td_soft_fill_circle(
                    &renderer->backend, &view, x, y,
                    7.0f * board_unit, UINT32_C(0xffd37a), 1.0f);
        }
    } else if (game->minigame_kind ==
               LOK_MINIGAME_CIRCUIT_WEAVE) {
        static const float positions[4][2] = {
            {0.34f, 0.42f}, {0.66f, 0.42f},
            {0.34f, 0.70f}, {0.66f, 0.70f},
        };
        for (index = 0; index < 4; ++index) {
            float x = (float)renderer->width * positions[index][0];
            float y = (float)renderer->height * positions[index][1];
            ki_td_soft_fill_circle(
                &renderer->backend, &view, x, y,
                (index == game->minigame_cursor ? 34.0f : 27.0f) *
                    board_unit,
                index == game->minigame_target ?
                UINT32_C(0x66eaff) : UINT32_C(0x263245),
                0.90f);
            ki_td_soft_fill_circle(
                &renderer->backend, &view, x, y, 8.0f * board_unit,
                index == game->minigame_cursor ?
                UINT32_C(0xffd37a) : UINT32_C(0x6a7c8c), 1.0f);
        }
    } else {
        float progress =
            game->minigame_score < 12 ?
            (float)game->minigame_score / 12.0f : 1.0f;
        ki_td_soft_fill_rect_px(
            &renderer->backend,
            (float)renderer->width * 0.16f,
            (float)renderer->height * 0.72f,
            (float)renderer->width * 0.68f, 28.0f * board_unit,
            UINT32_C(0x08111c), 0.92f);
        ki_td_soft_fill_rect_px(
            &renderer->backend,
            (float)renderer->width * 0.16f + 4.0f * board_unit,
            (float)renderer->height * 0.72f + 4.0f * board_unit,
            ((float)renderer->width * 0.68f - 8.0f * board_unit) * progress,
            20.0f * board_unit, UINT32_C(0xff8b2f), 1.0f);
    }
    lok_panel_guard_begin(16 * scale, renderer->width - 16 * scale);
    lok_panel_text(
        canvas, (float)(16 * scale),
        (float)renderer->height - (float)(22 * scale),
        game->minigame_kind == LOK_MINIGAME_RELAY_RUN ?
        "MOVE TO RUN   Z BOOST   I PRACTICE   ESC END" :
        "UP/DOWN SELECT   Z/ENTER ACT   I PRACTICE   ESC END",
        UINT32_C(0xf4ead5), 1.0f, scale);
    lok_panel_guard_end();
}

static int lok_screen_text_scale(const lok_renderer *renderer)
{
    return renderer->width >= 1000 && renderer->height >= 650 ? 2 : 1;
}

void lok_render_title(lok_renderer *renderer,
                      const bool has_saves[3],
                      unsigned int selected_slot,
                      const char *message)
{
    sr_canvas *canvas;
    int scale;
    unsigned int slot;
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
    panel_y = (float)renderer->height * 0.59f;
    panel_width = (float)renderer->width * 0.40f;
    /*
     * Forty percent is a ratio and the text is a fixed size, so the longest
     * slot line - "> SLOT 1  BEGIN THE COLD SPARK" at 480 pixels - reached
     * the panel edge at 1280x800 and crossed it below that. The title is the
     * first thing anyone sees, so widen to hold the line.
     */
    {
        int needed = sr_text_width("> SLOT 1  BEGIN THE COLD SPARK", scale) +
                     30 * scale;
        if ((float)needed > panel_width) {
            panel_width = (float)needed;
        }
        if (panel_x + panel_width >
            (float)renderer->width - 12.0f * (float)scale) {
            panel_width = (float)renderer->width -
                          12.0f * (float)scale - panel_x;
        }
    }
    panel_height = (float)renderer->height * 0.33f;
    ki_td_soft_fill_rect_px(
        &renderer->backend, panel_x, panel_y,
        panel_width, panel_height, UINT32_C(0x06111e), 0.86f);
    ki_td_soft_fill_rect_px(
        &renderer->backend, panel_x, panel_y,
        panel_width, 3.0f * (float)scale,
        UINT32_C(0xe77c29), 1.0f);
    lok_panel_guard_begin((int)(panel_x + 14.0f * (float)scale),
                          (int)(panel_x + panel_width - 8.0f * (float)scale));
    lok_panel_text(
        canvas, panel_x + 14.0f * (float)scale,
        panel_y + 15.0f * (float)scale,
        "THREE SAVE SLOTS", UINT32_C(0xffd37a), 1.0f, scale);
    for (slot = 0u; slot < 3u; ++slot) {
        char label[64];
        bool occupied = has_saves != NULL && has_saves[slot];
        (void)snprintf(
            label, sizeof label, "%c SLOT %u  %s",
            selected_slot == slot + 1u ? '>' : ' ',
            slot + 1u, occupied ? "RETURN HEARTHSIDE" :
                                 "BEGIN THE COLD SPARK");
        lok_panel_text(
            canvas, panel_x + 15.0f * (float)scale,
            panel_y + (42.0f + (float)slot * 23.0f) *
                      (float)scale,
            label, occupied ? UINT32_C(0xf4ead5) :
                              UINT32_C(0xa8c9d2),
            1.0f, scale);
    }
    lok_panel_text(
        canvas, panel_x + 15.0f * (float)scale,
        panel_y + 116.0f * (float)scale,
        message != NULL && message[0] != '\0' ?
            message : "ARROWS + ENTER",
        UINT32_C(0x9bcbd1), 1.0f, scale);
    lok_panel_guard_end();
}

static bool lok_map_state_bit(const uint64_t *words, size_t index)
{
    return words != NULL && index < LOK_MAX_WORLD_EXITS &&
           (words[index / 64u] &
            (UINT64_C(1) << (index % 64u))) != 0u;
}

static void lok_map_display_name(const char *identifier,
                                 char *output, size_t output_size)
{
    size_t index;
    if (output == NULL || output_size == 0u) return;
    if (identifier == NULL) {
        output[0] = '\0';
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

static bool lok_map_site_revealed(const lok_game *game,
                                  const lok_world_room *room,
                                  const char *site,
                                  bool has_schematic)
{
    size_t index;
    if (game == NULL || room == NULL || site == NULL ||
        room->site == NULL || strcmp(room->site, site) != 0)
        return false;
    index = (size_t)(room - lok_world_rooms);
    return has_schematic || lok_game_room_visited(game, index);
}

static bool lok_map_surface_revealed(const lok_game *game,
                                     const lok_world_room *room,
                                     const char *layer,
                                     const char *region)
{
    size_t index;
    if (game == NULL || room == NULL || layer == NULL ||
        region == NULL || room->region == NULL ||
        strcmp(room->layer, layer) != 0 ||
        strcmp(room->region, region) != 0 ||
        (room->kind != LOK_WORLD_OVERWORLD &&
         room->kind != LOK_WORLD_SETTLEMENT))
        return false;
    index = (size_t)(room - lok_world_rooms);
    return lok_game_room_visited(game, index);
}

static void lok_map_room_position(const lok_renderer *renderer,
                                  const lok_world_room *room,
                                  const char *site,
                                  const char *region,
                                  const char *layer,
                                  float header_height,
                                  float footer_height,
                                  float *x, float *y)
{
    if (site != NULL) {
        size_t index;
        size_t ordinal = 0u;
        size_t site_count = 0u;
        size_t columns;
        size_t rows;
        for (index = 0u; index < lok_world_room_count; ++index) {
            const lok_world_room *candidate = &lok_world_rooms[index];
            if (candidate->site != NULL &&
                strcmp(candidate->site, site) == 0) {
                if (candidate == room) ordinal = site_count;
                site_count += 1u;
            }
        }
        columns = site_count == 9u ? 3u : 4u;
        rows = (site_count + columns - 1u) / columns;
        *x = (float)renderer->width *
             (0.10f + 0.47f *
              ((float)(ordinal % columns) + 0.5f) /
              (float)columns);
        *y = header_height +
             ((float)renderer->height -
              header_height - footer_height) *
             (((float)(ordinal / columns) + 0.5f) /
              (float)rows);
    } else {
        int minimum_x = room->address_x;
        int maximum_x = room->address_x;
        int minimum_y = room->address_y;
        int maximum_y = room->address_y;
        size_t index;
        float columns;
        float rows;
        for (index = 0u; index < lok_world_room_count; ++index) {
            const lok_world_room *candidate = &lok_world_rooms[index];
            if (candidate->region == NULL ||
                region == NULL || layer == NULL ||
                strcmp(candidate->region, region) != 0 ||
                strcmp(candidate->layer, layer) != 0 ||
                (candidate->kind != LOK_WORLD_OVERWORLD &&
                 candidate->kind != LOK_WORLD_SETTLEMENT))
                continue;
            if (candidate->address_x < minimum_x)
                minimum_x = candidate->address_x;
            if (candidate->address_x > maximum_x)
                maximum_x = candidate->address_x;
            if (candidate->address_y < minimum_y)
                minimum_y = candidate->address_y;
            if (candidate->address_y > maximum_y)
                maximum_y = candidate->address_y;
        }
        columns = (float)(maximum_x - minimum_x + 1);
        rows = (float)(maximum_y - minimum_y + 1);
        *x = (float)renderer->width *
             (0.05f + 0.56f *
              ((float)(room->address_x - minimum_x) + 0.5f) /
              columns);
        *y = header_height +
             ((float)renderer->height -
              header_height - footer_height) *
             (0.08f + 0.84f *
              ((float)(room->address_y - minimum_y) + 0.5f) /
              rows);
    }
}

static bool lok_map_exit_opened(const lok_game *game, size_t room_index,
                                const lok_world_exit *exit)
{
    const lok_world_room *target;
    size_t index;
    if (lok_map_state_bit(game->opened_exits, exit->state_index))
        return true;
    target = lok_world_room_at(exit->target_room);
    if (target == NULL) return false;
    for (index = 0u; index < target->exit_count; ++index)
        if (target->exits[index].target_room == room_index &&
            lok_map_state_bit(
                game->opened_exits,
                target->exits[index].state_index))
            return true;
    return false;
}

static bool lok_map_room_has_unopened_cache(
    const lok_game *game, const lok_world_room *room)
{
    size_t index;
    if (strstr(room->id, "cache") == NULL) return false;
    for (index = 0u; index < room->pickup_count; ++index)
        if (!lok_game_pickup_collected(
                game, room->pickups[index].state_index))
            return true;
    return false;
}

static int lok_map_restored_count(uint64_t flags)
{
    static const uint64_t restored[] = {
        LOK_WORLD_FLAG_COLD_SPARK_CLEARED,
        LOK_WORLD_FLAG_LEAF_SIGIL,
        LOK_WORLD_FLAG_WAVE_SIGIL,
        LOK_WORLD_FLAG_PEAK_SIGIL,
        LOK_WORLD_FLAG_RAIL_CORE,
        LOK_WORLD_FLAG_CROWN_CORE,
    };
    size_t index;
    int count = 0;
    for (index = 0u;
         index < sizeof restored / sizeof restored[0]; ++index)
        if ((flags & restored[index]) != 0u) count += 1;
    return count;
}

void lok_render_map(lok_renderer *renderer, const lok_game *game,
                    bool show_echo_layer)
{
    sr_canvas *canvas;
    const kilix_asset_image *map;
    const lok_world_room *current;
    const char *layer;
    const char *site;
    const char *area_region;
    ki_td_view map_view;
    size_t room_index;
    size_t current_marker;
    int landmark_count = 0;
    int scale;
    float header_height;
    float footer_height;
    bool has_schematic = false;
    bool has_locator = false;
    if (renderer == NULL || game == NULL ||
        !lok_renderer_assets_ready(renderer))
        return;
    ki_td_soft_clear(&renderer->backend, UINT32_C(0x02070c));
    current = lok_world_room_at(game->current_room);
    area_region = current != NULL && current->region != NULL ?
                  current->region : "embercross-basin";
    site = current != NULL &&
           (current->kind == LOK_WORLD_CAVE ||
            current->kind == LOK_WORLD_LAIR) ?
           current->site : NULL;
    layer = show_echo_layer ? "echo" : "hearthside";
    current_marker = game->current_room;
    if (site == NULL && current != NULL &&
        strcmp(current->layer, layer) != 0) {
        size_t corresponding =
            lok_world_find_corresponding(game->current_room, layer);
        if (corresponding < lok_world_room_count)
            current_marker = corresponding;
    }
    if (site != NULL && current != NULL &&
        current->site_index >= 0 &&
        current->site_index < LOK_LAIR_SITE_COUNT) {
        has_schematic =
            (game->site_schematics &
             (uint8_t)(UINT8_C(1) << current->site_index)) != 0u;
        has_locator =
            (game->pulse_locators &
             (uint8_t)(UINT8_C(1) << current->site_index)) != 0u;
    }
    map = strcmp(layer, "echo") == 0 ?
          renderer->assets->echo_map :
          renderer->assets->hearthside_map;
    lok_draw_cinematic_plate(renderer, map, site != NULL ? 0.30f : 0.58f);
    canvas = ki_td_soft_canvas(&renderer->backend);
    if (canvas == NULL) return;
    scale = lok_screen_text_scale(renderer);
    header_height = 50.0f * (float)scale;
    footer_height = 58.0f * (float)scale;
    map_view = (ki_td_view){
        renderer->width, renderer->height, 1.0f, 0, 0, 0, 0
    };
    ki_td_soft_fill_rect_px(
        &renderer->backend,
        (float)renderer->width * 0.03f,
        header_height + 8.0f * (float)scale,
        (float)renderer->width * 0.61f,
        (float)renderer->height -
        header_height - footer_height -
        16.0f * (float)scale,
        UINT32_C(0x06111e), 0.46f);

    for (room_index = 0u;
         room_index < lok_world_room_count; ++room_index) {
        const lok_world_room *room = &lok_world_rooms[room_index];
        size_t exit_index;
        bool room_revealed =
            site != NULL ?
            lok_map_site_revealed(
                game, room, site, has_schematic) :
            lok_map_surface_revealed(
                game, room, layer, area_region) ||
            room_index == current_marker;
        if (!room_revealed) continue;
        for (exit_index = 0u;
             exit_index < room->exit_count; ++exit_index) {
            const lok_world_exit *exit = &room->exits[exit_index];
            const lok_world_room *target =
                lok_world_room_at(exit->target_room);
            bool target_revealed;
            bool opened;
            bool blocked;
            float x0;
            float y0;
            float x1;
            float y1;
            if (target == NULL) continue;
            target_revealed =
                site != NULL ?
                lok_map_site_revealed(
                    game, target, site, has_schematic) :
                lok_map_surface_revealed(
                    game, target, layer, area_region) ||
                exit->target_room == current_marker;
            opened = lok_map_exit_opened(game, room_index, exit);
            blocked =
                lok_map_state_bit(
                    game->inspected_exits, exit->state_index) &&
                !opened &&
                (((game->world_flags & exit->required_flags) !=
                  exit->required_flags) || exit->circuit_lock);
            lok_map_room_position(
                renderer, room, site, area_region, layer, header_height,
                footer_height, &x0, &y0);
            if (target_revealed && room_index < exit->target_room) {
                lok_map_room_position(
                    renderer, target, site, area_region, layer,
                    header_height,
                    footer_height, &x1, &y1);
                ki_td_soft_line_px(
                    &renderer->backend, x0, y0, x1, y1,
                    opened ? 3.0f : 2.0f,
                    opened ? UINT32_C(0x69f7b2) :
                    has_schematic ? UINT32_C(0x5b7481) :
                                    UINT32_C(0x66eaff),
                    opened ? 0.92f : 0.64f);
            }
            if (blocked) {
                float dx = 0.0f;
                float dy = 0.0f;
                if (target_revealed) {
                    lok_map_room_position(
                        renderer, target, site, area_region, layer,
                        header_height,
                        footer_height, &x1, &y1);
                    dx = (x1 - x0) * 0.22f;
                    dy = (y1 - y0) * 0.22f;
                } else {
                    dx = exit->direction == LOK_WORLD_WEST ? -20.0f :
                         exit->direction == LOK_WORLD_EAST ? 20.0f : 0.0f;
                    dy = exit->direction == LOK_WORLD_NORTH ? -20.0f :
                         exit->direction == LOK_WORLD_SOUTH ? 20.0f : 0.0f;
                }
                x1 = x0 + dx;
                y1 = y0 + dy;
                ki_td_soft_line_px(
                    &renderer->backend,
                    x1 - 5.0f, y1 - 5.0f,
                    x1 + 5.0f, y1 + 5.0f,
                    3.0f, UINT32_C(0xff5964), 1.0f);
                ki_td_soft_line_px(
                    &renderer->backend,
                    x1 + 5.0f, y1 - 5.0f,
                    x1 - 5.0f, y1 + 5.0f,
                    3.0f, UINT32_C(0xff5964), 1.0f);
            }
        }
    }

    for (room_index = 0u;
         room_index < lok_world_room_count; ++room_index) {
        const lok_world_room *room = &lok_world_rooms[room_index];
        float x;
        float y;
        uint32_t color;
        bool visited = lok_game_room_visited(game, room_index);
        bool revealed =
            site != NULL ?
            lok_map_site_revealed(
                game, room, site, has_schematic) :
            lok_map_surface_revealed(
                game, room, layer, area_region) ||
            room_index == current_marker;
        bool locator_mark =
            site != NULL && has_locator &&
            (room->boss ||
             lok_map_room_has_unopened_cache(game, room));
        if (!revealed)
            continue;
        lok_map_room_position(
            renderer, room, site, area_region, layer, header_height,
            footer_height, &x, &y);
        color = room_index == current_marker ?
                UINT32_C(0xffd37a) :
                (lok_game_room_cleared(game, room_index) ?
                 UINT32_C(0x69f7b2) :
                 visited ? UINT32_C(0x66eaff) :
                           UINT32_C(0x5b7481));
        if (room->kind == LOK_WORLD_SETTLEMENT ||
            room->shop || room->minigame != NULL) {
            ki_td_soft_fill_rect_px(
                &renderer->backend, x - 5.0f, y - 5.0f,
                10.0f, 10.0f, color, 1.0f);
        } else {
            ki_td_soft_fill_circle(
                &renderer->backend, &map_view, x, y,
                room_index == current_marker ? 7.0f : 4.0f,
                color, visited ? 1.0f : 0.72f);
        }
        if (locator_mark)
            ki_td_soft_fill_circle(
                &renderer->backend, &map_view, x, y,
                10.0f, room->boss ?
                UINT32_C(0xff5964) : UINT32_C(0xffa64d), 0.48f);
        if (site == NULL && room->phase_gate &&
            (game->world_flags &
             lok_region_restored_flag(room)) != 0u)
            ki_td_soft_fill_circle(
                &renderer->backend, &map_view, x, y,
                9.0f, UINT32_C(0xffd37a), 0.42f);
    }

    ki_td_soft_fill_rect_px(
        &renderer->backend, 0.0f, 0.0f,
        (float)renderer->width, header_height,
        UINT32_C(0x06111e), 0.92f);
    ki_td_soft_fill_rect_px(
        &renderer->backend, 0.0f,
        (float)renderer->height - footer_height,
        (float)renderer->width, footer_height,
        UINT32_C(0x06111e), 0.92f);
    {
        char heading[160];
        char place[80];
        char objective[192];
        if (site != NULL) {
            lok_map_display_name(site, place, sizeof place);
            (void)snprintf(
                heading, sizeof heading,
                "%s SITE MAP  //  SCHEMATIC %s  LOCATOR %s",
                place, has_schematic ? "ON" : "MISSING",
                has_locator ? "ON" : "MISSING");
        } else {
            lok_map_display_name(area_region, place, sizeof place);
            (void)snprintf(
                heading, sizeof heading,
                "%s AREA MAP  //  %s  //  BEACONS %d/6",
                place,
                show_echo_layer ? "ECHO" : "HEARTHSIDE",
                lok_map_restored_count(game->world_flags));
        }
        sr_text_shadow(
            canvas, 12.0f * (float)scale,
            9.0f * (float)scale, heading,
            UINT32_C(0xf4ead5), 1.0f, scale);
        sr_text_shadow(
            canvas, 12.0f * (float)scale,
            29.0f * (float)scale,
            "GOLD YOU / BEACON   CYAN VISITED   GREEN CLEARED   RED X BLOCKED",
            UINT32_C(0x9bcbd1), 1.0f, scale);
        (void)snprintf(
            objective, sizeof objective,
            "OBJECTIVE: %.92s", lok_game_objective(game));
        sr_text_shadow(
            canvas, 12.0f * (float)scale,
            (float)renderer->height -
            43.0f * (float)scale,
            objective, UINT32_C(0x69eaff), 1.0f, scale);
        sr_text_shadow(
            canvas, 12.0f * (float)scale,
            (float)renderer->height -
            20.0f * (float)scale,
            site != NULL ?
            "M / ESC: RETURN   SCHEMATIC REVEALS ROOMS; LOCATOR MARKS SIGNALS" :
            "LEFT / RIGHT: CORRESPONDING LAYER   M / ESC: RETURN",
            UINT32_C(0x9bcbd1), 1.0f, scale);
    }

    ki_td_soft_fill_rect_px(
        &renderer->backend,
        (float)renderer->width * 0.66f,
        header_height + 8.0f * (float)scale,
        (float)renderer->width * 0.32f,
        (float)renderer->height -
        header_height - footer_height -
        16.0f * (float)scale,
        UINT32_C(0x06111e), 0.72f);
    sr_text_shadow(
        canvas, (float)renderer->width * 0.68f,
        header_height + 18.0f * (float)scale,
        "NAMED LANDMARKS", UINT32_C(0xffd37a), 1.0f, scale);
    for (room_index = 0u;
         room_index < lok_world_room_count &&
         landmark_count < 8; ++room_index) {
        const lok_world_room *room = &lok_world_rooms[room_index];
        bool revealed =
            site != NULL ?
            lok_map_site_revealed(
                game, room, site, has_schematic) :
            lok_map_surface_revealed(
                game, room, layer, area_region) ||
            room_index == current_marker;
        bool landmark =
            room_index == current_marker ||
            room->kind == LOK_WORLD_SETTLEMENT ||
            room->shop || room->phase_gate ||
            room->minigame != NULL || room->boss ||
            (site != NULL && strstr(room->id, "cache") != NULL);
        if (revealed && landmark) {
            char name[48];
            char line[56];
            /*
             * The list is drawn at 68% of the width, so what fits depends on
             * the resolution.  A fixed 34-character cut ran the longest names
             * - HEARTHMARKET FORGE ROW - off the right edge of the screen
             * entirely, so measure the room that is actually left and trim
             * the name to it.
             */
            int list_x = (int)((float)renderer->width * 0.68f);
            int room_for_text = renderer->width - list_x - 12 * scale;
            size_t limit = sizeof name - 1u;
            lok_map_display_name(room->id, name, sizeof name);
            (void)snprintf(
                line, sizeof line, "%c %s",
                room_index == current_marker ? '>' :
                room->boss ? '!' :
                room->phase_gate ? '*' : '+',
                name);
            while (limit > 0u && sr_text_width(line, scale) > room_for_text) {
                limit -= 1u;
                name[limit] = '\0';
                (void)snprintf(
                    line, sizeof line, "%c %s",
                    room_index == current_marker ? '>' :
                    room->boss ? '!' :
                    room->phase_gate ? '*' : '+',
                    name);
            }
            sr_text_shadow(
                canvas, (float)list_x,
                header_height +
                (42.0f + 18.0f * (float)landmark_count) *
                (float)scale,
                line, room_index == current_marker ?
                UINT32_C(0xffd37a) : UINT32_C(0xf4ead5),
                1.0f, scale);
            landmark_count += 1;
        }
    }
    if (landmark_count == 0) {
        sr_text_shadow(
            canvas, (float)renderer->width * 0.68f,
            header_height + 42.0f * (float)scale,
            "NO VERIFIED LANDMARKS",
            UINT32_C(0x6a7c8c), 1.0f, scale);
    }
}

void lok_render_help(lok_renderer *renderer, const lok_game *game)
{
    static const char *lines[] = {
        "ARROWS / WASD   MOVE AND MENU",
        "SPACE / Z       LASER AT FULL VITALITY + CHARGE; ELSE RIFLE BUTT",
        "E               USE THE EQUIPPED FIELD TOOL",
        "TAB / I         FIELD KIT; EQUIP TOOLS OR USE CANISTERS",
        "ENTER           TALK, BUY, ACT, OR CONFIRM",
        "M               CURRENT AREA MAP; LEFT/RIGHT SWITCHES CORRESPONDENCE",
        "AT BEACONS      ENTER FOR PHASE SHIFT / SIX-STOP TRANSIT",
        "P               PAUSE; ENTER SAVES TO THE ACTIVE SLOT",
        "H / ?           OPEN OR CLOSE THIS HELP",
        "V               MUTE OR RESTORE AUDIO",
        "C               CINEMATIC GALLERY",
        "ESC             BACK; IN A MINIGAME, END THE RUN",
        "Q               SAVE AND QUIT",
        "LOK_BIND_*      OPTIONAL SINGLE-KEY ACCESSIBILITY REBINDING",
    };
    sr_canvas *canvas;
    int scale;
    int panel_x;
    int panel_y;
    int panel_width;
    int panel_height;
    size_t index;
    char objective[160];
    if (renderer == NULL || game == NULL ||
        !lok_renderer_assets_ready(renderer))
        return;
    lok_render_frame(renderer, game);
    canvas = ki_td_soft_canvas(&renderer->backend);
    if (canvas == NULL) return;
    scale = lok_screen_text_scale(renderer);
    panel_x = renderer->width / 20;
    panel_y = renderer->height / 12;
    panel_width = renderer->width - panel_x * 2;
    panel_height = renderer->height - panel_y * 2;
    sr_fill_rect(
        canvas, (float)panel_x, (float)panel_y,
        (float)panel_width, (float)panel_height,
        UINT32_C(0x06111e), 0.96f);
    sr_fill_rect(
        canvas, (float)panel_x, (float)panel_y,
        (float)panel_width, (float)(3 * scale),
        UINT32_C(0xe77c29), 1.0f);
    sr_text_shadow(
        canvas, (float)(panel_x + 16 * scale),
        (float)(panel_y + 15 * scale),
        "FIELD MANUAL", UINT32_C(0xffd37a), 1.0f, scale);
    for (index = 0u;
         index < sizeof lines / sizeof lines[0]; ++index)
        sr_text_shadow(
            canvas, (float)(panel_x + 16 * scale),
            (float)(panel_y + (42 + (int)index * 19) * scale),
            lines[index], UINT32_C(0xf4ead5), 1.0f, scale);
    (void)snprintf(
        objective, sizeof objective, "CURRENT OBJECTIVE: %s",
        lok_game_objective(game));
    sr_text_shadow(
        canvas, (float)(panel_x + 16 * scale),
        (float)(panel_y + panel_height - 28 * scale),
        objective, UINT32_C(0x69eaff), 1.0f, scale);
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

/*
 * Wrap `story` onto up to three lines of `maximum_chars`.  `third` may be
 * NULL for callers that only have room for two.
 *
 * The two-line form silently dropped whatever did not fit, and how much fits
 * depends on the window: the widest line of dialogue in the game is 114
 * characters, which needs both lines of a 1280-wide panel and overflows a
 * narrower one, so the tail of a sentence simply vanished.
 */

/*
 * Panel text guard.
 *
 * The pixel check in --layout-test only sees text that leaves the screen. The
 * worse bug was text crossing a panel's own edge while staying on screen -
 * the minigame briefing did that at 1280x800, the size everything was laid
 * out for. A panel declares the span its text may occupy, and every draw
 * through lok_panel_text is measured against it, so the invariant is checked
 * where it is stated rather than guessed at from the framebuffer.
 */
static int lok_panel_guard_left;
static int lok_panel_guard_right;
static int lok_panel_guard_violations;
static char lok_panel_guard_worst[96];
static int lok_panel_guard_worst_overrun;

void lok_layout_guard_reset(void)
{
    lok_panel_guard_left = 0;
    lok_panel_guard_right = 0;
    lok_panel_guard_violations = 0;
    lok_panel_guard_worst[0] = '\0';
    lok_panel_guard_worst_overrun = 0;
}

int lok_layout_guard_violations(const char **worst, int *overrun)
{
    if (worst != NULL) {
        *worst = lok_panel_guard_worst[0] != '\0' ?
                 lok_panel_guard_worst : "";
    }
    if (overrun != NULL) {
        *overrun = lok_panel_guard_worst_overrun;
    }
    return lok_panel_guard_violations;
}

static void lok_panel_guard_note_dropped(const char *text, size_t dropped)
{
    if (dropped == 0u) {
        return;
    }
    lok_panel_guard_violations += 1;
    if ((int)dropped > lok_panel_guard_worst_overrun) {
        lok_panel_guard_worst_overrun = (int)dropped;
        (void)snprintf(lok_panel_guard_worst,
                       sizeof lok_panel_guard_worst,
                       "drops %zu characters from \"%.44s\"",
                       dropped, text != NULL ? text : "");
    }
}

static void lok_panel_guard_begin(int left, int right)
{
    lok_panel_guard_left = left;
    lok_panel_guard_right = right;
}

static void lok_panel_guard_end(void)
{
    lok_panel_guard_left = 0;
    lok_panel_guard_right = 0;
}

static void lok_panel_text(sr_canvas *canvas, float x, float y,
                           const char *text, uint32_t colour, float alpha,
                           int scale)
{
    if (lok_panel_guard_right > lok_panel_guard_left && text != NULL) {
        int end = (int)x + sr_text_width(text, scale);
        int overrun = end - lok_panel_guard_right;
        if (overrun > 0) {
            lok_panel_guard_violations += 1;
            if (overrun > lok_panel_guard_worst_overrun) {
                lok_panel_guard_worst_overrun = overrun;
                (void)snprintf(lok_panel_guard_worst,
                               sizeof lok_panel_guard_worst,
                               "overruns by %d pixels on \"%.44s\"",
                               overrun, text);
            }
        }
    }
    sr_text_shadow(canvas, x, y, text, colour, alpha, scale);
}

static size_t lok_cinematic_story_lines(const char *story, int maximum_chars,
                                        char *first, size_t first_size,
                                        char *second, size_t second_size,
                                        char *third, size_t third_size)
{
    const char *remainder = story;
    char *outputs[3];
    size_t sizes[3];
    size_t maximum;
    int index;
    int count = third != NULL ? 3 : 2;

    outputs[0] = first;  sizes[0] = first_size;
    outputs[1] = second; sizes[1] = second_size;
    outputs[2] = third;  sizes[2] = third_size;
    first[0] = '\0';
    second[0] = '\0';
    if (third != NULL) {
        third[0] = '\0';
    }
    if (maximum_chars < 8) {
        maximum_chars = 8;
    }
    maximum = (size_t)maximum_chars;

    for (index = 0; index < count && remainder[0] != '\0'; ++index) {
        size_t length = strlen(remainder);
        size_t split;
        if (length <= maximum) {
            (void)snprintf(outputs[index], sizes[index], "%s", remainder);
            remainder += length;
            break;
        }
        split = maximum;
        while (split > 0u && remainder[split] != ' ') {
            split -= 1u;
        }
        if (split == 0u) {
            split = maximum;
        }
        (void)snprintf(outputs[index], sizes[index], "%.*s", (int)split,
                       remainder);
        remainder += split;
        while (remainder[0] == ' ') {
            remainder += 1;
        }
    }
    if (first[0] != '\0') {
        first[0] = (char)toupper((unsigned char)first[0]);
    }
    /*
     * Whatever is still unplaced is text the player will never see. Overflow
     * is visible and the panel guard measures it; dropped text is silent, so
     * the caller is told rather than left to assume it all fitted.
     */
    return strlen(remainder);
}

static void lok_draw_interaction_overlay(
    lok_renderer *renderer, const lok_game *game)
{
    sr_canvas *canvas;
    ki_td_view screen_view;
    int scale;
    int margin;
    if (!game->dialogue_active && !game->shop_active &&
        !game->inventory_active && !game->transit_active)
        return;
    canvas = ki_td_soft_canvas(&renderer->backend);
    if (canvas == NULL) return;
    scale = lok_screen_text_scale(renderer);
    margin = 12 * scale;
    screen_view = (ki_td_view){
        renderer->width, renderer->height, 1.0f, 0, 0, 0, 0
    };
    if (game->transit_active) {
        static const char transit_controls[] =
            "UP/DOWN CHOOSE   ENTER TRAVEL   ESC CLOSE";
        int panel_width = renderer->width * 3 / 5;
        int panel_height = 270 * scale;
        int panel_x;
        int panel_y;
        int index;
        /*
         * Same trap as the shop: three fifths is a ratio and the text is a
         * fixed size, so the longest stop - HEARTHMARKET PARALLAX, with its
         * marker and [UNVISITED] - needs 576 pixels while three fifths of a
         * 1000-pixel window affords 528.  Size to the content instead.
         */
        {
            int widest = sr_text_width(transit_controls, scale);
            int stop;
            for (stop = 0; stop < LOK_TRANSIT_STOP_COUNT; ++stop) {
                char probe[96];
                int measured;
                (void)snprintf(
                    probe, sizeof probe, "> %s  [UNVISITED]",
                    lok_game_transit_stop_name((size_t)stop));
                measured = sr_text_width(probe, scale);
                if (measured > widest) widest = measured;
            }
            if (widest + 36 * scale > panel_width)
                panel_width = widest + 36 * scale;
            if (panel_width > renderer->width - 2 * margin)
                panel_width = renderer->width - 2 * margin;
        }
        panel_x = (renderer->width - panel_width) / 2;
        panel_y = (renderer->height - panel_height) / 2;
        sr_fill_rect(
            canvas, (float)panel_x, (float)panel_y,
            (float)panel_width, (float)panel_height,
            UINT32_C(0x06111e), 0.96f);
        sr_fill_rect(
            canvas, (float)panel_x, (float)panel_y,
            (float)panel_width, (float)(3 * scale),
            UINT32_C(0x9f8cff), 1.0f);
        sr_text_shadow(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 17 * scale),
            "BEACON TRANSIT", UINT32_C(0xffd37a), 1.0f, scale);
        for (index = 0;
             index <= LOK_TRANSIT_STOP_COUNT; ++index) {
            char line[96];
            bool selected = game->transit_selection == index;
            bool available;
            if (index == 0) {
                uint64_t needed =
                    LOK_WORLD_FLAG_PHASE_DIAL |
                    LOK_WORLD_FLAG_ECHO_STABILIZER;
                available =
                    (game->world_flags & needed) == needed;
                (void)snprintf(
                    line, sizeof line, "%c SHIFT LAYER  %s",
                    selected ? '>' : ' ',
                    available ? "[READY]" : "[LOCKED]");
            } else {
                size_t target = lok_game_transit_stop_room(
                    (size_t)(index - 1));
                available =
                    target < lok_world_room_count &&
                    lok_game_room_visited(game, target);
                (void)snprintf(
                    line, sizeof line, "%c %s  %s",
                    selected ? '>' : ' ',
                    lok_game_transit_stop_name(
                        (size_t)(index - 1)),
                    target == game->current_room ? "[HERE]" :
                    available ? "[OPEN]" : "[UNVISITED]");
            }
            sr_text_shadow(
                canvas, (float)(panel_x + 18 * scale),
                (float)(panel_y + (49 + index * 25) * scale),
                line, selected ? UINT32_C(0xffd37a) :
                available ? UINT32_C(0xf4ead5) :
                            UINT32_C(0x66727b),
                1.0f, scale);
        }
        sr_text_shadow(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + panel_height - 25 * scale),
            transit_controls, UINT32_C(0x9bcbd1), 1.0f, scale);
        return;
    }
    if (game->inventory_active) {
        static const lok_world_pickup_kind tool_items[LOK_TOOL_COUNT] = {
            LOK_PICKUP_ECHO_SCANNER,
            LOK_PICKUP_CINDER_CHARGES,
            LOK_PICKUP_FORGE_PAWS,
            LOK_PICKUP_MAGLINE,
            LOK_PICKUP_HEARTH_PRISM,
            LOK_PICKUP_ARCSTEP_SOLES,
        };
        int panel_width = renderer->width * 7 / 10;
        int panel_height = renderer->height * 4 / 5;
        int panel_x;
        int panel_y;
        int logical_panel_width;
        int tool_card_width;
        int canister_card_width;
        /*
         * The card widths come from the panel width, and the panel width was
         * a ratio while the text inside it is a fixed size.  At 1000 across,
         * a tool card is 153 units with its label starting 43 in, leaving 212
         * pixels for CINDER CHARGES, which needs 256.  Work back from the
         * longest label instead: two tool columns plus their gutters.
         */
        {
            int widest = 0;
            int tool;
            for (tool = 0; tool < (int)LOK_TOOL_COUNT; ++tool) {
                char probe[48];
                int measured;
                (void)snprintf(probe, sizeof probe, "> %s",
                               lok_game_tool_name((lok_tool)tool));
                measured = sr_text_width(probe, scale);
                if (measured > widest) widest = measured;
            }
            if (widest > 0) {
                int needed_card = widest / scale + 47;
                int needed_panel = (needed_card * 2 + 44) * scale;
                if (needed_panel > panel_width) panel_width = needed_panel;
            }
            if (panel_width > renderer->width - 24 * scale)
                panel_width = renderer->width - 24 * scale;
        }
        panel_x = (renderer->width - panel_width) / 2;
        panel_y = (renderer->height - panel_height) / 2;
        logical_panel_width = panel_width / scale;
        tool_card_width = (logical_panel_width - 44) / 2;
        canister_card_width = (logical_panel_width - 40) / 3;
        int index;
        char progress[128];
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
            (float)(panel_y + 16 * scale),
            "FIELD KIT", UINT32_C(0xffd37a), 1.0f, scale);
        sr_text_shadow(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 32 * scale),
            "TOOLS", UINT32_C(0x9bcbd1), 1.0f, scale);
        for (index = 0; index < (int)LOK_TOOL_COUNT; ++index) {
            bool unlocked =
                lok_game_tool_unlocked(game, (lok_tool)index);
            bool selected = game->inventory_cursor == index;
            int column = index % 2;
            int row = index / 2;
            int card_x =
                panel_x +
                (16 + column * (tool_card_width + 12)) * scale;
            /* Clear of the TOOLS heading, which the old 42 overran. */
            int card_y = panel_y + (48 + row * 46) * scale;
            char name[48];
            const char *status =
                !unlocked ? "LOCKED" :
                game->selected_tool == (lok_tool)index ?
                "EQUIPPED" : "READY";
            (void)snprintf(
                name, sizeof name, "%c %s",
                selected ? '>' : ' ',
                lok_game_tool_name((lok_tool)index));
            sr_fill_rect(
                canvas, (float)card_x, (float)card_y,
                (float)(tool_card_width * scale),
                (float)(40 * scale),
                selected ? UINT32_C(0x243342) :
                           UINT32_C(0x101c25),
                selected ? 0.98f : 0.90f);
            if (selected)
                sr_fill_rect(
                    canvas, (float)card_x, (float)card_y,
                    (float)(3 * scale), (float)(40 * scale),
                    UINT32_C(0xe77c29), 1.0f);
            lok_draw_cell_resized(
                renderer, &screen_view, &renderer->assets->items,
                32, 32, lok_pickup_atlas_index(tool_items[index]), 8,
                (float)(card_x + 5 * scale),
                (float)(card_y + 4 * scale),
                32 * scale, 32 * scale,
                unlocked ? 1.0f : 0.25f);
            sr_text_shadow(
                canvas, (float)(card_x + 43 * scale),
                (float)(card_y + 6 * scale), name,
                unlocked ? UINT32_C(0xf4ead5) :
                           UINT32_C(0x66727b),
                1.0f, scale);
            sr_text_shadow(
                canvas, (float)(card_x + 43 * scale),
                (float)(card_y + 23 * scale), status,
                selected ? UINT32_C(0xffd37a) :
                unlocked ? UINT32_C(0x69f7b2) :
                           UINT32_C(0x66727b),
                1.0f, scale);
        }
        sr_text_shadow(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 192 * scale),
            "CANISTERS", UINT32_C(0x9bcbd1), 1.0f, scale);
        for (index = 0; index < LOK_MAX_CANISTERS; ++index) {
            bool acquired = index < (int)game->canister_slots;
            lok_canister_content content =
                acquired ?
                (lok_canister_content)game->canister_contents[index] :
                LOK_CANISTER_EMPTY;
            int cursor =
                (int)LOK_TOOL_COUNT + index;
            bool selected = game->inventory_cursor == cursor;
            int card_x =
                panel_x +
                (16 + index * (canister_card_width + 4)) * scale;
            int card_y = panel_y + 208 * scale;
            char label[32];
            const char *content_name =
                acquired ? lok_game_canister_name(content) : "NO SLOT";
            /*
             * No cursor glyph: the card already carries a selection bar, and
             * the two characters it cost pushed the longest content name -
             * CHARGE COOLANT - out of the card and under the next one's icon.
             */
            (void)snprintf(
                label, sizeof label, "CANISTER %d", index + 1);
            sr_fill_rect(
                canvas, (float)card_x, (float)card_y,
                (float)(canister_card_width * scale),
                (float)(48 * scale),
                selected ? UINT32_C(0x243342) :
                           UINT32_C(0x101c25),
                selected ? 0.98f : 0.90f);
            if (selected)
                sr_fill_rect(
                    canvas, (float)card_x, (float)card_y,
                    (float)(3 * scale), (float)(48 * scale),
                    UINT32_C(0xe77c29), 1.0f);
            lok_draw_cell_resized(
                renderer, &screen_view, &renderer->assets->items,
                32, 32, lok_canister_atlas_index(content), 8,
                (float)(card_x + 5 * scale),
                (float)(card_y + 4 * scale),
                26 * scale, 26 * scale,
                acquired ? 1.0f : 0.25f);
            sr_text_shadow(
                canvas, (float)(card_x + 36 * scale),
                (float)(card_y + 8 * scale), label,
                acquired ? UINT32_C(0xf4ead5) :
                           UINT32_C(0x66727b),
                1.0f, scale);
            sr_text_shadow(
                canvas, (float)(card_x + 6 * scale),
                (float)(card_y + 31 * scale), content_name,
                selected ? UINT32_C(0xffd37a) :
                acquired ? UINT32_C(0x69f7b2) :
                           UINT32_C(0x66727b),
                1.0f, scale);
        }
        (void)snprintf(
            progress, sizeof progress,
            "SIGILS %d/3   CORES %d/2   SCHEMATICS %02x",
            ((game->world_flags & LOK_WORLD_FLAG_LEAF_SIGIL) != 0u) +
            ((game->world_flags & LOK_WORLD_FLAG_WAVE_SIGIL) != 0u) +
            ((game->world_flags & LOK_WORLD_FLAG_PEAK_SIGIL) != 0u),
            ((game->world_flags & LOK_WORLD_FLAG_RAIL_CORE) != 0u) +
            ((game->world_flags & LOK_WORLD_FLAG_CROWN_CORE) != 0u),
            (unsigned int)game->site_schematics);
        sr_text_shadow(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 270 * scale),
            progress, UINT32_C(0x9bcbd1), 1.0f, scale);
        sr_text_shadow(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + panel_height - 24 * scale),
            "UP/DOWN CHOOSE   ENTER EQUIP/USE   I CLOSE",
            UINT32_C(0xf4ead5), 1.0f, scale);
        return;
    } else if (game->dialogue_active) {
        char first[192];
        char second[192];
        char third[192];
        int panel_height;
        int panel_y;
        int text_x = margin + 108 * scale;
        int maximum_chars =
            (renderer->width - text_x - margin) /
            (SR_FONT_W * scale);
        lok_panel_guard_note_dropped(
            game->dialogue_text,
            lok_cinematic_story_lines(
                game->dialogue_text, maximum_chars,
                first, sizeof first, second, sizeof second,
                third, sizeof third));
        /* A narrow window needs the third line; a wide one never fills it. */
        panel_height = (third[0] != '\0' ? 148 : 126) * scale;
        panel_y = renderer->height - panel_height;
        lok_panel_guard_begin(text_x, renderer->width - margin);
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
        lok_panel_text(
            canvas, (float)text_x,
            (float)(panel_y + 16 * scale),
            game->dialogue_speaker,
            UINT32_C(0xffa64d), 1.0f, scale);
        lok_panel_text(
            canvas, (float)text_x,
            (float)(panel_y + 42 * scale),
            first, UINT32_C(0xf4ead5), 1.0f, scale);
        if (second[0] != '\0')
            lok_panel_text(
                canvas, (float)text_x,
                (float)(panel_y + 64 * scale),
                second, UINT32_C(0xf4ead5), 1.0f, scale);
        if (third[0] != '\0')
            lok_panel_text(
                canvas, (float)text_x,
                (float)(panel_y + 86 * scale),
                third, UINT32_C(0xf4ead5), 1.0f, scale);
        sr_text(
            canvas, (float)text_x,
            (float)(panel_y + (third[0] != '\0' ? 120 : 98) * scale),
            "ENTER / ESC  CLOSE",
            UINT32_C(0xa8c9d2), 1.0f, scale);
        lok_panel_guard_end();
    } else {
        static const char shop_controls[] =
            "UP / DOWN  SELECT   ENTER  BUY   ESC  LEAVE";
        int panel_width;
        int panel_height = 230 * scale;
        int panel_x;
        int panel_y;
        int widest;
        bool empty_canister = false;
        size_t canister_index;
        char canister[96];
        char charge[96];
        char wallet[48];
        for (canister_index = 0u;
             canister_index < game->canister_slots;
             ++canister_index)
            if (game->canister_contents[canister_index] ==
                (uint8_t)LOK_CANISTER_EMPTY)
                empty_canister = true;
        if (game->canister_slots < LOK_MAX_CANISTERS) {
            (void)snprintf(
                canister, sizeof canister,
                "%c FIELD CANISTER %u/3  %d SPARKS",
                game->shop_selection == 0 ? '>' : ' ',
                (unsigned int)game->canister_slots,
                10 + (int)game->canister_slots * 4);
        } else {
            (void)snprintf(
                canister, sizeof canister,
                "%c CANISTER REFILL  %s",
                game->shop_selection == 0 ? '>' : ' ',
                empty_canister ? "4 SPARKS" : "ALL FULL");
        }
        (void)snprintf(
            charge, sizeof charge, "%c CHARGE CELL +3  4 SPARKS",
            game->shop_selection == 1 ? '>' : ' ');
        (void)snprintf(
            wallet, sizeof wallet, "WALLET: %d SPARKS", game->sparks);
        /*
         * Three fifths of the screen is not a width, it is a ratio, and the
         * text inside does not shrink with it: the controls line needs 688
         * pixels at text scale 2, which three fifths only affords from about
         * 1267 pixels across.  Every window narrower than that - and the
         * scale-2 threshold starts at 1000 - ran the line out of the panel.
         * Take whichever is wider, the ratio or the content.
         */
        widest = sr_text_width(shop_controls, scale);
        if (sr_text_width(canister, scale) > widest)
            widest = sr_text_width(canister, scale);
        if (sr_text_width(charge, scale) > widest)
            widest = sr_text_width(charge, scale);
        if (sr_text_width(game->shop_message, scale) > widest)
            widest = sr_text_width(game->shop_message, scale);
        panel_width = renderer->width * 3 / 5;
        if (widest + 36 * scale > panel_width)
            panel_width = widest + 36 * scale;
        if (panel_width > renderer->width - 2 * margin)
            panel_width = renderer->width - 2 * margin;
        panel_x = (renderer->width - panel_width) / 2;
        panel_y = (renderer->height - panel_height) / 2;
        if (panel_height > renderer->height - margin * 2) {
            panel_height = renderer->height - margin * 2;
            panel_y = margin;
        }
        lok_panel_guard_begin(panel_x + 18 * scale,
                              panel_x + panel_width - 18 * scale);
        sr_fill_rect(
            canvas, (float)panel_x, (float)panel_y,
            (float)panel_width, (float)panel_height,
            UINT32_C(0x071017), 0.96f);
        sr_fill_rect(
            canvas, (float)panel_x, (float)panel_y,
            (float)panel_width, (float)(3 * scale),
            UINT32_C(0xe77c29), 1.0f);
        lok_panel_text(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 17 * scale), "PURL'S PRACTICALS",
            UINT32_C(0xffd37a), 1.0f, scale);
        lok_panel_text(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 47 * scale), canister,
            UINT32_C(0xf4ead5), 1.0f, scale);
        lok_panel_text(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 75 * scale), charge,
            UINT32_C(0xf4ead5), 1.0f, scale);
        lok_panel_text(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 108 * scale), wallet,
            UINT32_C(0x69f7b2), 1.0f, scale);
        lok_panel_text(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 139 * scale), game->shop_message,
            UINT32_C(0xa8c9d2), 1.0f, scale);
        sr_text(
            canvas, (float)(panel_x + 18 * scale),
            (float)(panel_y + 199 * scale),
            shop_controls, UINT32_C(0xa8c9d2), 1.0f, scale);
        lok_panel_guard_end();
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
    (void)lok_cinematic_story_lines(scene->story_beat, maximum_chars,
                                    first_line, sizeof first_line,
                                    second_line, sizeof second_line,
                                    NULL, 0u);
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

/* True when a uint32_t occupies memory low byte first. */
static bool lok_host_is_little_endian(void)
{
    static const uint8_t little[4] = {1u, 0u, 0u, 0u};
    uint32_t probe = UINT32_C(1);
    uint8_t bytes[4];

    (void)memcpy(bytes, &probe, sizeof bytes);
    return memcmp(bytes, little, sizeof bytes) == 0;
}

/*
 * Pack the canvas into the presentation buffer.
 *
 * sr_pack_rgba() emits four separate byte stores per pixel.  At 1280x800 that
 * is four million of them per frame, and once the blit paths stopped
 * dominating it became the single largest cost in a frame.  A canvas pixel is
 * 0xAARRGGBB and the wanted byte order is R,G,B,A, so on a little-endian host
 * the conversion is one word whose red and blue lanes are exchanged: the same
 * bytes land in the same places, one store instead of four.  The buffer is
 * the backend's own packing buffer, so nothing about the returned pointer or
 * its lifetime changes.
 *
 * Anything that does not line up - a host that is not little-endian, a
 * backend without a canvas or a big enough buffer - defers to the engine.
 */
const uint8_t *lok_renderer_pixels(lok_renderer *renderer)
{
    const sr_canvas *canvas;
    const uint32_t *source;
    uint8_t *packed;
    size_t pixels;
    size_t index;

    if (renderer == NULL) {
        return NULL;
    }
    canvas = ki_td_soft_canvas_const(&renderer->backend);
    packed = renderer->backend.rgba;
    if (canvas == NULL || canvas->px == NULL || packed == NULL ||
        canvas->w <= 0 || canvas->h <= 0 || !lok_host_is_little_endian()) {
        return ki_td_soft_pack_rgba(&renderer->backend);
    }
    pixels = (size_t)canvas->w * (size_t)canvas->h;
    if (pixels > SIZE_MAX / 4u ||
        renderer->backend.rgba_size < pixels * 4u) {
        return ki_td_soft_pack_rgba(&renderer->backend);
    }
    source = canvas->px;
    for (index = 0u; index < pixels; ++index) {
        uint32_t pixel = source[index];
        uint32_t swapped = (pixel & UINT32_C(0xff00ff00)) |
                           ((pixel >> 16) & UINT32_C(0x000000ff)) |
                           ((pixel & UINT32_C(0x000000ff)) << 16);

        (void)memcpy(packed + index * 4u, &swapped, sizeof swapped);
    }
    return packed;
}

size_t lok_renderer_pixel_count(const lok_renderer *renderer)
{
    if (renderer == NULL || renderer->width <= 0 || renderer->height <= 0) {
        return 0u;
    }
    return (size_t)renderer->width * (size_t)renderer->height;
}

/*
 * Hash the visible image only.  The packed buffer carries an alpha byte per
 * pixel that the world passes never fully write, so folding it in made the
 * hash drift between builds while the rendered RGB stayed byte-identical -
 * which defeated the point of having a determinism signal at all.
 */
uint64_t lok_renderer_hash(lok_renderer *renderer)
{
    const uint8_t *pixels = lok_renderer_pixels(renderer);
    size_t pixel_count = lok_renderer_pixel_count(renderer);
    uint64_t hash = UINT64_C(1469598103934665603);
    size_t index;

    if (pixels == NULL) {
        return 0u;
    }
    for (index = 0u; index < pixel_count; ++index) {
        size_t channel;
        for (channel = 0u; channel < 3u; ++channel) {
            hash ^= pixels[index * 4u + channel];
            hash *= UINT64_C(1099511628211);
        }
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
