#ifndef LEGEND_OF_KILIX_ASSETS_H
#define LEGEND_OF_KILIX_ASSETS_H

#include "kilix_top_down.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct lok_rgba_asset {
    uint8_t *pixels;
    int width;
    int height;
    size_t stride;
} lok_rgba_asset;

typedef struct lok_runtime_assets {
    lok_rgba_asset player;
    lok_rgba_asset hearthside_tiles;
    lok_rgba_asset world_props;
    lok_rgba_asset npcs;
    lok_rgba_asset enemies;
    lok_rgba_asset items;
    lok_rgba_asset vfx;
    char root[4096];
    bool ready;
} lok_runtime_assets;

bool lok_runtime_assets_load(lok_runtime_assets *assets, char *error,
                             size_t error_size);
void lok_runtime_assets_destroy(lok_runtime_assets *assets);
ki_td_rgba8 lok_rgba_asset_image(const lok_rgba_asset *asset);
ki_td_rgba8 lok_rgba_asset_cell(const lok_rgba_asset *asset, int cell_width,
                                int cell_height, int column, int row);

#endif
