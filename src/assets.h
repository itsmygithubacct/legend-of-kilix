#ifndef LEGEND_OF_KILIX_ASSETS_H
#define LEGEND_OF_KILIX_ASSETS_H

#include "kilix_assets.h"
#include "kilix_top_down.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct lok_rgba_asset {
    const kilix_asset_image *image;
    kilix_asset_atlas atlas;
} lok_rgba_asset;

typedef struct lok_runtime_assets {
    kilix_asset_cache cache;
    kilix_asset_manifest manifest;
    lok_rgba_asset player;
    uint8_t *player_opposite_step_pixels;
    ki_td_rgba8 player_opposite_steps[4];
    lok_rgba_asset hearthside_tiles;
    lok_rgba_asset echo_tiles;
    lok_rgba_asset interiors_tiles;
    lok_rgba_asset world_props;
    lok_rgba_asset npcs;
    lok_rgba_asset enemies;
    lok_rgba_asset bosses;
    lok_rgba_asset items;
    lok_rgba_asset vfx;
    lok_rgba_asset portraits;
    const kilix_asset_image *title_screen;
    const kilix_asset_image *hearthside_map;
    const kilix_asset_image *echo_map;
    const kilix_asset_image *minigame_backgrounds[3];
    /* 12 cells of 32x32: menu, difficulty and audio icons. */
    const kilix_asset_image *menu_icons;
    char root[4096];
    bool cache_ready;
    bool ready;
} lok_runtime_assets;

bool lok_runtime_assets_load(lok_runtime_assets *assets, char *error,
                             size_t error_size);
void lok_runtime_assets_destroy(lok_runtime_assets *assets);
ki_td_rgba8 lok_rgba_asset_image(const lok_rgba_asset *asset);
ki_td_rgba8 lok_rgba_asset_cell(const lok_rgba_asset *asset, int cell_width,
                                int cell_height, int column, int row);
bool lok_player_opposite_step(const lok_runtime_assets *assets, int direction,
                              ki_td_rgba8 *image);

#endif
