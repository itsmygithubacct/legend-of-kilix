#include "assets.h"

#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef LEGEND_OF_KILIX_DATA_DIR
#define LEGEND_OF_KILIX_DATA_DIR "/usr/local/share/legend-of-kilix"
#endif

#define LOK_ASSET_ROOT_ENV "LOK_ASSET_ROOT"
#define LOK_ASSET_MANIFEST "assets/graphics/manifest.json"
#define LOK_ASSET_MANIFEST_LIMIT (2u * 1024u * 1024u)
#define LOK_ASSET_CACHE_LIMIT (32u * 1024u * 1024u)
#define LOK_PLAYER_CELL 64
#define LOK_DIRECTION_COUNT 4
#define LOK_BITMAP_COUNT 7u

typedef struct lok_sprite_metrics {
    int left;
    int right;
    int top;
    int bottom;
    double spine_x;
} lok_sprite_metrics;

typedef struct lok_asset_spec {
    const char *id;
    uint32_t width;
    uint32_t height;
    uint32_t columns;
    uint32_t rows;
} lok_asset_spec;

static const lok_asset_spec LOK_ASSET_SPECS[] = {
    {"player", 1024u, 512u, 16u, 8u},
    {"hearthside-overworld", 1024u, 576u, 32u, 18u},
    {"echo-overworld", 1024u, 576u, 32u, 18u},
    {"interiors-lairs", 1024u, 576u, 32u, 18u},
    {"world-props", 384u, 384u, 6u, 6u},
    {"npcs", 256u, 256u, 4u, 4u},
    {"enemies", 384u, 256u, 6u, 4u},
    {"bosses", 576u, 384u, 3u, 2u},
    {"items", 256u, 192u, 8u, 6u},
    {"vfx", 512u, 384u, 8u, 6u},
    {"portraits", 384u, 288u, 4u, 3u}
};

#if defined(__GNUC__) || defined(__clang__)
__attribute__((format(printf, 3, 4)))
#endif
static void lok_asset_error(char *error, size_t error_size,
                            const char *format, ...)
{
    va_list arguments;
    if (!error || error_size == 0u) return;
    va_start(arguments, format);
    (void)vsnprintf(error, error_size, format, arguments);
    va_end(arguments);
}

static bool lok_asset_load(lok_runtime_assets *assets,
                           const kilix_asset_locator *locator,
                           const kilix_asset_limits *limits,
                           lok_rgba_asset *asset,
                           const lok_asset_spec *specification,
                           char *error, size_t error_size)
{
    const kilix_asset_manifest_atlas *record;
    const kilix_asset_image *image = NULL;
    char path[4096];
    kilix_asset_status status;

    record = kilix_asset_manifest_find_atlas(&assets->manifest,
                                             specification->id);
    if (!record || record->width != specification->width ||
        record->height != specification->height ||
        record->columns != specification->columns ||
        record->rows != specification->rows) {
        lok_asset_error(error, error_size,
                        "manifest atlas is absent or incompatible: %s",
                        specification->id);
        return false;
    }
    status = kilix_asset_resolve(locator, record->path, path, sizeof path);
    if (status == KILIX_ASSET_OK)
        status = kilix_asset_cache_load_png(&assets->cache, path, limits,
                                            &image);
    if (status != KILIX_ASSET_OK || !image ||
        image->width != specification->width ||
        image->height != specification->height ||
        !kilix_asset_atlas_init_grid(&asset->atlas, image,
                                     specification->columns,
                                     specification->rows)) {
        lok_asset_error(error, error_size, "cannot load atlas %s: %s",
                        specification->id,
                        kilix_asset_status_string(status));
        return false;
    }
    asset->image = image;
    return true;
}

static bool lok_bitmap_load(lok_runtime_assets *assets,
                            const kilix_asset_locator *locator,
                            const kilix_asset_limits *limits,
                            const char *relative_path,
                            uint32_t expected_width,
                            uint32_t expected_height,
                            const kilix_asset_image **destination,
                            char *error, size_t error_size)
{
    const kilix_asset_image *image = NULL;
    char path[4096];
    kilix_asset_status status;
    if (destination == NULL) return false;
    status = kilix_asset_resolve(locator, relative_path,
                                 path, sizeof path);
    if (status == KILIX_ASSET_OK)
        status = kilix_asset_cache_load_png(
            &assets->cache, path, limits, &image);
    if (status != KILIX_ASSET_OK || image == NULL ||
        image->width != expected_width ||
        image->height != expected_height) {
        lok_asset_error(error, error_size, "cannot load bitmap %s: %s",
                        relative_path,
                        kilix_asset_status_string(status));
        return false;
    }
    *destination = image;
    return true;
}

static bool lok_measure_sprite(const ki_td_rgba8 *image,
                               lok_sprite_metrics *metrics)
{
    uint64_t spine_total = 0u;
    uint64_t spine_pixels = 0u;
    int y;
    if (!ki_td_rgba8_is_valid(image) || !metrics) return false;
    metrics->left = image->width;
    metrics->right = -1;
    metrics->top = image->height;
    metrics->bottom = -1;
    for (y = 0; y < image->height; ++y) {
        const uint8_t *row =
            image->pixels + (size_t)y * image->stride;
        int x;
        for (x = 0; x < image->width; ++x) {
            if (row[(size_t)x * 4u + 3u] < UINT8_C(8)) continue;
            if (x < metrics->left) metrics->left = x;
            if (x > metrics->right) metrics->right = x;
            if (y < metrics->top) metrics->top = y;
            if (y > metrics->bottom) metrics->bottom = y;
        }
    }
    if (metrics->bottom < metrics->top ||
        metrics->right < metrics->left)
        return false;
    {
        int upper_bottom =
            metrics->top + (metrics->bottom - metrics->top + 1) * 2 / 5;
        for (y = metrics->top; y <= upper_bottom; ++y) {
            const uint8_t *row =
                image->pixels + (size_t)y * image->stride;
            int x;
            for (x = metrics->left; x <= metrics->right; ++x) {
                if (row[(size_t)x * 4u + 3u] < UINT8_C(8)) continue;
                spine_total += (uint64_t)(unsigned int)x;
                ++spine_pixels;
            }
        }
    }
    metrics->spine_x = spine_pixels > 0u ?
        (double)spine_total / (double)spine_pixels :
        ((double)metrics->left + (double)metrics->right) * 0.5;
    return true;
}

/*
 * The atlas's authored walk cells all hold the same leading foot. Reflecting
 * only the lower leg corridor supplies the missing opposite stride without
 * turning Kilix's face, rifle, or tail.
 */
static bool lok_build_opposite_step_cell(uint8_t *destination,
                                         const ki_td_rgba8 *step)
{
    lok_sprite_metrics metrics;
    int center;
    int half_width;
    int left;
    int right;
    int split;
    int y;
    if (!destination || !lok_measure_sprite(step, &metrics)) return false;
    for (y = 0; y < step->height; ++y)
        (void)memcpy(
            destination + (size_t)y * (size_t)step->width * 4u,
            step->pixels + (size_t)y * step->stride,
            (size_t)step->width * 4u);
    center = (int)(metrics.spine_x + 0.5);
    half_width = (metrics.right - metrics.left + 1) * 24 / 100;
    if (half_width < 7) half_width = 7;
    left = center - half_width;
    right = center + half_width;
    if (left < 0) left = 0;
    if (right >= step->width) right = step->width - 1;
    split = metrics.bottom -
        (metrics.bottom - metrics.top + 1) * 29 / 100;
    for (y = split; y <= metrics.bottom; ++y) {
        int x;
        for (x = left; x <= right; ++x) {
            uint8_t *output =
                destination +
                ((size_t)y * (size_t)step->width + (size_t)x) * 4u;
            int source_x = center * 2 - x;
            (void)memset(output, 0, 4u);
            if (source_x < 0 || source_x >= step->width) continue;
            (void)memcpy(
                output,
                step->pixels + (size_t)y * step->stride +
                    (size_t)source_x * 4u,
                4u);
        }
    }
    return true;
}

static bool lok_build_opposite_steps(lok_runtime_assets *assets)
{
    const size_t cell_bytes =
        (size_t)LOK_PLAYER_CELL * LOK_PLAYER_CELL * 4u;
    int direction;
    assets->player_opposite_step_pixels =
        malloc(cell_bytes * LOK_DIRECTION_COUNT);
    if (!assets->player_opposite_step_pixels) return false;
    for (direction = 0; direction < LOK_DIRECTION_COUNT; ++direction) {
        uint8_t *destination =
            assets->player_opposite_step_pixels +
            (size_t)direction * cell_bytes;
        ki_td_rgba8 step = lok_rgba_asset_cell(
            &assets->player, LOK_PLAYER_CELL, LOK_PLAYER_CELL,
            4, direction * 2);
        if (!ki_td_rgba8_is_valid(&step) ||
            !lok_build_opposite_step_cell(destination, &step))
            return false;
        assets->player_opposite_steps[direction] =
            ki_td_rgba8_make(
                destination, LOK_PLAYER_CELL, LOK_PLAYER_CELL);
    }
    return true;
}

void lok_runtime_assets_destroy(lok_runtime_assets *assets)
{
    if (!assets) return;
    free(assets->player_opposite_step_pixels);
    kilix_asset_manifest_clear(&assets->manifest);
    if (assets->cache_ready) kilix_asset_cache_clear(&assets->cache);
    (void)memset(assets, 0, sizeof *assets);
}

bool lok_runtime_assets_load(lok_runtime_assets *assets, char *error,
                             size_t error_size)
{
    kilix_asset_locator locator;
    kilix_asset_limits limits;
    lok_rgba_asset *destinations[11];
    char manifest_path[4096];
    kilix_asset_status status;
    size_t index;

    if (!assets) {
        lok_asset_error(error, error_size, "runtime asset catalog is null");
        return false;
    }
    (void)memset(assets, 0, sizeof *assets);
    destinations[0] = &assets->player;
    destinations[1] = &assets->hearthside_tiles;
    destinations[2] = &assets->echo_tiles;
    destinations[3] = &assets->interiors_tiles;
    destinations[4] = &assets->world_props;
    destinations[5] = &assets->npcs;
    destinations[6] = &assets->enemies;
    destinations[7] = &assets->bosses;
    destinations[8] = &assets->items;
    destinations[9] = &assets->vfx;
    destinations[10] = &assets->portraits;
    kilix_asset_locator_init(&locator);
    locator.environment_variable = LOK_ASSET_ROOT_ENV;
    locator.source_root = ".";
    locator.installed_root = LEGEND_OF_KILIX_DATA_DIR;
    kilix_asset_limits_init(&limits);
    limits.max_file_bytes = 16u * 1024u * 1024u;
    limits.max_image_bytes = 16u * 1024u * 1024u;
    limits.max_dimension = 2048u;

    if (!kilix_asset_cache_init(
            &assets->cache,
            sizeof LOK_ASSET_SPECS / sizeof LOK_ASSET_SPECS[0] +
                LOK_BITMAP_COUNT,
            LOK_ASSET_CACHE_LIMIT)) {
        lok_asset_error(error, error_size, "cannot initialize asset cache");
        return false;
    }
    assets->cache_ready = true;
    status = kilix_asset_resolve(&locator, LOK_ASSET_MANIFEST,
                                 manifest_path, sizeof manifest_path);
    if (status == KILIX_ASSET_OK)
        status = kilix_asset_manifest_load_json(
            &assets->manifest, manifest_path, LOK_ASSET_MANIFEST_LIMIT);
    if (status != KILIX_ASSET_OK || !assets->manifest.game ||
        strcmp(assets->manifest.game, "legend-of-kilix") != 0) {
        lok_asset_error(error, error_size,
                        "cannot load Legend graphics manifest: %s",
                        kilix_asset_status_string(status));
        lok_runtime_assets_destroy(assets);
        return false;
    }
    (void)snprintf(assets->root, sizeof assets->root, "%s",
                   LOK_ASSET_MANIFEST);
    for (index = 0u;
         index < sizeof LOK_ASSET_SPECS / sizeof LOK_ASSET_SPECS[0];
         ++index) {
        if (!lok_asset_load(assets, &locator, &limits, destinations[index],
                            &LOK_ASSET_SPECS[index], error, error_size)) {
            lok_runtime_assets_destroy(assets);
            return false;
        }
    }
    if (!lok_bitmap_load(
            assets, &locator, &limits,
            "assets/graphics/backgrounds/title-screen.png",
            1280u, 800u, &assets->title_screen,
            error, error_size) ||
        !lok_bitmap_load(
            assets, &locator, &limits,
            "assets/graphics/maps/hearthside-world-map.png",
            512u, 352u, &assets->hearthside_map,
            error, error_size) ||
        !lok_bitmap_load(
            assets, &locator, &limits,
            "assets/graphics/maps/echo-world-map.png",
            512u, 352u, &assets->echo_map,
            error, error_size) ||
        !lok_bitmap_load(
            assets, &locator, &limits,
            "assets/graphics/backgrounds/minigames/ember-range.png",
            512u, 352u, &assets->minigame_backgrounds[0],
            error, error_size) ||
        !lok_bitmap_load(
            assets, &locator, &limits,
            "assets/graphics/backgrounds/minigames/circuit-weave.png",
            512u, 352u, &assets->minigame_backgrounds[1],
            error, error_size) ||
        !lok_bitmap_load(
            assets, &locator, &limits,
            "assets/graphics/backgrounds/minigames/relay-run.png",
            512u, 352u, &assets->minigame_backgrounds[2],
            error, error_size) ||
        !lok_bitmap_load(
            assets, &locator, &limits,
            "assets/graphics/ui/menu-icons.png",
            384u, 32u, &assets->menu_icons,
            error, error_size)) {
        lok_runtime_assets_destroy(assets);
        return false;
    }
    if (!lok_build_opposite_steps(assets)) {
        lok_asset_error(error, error_size,
                        "cannot build alternating player walk cells");
        lok_runtime_assets_destroy(assets);
        return false;
    }
    assets->ready = true;
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}

ki_td_rgba8 lok_rgba_asset_image(const lok_rgba_asset *asset)
{
    ki_td_rgba8 image = {0};
    if (!asset || !kilix_asset_image_is_valid(asset->image) ||
        asset->image->width > (uint32_t)INT_MAX ||
        asset->image->height > (uint32_t)INT_MAX)
        return image;
    image = ki_td_rgba8_make(asset->image->pixels,
                             (int)asset->image->width,
                             (int)asset->image->height);
    image.stride = asset->image->stride;
    return image;
}

ki_td_rgba8 lok_rgba_asset_cell(const lok_rgba_asset *asset, int cell_width,
                                int cell_height, int column, int row)
{
    kilix_asset_region region;
    ki_td_rgba8 image = {0};
    if (!asset || !asset->image || cell_width <= 0 || cell_height <= 0 ||
        column < 0 || row < 0 ||
        (uint32_t)cell_width != asset->atlas.cell_width ||
        (uint32_t)cell_height != asset->atlas.cell_height)
        return image;
    region = kilix_asset_atlas_cell(&asset->atlas, (uint32_t)column,
                                    (uint32_t)row);
    if (!kilix_asset_region_is_valid(&region) ||
        region.width > (uint32_t)INT_MAX ||
        region.height > (uint32_t)INT_MAX)
        return image;
    image = ki_td_rgba8_make(region.pixels, (int)region.width,
                             (int)region.height);
    image.stride = region.stride;
    return image;
}

bool lok_player_opposite_step(const lok_runtime_assets *assets, int direction,
                              ki_td_rgba8 *image)
{
    if (image) *image = (ki_td_rgba8){0};
    if (!assets || !image || direction < 0 ||
        direction >= LOK_DIRECTION_COUNT)
        return false;
    *image = assets->player_opposite_steps[direction];
    return ki_td_rgba8_is_valid(image);
}
