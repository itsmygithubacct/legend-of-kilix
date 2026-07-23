#include "assets.h"

#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LOK_RGBA_HEADER_SIZE 16u
#define LOK_RUNTIME_GRAPHICS_DEFAULT "assets/graphics/runtime"
#define LOK_RUNTIME_GRAPHICS_ENV "LOK_GRAPHICS_RUNTIME_DIR"

static const uint8_t lok_rgba_magic[8] = {
    (uint8_t)'L', (uint8_t)'O', (uint8_t)'K', (uint8_t)'R',
    (uint8_t)'G', (uint8_t)'B', (uint8_t)'A', (uint8_t)'1'
};

static void lok_asset_error(char *error, size_t error_size,
                            const char *format, ...)
{
    va_list arguments;

    if (error == NULL || error_size == 0u) {
        return;
    }
    va_start(arguments, format);
    (void)vsnprintf(error, error_size, format, arguments);
    va_end(arguments);
}

static uint32_t lok_read_u32_le(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] |
           ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) |
           ((uint32_t)bytes[3] << 24);
}

static void lok_rgba_asset_destroy(lok_rgba_asset *asset)
{
    if (asset == NULL) {
        return;
    }
    free(asset->pixels);
    (void)memset(asset, 0, sizeof *asset);
}

static bool lok_rgba_asset_load(lok_rgba_asset *asset, const char *root,
                                const char *name, int expected_width,
                                int expected_height, char *error,
                                size_t error_size)
{
    uint8_t header[LOK_RGBA_HEADER_SIZE];
    char path[4096];
    FILE *file;
    uint32_t encoded_width;
    uint32_t encoded_height;
    size_t stride;
    size_t byte_count;
    uint8_t *pixels;
    int written;
    int trailing;
    int stream_error;
    int close_error;

    written = snprintf(path, sizeof path, "%s/%s.lokrgba", root, name);
    if (written < 0 || (size_t)written >= sizeof path) {
        lok_asset_error(error, error_size,
                        "runtime graphics path is too long: %s/%s", root,
                        name);
        return false;
    }
    file = fopen(path, "rb");
    if (file == NULL) {
        lok_asset_error(error, error_size, "cannot open runtime graphic: %s",
                        path);
        return false;
    }
    if (fread(header, 1u, sizeof header, file) != sizeof header ||
        memcmp(header, lok_rgba_magic, sizeof lok_rgba_magic) != 0) {
        lok_asset_error(error, error_size,
                        "invalid LOKRGBA1 header: %s", path);
        (void)fclose(file);
        return false;
    }

    encoded_width = lok_read_u32_le(header + 8u);
    encoded_height = lok_read_u32_le(header + 12u);
    if (encoded_width == 0u || encoded_height == 0u ||
        encoded_width > (uint32_t)INT_MAX ||
        encoded_height > (uint32_t)INT_MAX ||
        (int)encoded_width != expected_width ||
        (int)encoded_height != expected_height) {
        lok_asset_error(error, error_size,
                        "unexpected runtime graphic dimensions: %s", path);
        (void)fclose(file);
        return false;
    }
    stride = (size_t)expected_width * 4u;
    if ((size_t)encoded_height > SIZE_MAX / stride) {
        lok_asset_error(error, error_size,
                        "runtime graphic is too large: %s", path);
        (void)fclose(file);
        return false;
    }
    byte_count = stride * (size_t)encoded_height;
    pixels = malloc(byte_count);
    if (pixels == NULL) {
        lok_asset_error(error, error_size,
                        "cannot allocate runtime graphic: %s", path);
        (void)fclose(file);
        return false;
    }
    if (fread(pixels, 1u, byte_count, file) != byte_count) {
        lok_asset_error(error, error_size,
                        "truncated runtime graphic: %s", path);
        free(pixels);
        (void)fclose(file);
        return false;
    }
    trailing = fgetc(file);
    stream_error = ferror(file);
    close_error = fclose(file);
    if (trailing != EOF || stream_error != 0 || close_error != 0) {
        lok_asset_error(error, error_size,
                        "runtime graphic has invalid trailing data: %s",
                        path);
        free(pixels);
        return false;
    }

    asset->pixels = pixels;
    asset->width = (int)encoded_width;
    asset->height = (int)encoded_height;
    asset->stride = stride;
    return true;
}

void lok_runtime_assets_destroy(lok_runtime_assets *assets)
{
    if (assets == NULL) {
        return;
    }
    lok_rgba_asset_destroy(&assets->player);
    lok_rgba_asset_destroy(&assets->hearthside_tiles);
    lok_rgba_asset_destroy(&assets->world_props);
    lok_rgba_asset_destroy(&assets->npcs);
    lok_rgba_asset_destroy(&assets->enemies);
    lok_rgba_asset_destroy(&assets->items);
    lok_rgba_asset_destroy(&assets->vfx);
    (void)memset(assets, 0, sizeof *assets);
}

bool lok_runtime_assets_load(lok_runtime_assets *assets, char *error,
                             size_t error_size)
{
    const char *configured_root;
    const char *root;
    int written;

    if (assets == NULL) {
        lok_asset_error(error, error_size, "runtime asset bundle is null");
        return false;
    }
    (void)memset(assets, 0, sizeof *assets);
    configured_root = getenv(LOK_RUNTIME_GRAPHICS_ENV);
    root = configured_root != NULL && configured_root[0] != '\0' ?
           configured_root : LOK_RUNTIME_GRAPHICS_DEFAULT;
    written = snprintf(assets->root, sizeof assets->root, "%s", root);
    if (written < 0 || (size_t)written >= sizeof assets->root) {
        lok_asset_error(error, error_size,
                        "runtime graphics root is too long");
        return false;
    }

    if (!lok_rgba_asset_load(&assets->player, root, "player", 1024, 512,
                             error, error_size) ||
        !lok_rgba_asset_load(&assets->hearthside_tiles, root,
                             "hearthside-overworld", 256, 256,
                             error, error_size) ||
        !lok_rgba_asset_load(&assets->world_props, root, "world-props",
                             384, 384, error, error_size) ||
        !lok_rgba_asset_load(&assets->npcs, root, "npcs", 256, 256,
                             error, error_size) ||
        !lok_rgba_asset_load(&assets->enemies, root, "enemies", 384, 256,
                             error, error_size) ||
        !lok_rgba_asset_load(&assets->items, root, "items", 256, 192,
                             error, error_size) ||
        !lok_rgba_asset_load(&assets->vfx, root, "vfx", 512, 384,
                             error, error_size)) {
        lok_runtime_assets_destroy(assets);
        return false;
    }
    assets->ready = true;
    if (error != NULL && error_size > 0u) {
        error[0] = '\0';
    }
    return true;
}

ki_td_rgba8 lok_rgba_asset_image(const lok_rgba_asset *asset)
{
    ki_td_rgba8 image = {0};

    if (asset == NULL || asset->pixels == NULL) {
        return image;
    }
    image = ki_td_rgba8_make(asset->pixels, asset->width, asset->height);
    image.stride = asset->stride;
    return image;
}

ki_td_rgba8 lok_rgba_asset_cell(const lok_rgba_asset *asset, int cell_width,
                                int cell_height, int column, int row)
{
    ki_td_rgba8 image = {0};
    size_t offset;

    if (asset == NULL || asset->pixels == NULL || cell_width <= 0 ||
        cell_height <= 0 || column < 0 || row < 0 ||
        column >= asset->width / cell_width ||
        row >= asset->height / cell_height) {
        return image;
    }
    offset = (size_t)row * (size_t)cell_height * asset->stride +
             (size_t)column * (size_t)cell_width * 4u;
    image = ki_td_rgba8_make(asset->pixels + offset, cell_width, cell_height);
    image.stride = asset->stride;
    return image;
}
