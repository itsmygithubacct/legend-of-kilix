#ifndef LEGEND_OF_KILIX_RENDER_INTERNAL_H
#define LEGEND_OF_KILIX_RENDER_INTERNAL_H

/*
 * Drawing helpers shared between render.c (the room, the classic overlays)
 * and render_ui.c (HUD, menus, effects). Not part of the game's API.
 */

#include "legend_of_kilix.h"
#include "assets.h"

#define LOK_HUD_LOGICAL_HEIGHT 48.0f

void lok_draw_cinematic_plate(lok_renderer *renderer,
                              const kilix_asset_image *plate, float alpha);
void lok_panel_guard_begin(int left, int right);
void lok_panel_guard_end(void);
void lok_panel_text(sr_canvas *canvas, float x, float y, const char *text,
                    uint32_t colour, float alpha, int scale);
ki_td_rgba8 lok_atlas_cell(const lok_rgba_asset *asset, int cell_width,
                           int cell_height, int index, int columns);
void lok_draw_image(lok_renderer *renderer, const ki_td_view *view, float x,
                    float y, const ki_td_rgba8 *image, float alpha);
void lok_draw_cell(lok_renderer *renderer, const ki_td_view *view,
                   const lok_rgba_asset *asset, int cell_width,
                   int cell_height, int index, int columns, float x, float y,
                   float alpha);
void lok_draw_cell_resized(lok_renderer *renderer, const ki_td_view *view,
                           const lok_rgba_asset *asset, int cell_width,
                           int cell_height, int index, int columns, float x,
                           float y, int destination_width,
                           int destination_height, float alpha);
void lok_fill_opaque_rect_px(lok_renderer *renderer, int x, int y, int width,
                             int height, uint32_t rgb);
int lok_screen_text_scale(const lok_renderer *renderer);
ki_td_view lok_hud_view(const lok_renderer *renderer);

/* render_ui.c */
void lok_ui_draw_hud(lok_renderer *renderer, const lok_game *game);
void lok_ui_draw_world_fx(lok_renderer *renderer, const lok_game *game);
void lok_ui_draw_screen_fx(lok_renderer *renderer, const lok_game *game);
void lok_ui_enemy_flash(lok_renderer *renderer, const lok_game *game,
                        int enemy_index, const ki_td_rgba8 *image, float x,
                        float y);
void lok_ui_apply_transition(lok_renderer *renderer);
void lok_ui_capture_transition(lok_renderer *renderer);
/* Draws one 32x32 cell of the menu icon strip at screen pixels. */
void lok_ui_draw_menu_icon(lok_renderer *renderer, int icon, int x, int y,
                           int size, float alpha);

#endif
