#include "legend_of_kilix.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef LEGEND_OF_KILIX_DATA_DIR
#define LEGEND_OF_KILIX_DATA_DIR "/usr/local/share/legend-of-kilix"
#endif

#define LOK_CINEMATIC_INDEX "assets/graphics/cinematics/index.json"
#define LOK_CINEMATIC_INDEX_LIMIT (64u * 1024u)
#define LOK_CINEMATIC_STATE_MAGIC "LOK_CINEMATIC_STATE 1"

typedef struct lok_json_reader {
    const char *bytes;
    size_t size;
    size_t cursor;
    size_t depth;
} lok_json_reader;

#if defined(__GNUC__) || defined(__clang__)
__attribute__((format(printf, 2, 3)))
#endif
static void lok_cinematic_set_error(lok_cinematic *cinematic,
                                    const char *format, ...)
{
    va_list arguments;

    if (cinematic == NULL) {
        return;
    }
    va_start(arguments, format);
    (void)vsnprintf(cinematic->error, sizeof cinematic->error, format,
                    arguments);
    va_end(arguments);
}

static void lok_json_space(lok_json_reader *reader)
{
    while (reader->cursor < reader->size &&
           isspace((unsigned char)reader->bytes[reader->cursor])) {
        reader->cursor += 1u;
    }
}

static bool lok_json_take(lok_json_reader *reader, char byte)
{
    lok_json_space(reader);
    if (reader->cursor >= reader->size ||
        reader->bytes[reader->cursor] != byte) {
        return false;
    }
    reader->cursor += 1u;
    return true;
}

static bool lok_json_string(lok_json_reader *reader, char *output,
                            size_t output_size)
{
    size_t length = 0u;

    if (output == NULL || output_size == 0u ||
        !lok_json_take(reader, '"')) {
        return false;
    }
    output[0] = '\0';
    while (reader->cursor < reader->size) {
        unsigned char byte =
            (unsigned char)reader->bytes[reader->cursor++];

        if (byte == '"') {
            output[length] = '\0';
            return true;
        }
        if (byte < 32u) {
            return false;
        }
        if (byte == '\\') {
            unsigned char escape;

            if (reader->cursor >= reader->size) {
                return false;
            }
            escape = (unsigned char)reader->bytes[reader->cursor++];
            if (escape == '"' || escape == '\\' || escape == '/') {
                byte = escape;
            } else if (escape == 'b') {
                byte = '\b';
            } else if (escape == 'f') {
                byte = '\f';
            } else if (escape == 'n') {
                byte = '\n';
            } else if (escape == 'r') {
                byte = '\r';
            } else if (escape == 't') {
                byte = '\t';
            } else if (escape == 'u') {
                unsigned int code = 0u;
                unsigned int digit;

                if (reader->size - reader->cursor < 4u) {
                    return false;
                }
                for (digit = 0u; digit < 4u; ++digit) {
                    unsigned char hex =
                        (unsigned char)reader->bytes[reader->cursor++];
                    code <<= 4;
                    if (hex >= '0' && hex <= '9') {
                        code |= (unsigned int)(hex - '0');
                    } else if (hex >= 'a' && hex <= 'f') {
                        code |= (unsigned int)(hex - 'a') + 10u;
                    } else if (hex >= 'A' && hex <= 'F') {
                        code |= (unsigned int)(hex - 'A') + 10u;
                    } else {
                        return false;
                    }
                }
                byte = code >= 32u && code <= 126u ?
                       (unsigned char)code : (unsigned char)'?';
            } else {
                return false;
            }
        }
        if (length + 1u >= output_size) {
            return false;
        }
        output[length++] = (char)byte;
    }
    return false;
}

static bool lok_json_skip_string(lok_json_reader *reader)
{
    if (!lok_json_take(reader, '"')) {
        return false;
    }
    while (reader->cursor < reader->size) {
        unsigned char byte =
            (unsigned char)reader->bytes[reader->cursor++];

        if (byte == '"') {
            return true;
        }
        if (byte < 32u) {
            return false;
        }
        if (byte == '\\') {
            unsigned char escape;

            if (reader->cursor >= reader->size) {
                return false;
            }
            escape = (unsigned char)reader->bytes[reader->cursor++];
            if (escape == 'u') {
                unsigned int digit;

                if (reader->size - reader->cursor < 4u) {
                    return false;
                }
                for (digit = 0u; digit < 4u; ++digit) {
                    if (!isxdigit((unsigned char)
                            reader->bytes[reader->cursor + digit])) {
                        return false;
                    }
                }
                reader->cursor += 4u;
            } else if (strchr("\"\\/bfnrt", (int)escape) == NULL) {
                return false;
            }
        }
    }
    return false;
}

static bool lok_json_uint(lok_json_reader *reader, uint32_t *output)
{
    uint64_t value = 0u;
    bool found = false;

    lok_json_space(reader);
    if (reader->cursor < reader->size &&
        reader->bytes[reader->cursor] == '0' &&
        reader->cursor + 1u < reader->size &&
        isdigit((unsigned char)reader->bytes[reader->cursor + 1u])) {
        return false;
    }
    while (reader->cursor < reader->size) {
        unsigned char byte =
            (unsigned char)reader->bytes[reader->cursor];

        if (!isdigit(byte)) {
            break;
        }
        found = true;
        value = value * UINT64_C(10) + (uint64_t)(byte - '0');
        if (value > UINT32_MAX) {
            return false;
        }
        reader->cursor += 1u;
    }
    if (!found) {
        return false;
    }
    *output = (uint32_t)value;
    return true;
}

static bool lok_json_literal(lok_json_reader *reader, const char *literal)
{
    size_t size = strlen(literal);

    lok_json_space(reader);
    if (size > reader->size - reader->cursor ||
        memcmp(reader->bytes + reader->cursor, literal, size) != 0) {
        return false;
    }
    reader->cursor += size;
    return true;
}

static bool lok_json_skip_value(lok_json_reader *reader);

static bool lok_json_skip_number(lok_json_reader *reader)
{
    size_t cursor;

    lok_json_space(reader);
    cursor = reader->cursor;
    if (cursor < reader->size && reader->bytes[cursor] == '-') {
        cursor += 1u;
    }
    if (cursor >= reader->size) {
        return false;
    }
    if (reader->bytes[cursor] == '0') {
        cursor += 1u;
        if (cursor < reader->size &&
            isdigit((unsigned char)reader->bytes[cursor])) {
            return false;
        }
    } else {
        if (reader->bytes[cursor] < '1' ||
            reader->bytes[cursor] > '9') {
            return false;
        }
        do {
            cursor += 1u;
        } while (cursor < reader->size &&
                 isdigit((unsigned char)reader->bytes[cursor]));
    }
    if (cursor < reader->size && reader->bytes[cursor] == '.') {
        cursor += 1u;
        if (cursor >= reader->size ||
            !isdigit((unsigned char)reader->bytes[cursor])) {
            return false;
        }
        do {
            cursor += 1u;
        } while (cursor < reader->size &&
                 isdigit((unsigned char)reader->bytes[cursor]));
    }
    if (cursor < reader->size &&
        (reader->bytes[cursor] == 'e' ||
         reader->bytes[cursor] == 'E')) {
        cursor += 1u;
        if (cursor < reader->size &&
            (reader->bytes[cursor] == '+' ||
             reader->bytes[cursor] == '-')) {
            cursor += 1u;
        }
        if (cursor >= reader->size ||
            !isdigit((unsigned char)reader->bytes[cursor])) {
            return false;
        }
        do {
            cursor += 1u;
        } while (cursor < reader->size &&
                 isdigit((unsigned char)reader->bytes[cursor]));
    }
    reader->cursor = cursor;
    return true;
}

static bool lok_json_skip_sequence(lok_json_reader *reader, char open,
                                   char close)
{
    bool object = open == '{';

    if (reader->depth >= 64u || !lok_json_take(reader, open)) {
        return false;
    }
    reader->depth += 1u;
    if (lok_json_take(reader, close)) {
        reader->depth -= 1u;
        return true;
    }
    for (;;) {
        if (object &&
            (!lok_json_skip_string(reader) ||
             !lok_json_take(reader, ':'))) {
            reader->depth -= 1u;
            return false;
        }
        if (!lok_json_skip_value(reader)) {
            reader->depth -= 1u;
            return false;
        }
        if (lok_json_take(reader, close)) {
            reader->depth -= 1u;
            return true;
        }
        if (!lok_json_take(reader, ',')) {
            reader->depth -= 1u;
            return false;
        }
    }
}

static bool lok_json_skip_value(lok_json_reader *reader)
{
    lok_json_space(reader);
    if (reader->cursor >= reader->size) {
        return false;
    }
    if (reader->bytes[reader->cursor] == '"') {
        return lok_json_skip_string(reader);
    }
    if (reader->bytes[reader->cursor] == '{') {
        return lok_json_skip_sequence(reader, '{', '}');
    }
    if (reader->bytes[reader->cursor] == '[') {
        return lok_json_skip_sequence(reader, '[', ']');
    }
    if (lok_json_literal(reader, "true") ||
        lok_json_literal(reader, "false") ||
        lok_json_literal(reader, "null")) {
        return true;
    }
    return lok_json_skip_number(reader);
}

static bool lok_parse_canvas(lok_json_reader *reader, uint32_t *width,
                             uint32_t *height)
{
    bool found_width = false;
    bool found_height = false;

    if (!lok_json_take(reader, '{') || lok_json_take(reader, '}')) {
        return false;
    }
    for (;;) {
        char key[32];
        bool result;

        if (!lok_json_string(reader, key, sizeof key) ||
            !lok_json_take(reader, ':')) {
            return false;
        }
        if (strcmp(key, "width") == 0) {
            result = !found_width && lok_json_uint(reader, width);
            found_width = result;
        } else if (strcmp(key, "height") == 0) {
            result = !found_height && lok_json_uint(reader, height);
            found_height = result;
        } else {
            result = lok_json_skip_value(reader);
        }
        if (!result) {
            return false;
        }
        if (lok_json_take(reader, '}')) {
            break;
        }
        if (!lok_json_take(reader, ',')) {
            return false;
        }
    }
    return found_width && found_height && *width > 0u && *height > 0u;
}

static bool lok_parse_scene(lok_json_reader *reader,
                            lok_cinematic_scene *scene)
{
    bool found_id = false;
    bool found_image = false;
    bool found_trigger = false;
    bool found_story = false;
    bool found_order = false;
    bool found_width = false;
    bool found_height = false;

    if (!lok_json_take(reader, '{') || lok_json_take(reader, '}')) {
        return false;
    }
    for (;;) {
        char key[32];
        bool result;

        if (!lok_json_string(reader, key, sizeof key) ||
            !lok_json_take(reader, ':')) {
            return false;
        }
        if (strcmp(key, "id") == 0) {
            result = !found_id &&
                     lok_json_string(reader, scene->id,
                                     sizeof scene->id);
            found_id = result;
        } else if (strcmp(key, "order") == 0) {
            result = !found_order &&
                     lok_json_uint(reader, &scene->order);
            found_order = result;
        } else if (strcmp(key, "image") == 0) {
            result = !found_image &&
                     lok_json_string(reader, scene->image,
                                     sizeof scene->image);
            found_image = result;
        } else if (strcmp(key, "width") == 0) {
            result = !found_width &&
                     lok_json_uint(reader, &scene->width);
            found_width = result;
        } else if (strcmp(key, "height") == 0) {
            result = !found_height &&
                     lok_json_uint(reader, &scene->height);
            found_height = result;
        } else if (strcmp(key, "trigger_text_id") == 0) {
            result = !found_trigger &&
                     lok_json_string(reader, scene->trigger_text_id,
                                     sizeof scene->trigger_text_id);
            found_trigger = result;
        } else if (strcmp(key, "story_beat") == 0) {
            result = !found_story &&
                     lok_json_string(reader, scene->story_beat,
                                     sizeof scene->story_beat);
            found_story = result;
        } else {
            result = lok_json_skip_value(reader);
        }
        if (!result) {
            return false;
        }
        if (lok_json_take(reader, '}')) {
            break;
        }
        if (!lok_json_take(reader, ',')) {
            return false;
        }
    }
    return found_id && found_order && found_image && found_width &&
           found_height && found_trigger && found_story &&
           scene->id[0] != '\0' && scene->image[0] != '\0' &&
           scene->trigger_text_id[0] != '\0' &&
           scene->story_beat[0] != '\0';
}

static bool lok_parse_scenes(lok_json_reader *reader,
                             lok_cinematic *cinematic)
{
    if (!lok_json_take(reader, '[') || lok_json_take(reader, ']')) {
        return false;
    }
    for (;;) {
        lok_cinematic_scene scene = {0};

        if (cinematic->scene_count >= LOK_CINEMATIC_MAX_SCENES ||
            !lok_parse_scene(reader, &scene)) {
            return false;
        }
        cinematic->scenes[cinematic->scene_count++] = scene;
        if (lok_json_take(reader, ']')) {
            return true;
        }
        if (!lok_json_take(reader, ',')) {
            return false;
        }
    }
}

static bool lok_scene_identifier_is_safe(const char *text)
{
    const unsigned char *cursor = (const unsigned char *)text;

    if (cursor == NULL || *cursor == '\0') {
        return false;
    }
    while (*cursor != '\0') {
        if (!islower(*cursor) && !isdigit(*cursor) && *cursor != '-') {
            return false;
        }
        cursor += 1;
    }
    return true;
}

static bool lok_cinematic_catalog_is_valid(lok_cinematic *cinematic,
                                           uint32_t canvas_width,
                                           uint32_t canvas_height)
{
    size_t index;

    for (index = 1u; index < cinematic->scene_count; ++index) {
        lok_cinematic_scene scene = cinematic->scenes[index];
        size_t insertion = index;

        while (insertion > 0u &&
               cinematic->scenes[insertion - 1u].order > scene.order) {
            cinematic->scenes[insertion] =
                cinematic->scenes[insertion - 1u];
            insertion -= 1u;
        }
        cinematic->scenes[insertion] = scene;
    }
    for (index = 0u; index < cinematic->scene_count; ++index) {
        const lok_cinematic_scene *scene = &cinematic->scenes[index];
        size_t previous;

        if (scene->order != (uint32_t)(index + 1u) ||
            scene->width != canvas_width ||
            scene->height != canvas_height ||
            !lok_scene_identifier_is_safe(scene->id) ||
            !kilix_asset_path_is_safe(scene->image) ||
            strncmp(scene->image, "cinematics/", 11u) != 0) {
            return false;
        }
        for (previous = 0u; previous < index; ++previous) {
            if (strcmp(scene->id,
                       cinematic->scenes[previous].id) == 0 ||
                strcmp(scene->trigger_text_id,
                       cinematic->scenes[previous].trigger_text_id) == 0) {
                return false;
            }
        }
    }
    return cinematic->scene_count > 0u;
}

static bool lok_cinematic_parse_index(lok_cinematic *cinematic,
                                      const char *bytes, size_t size)
{
    lok_json_reader reader = {bytes, size, 0u, 0u};
    uint32_t schema_version = 0u;
    uint32_t canvas_width = 0u;
    uint32_t canvas_height = 0u;
    bool found_schema = false;
    bool found_canvas = false;
    bool found_scenes = false;

    if (!lok_json_take(&reader, '{') || lok_json_take(&reader, '}')) {
        return false;
    }
    for (;;) {
        char key[32];
        bool result;

        if (!lok_json_string(&reader, key, sizeof key) ||
            !lok_json_take(&reader, ':')) {
            return false;
        }
        if (strcmp(key, "schema_version") == 0) {
            result = !found_schema &&
                     lok_json_uint(&reader, &schema_version);
            found_schema = result;
        } else if (strcmp(key, "canvas") == 0) {
            result = !found_canvas &&
                     lok_parse_canvas(&reader, &canvas_width,
                                      &canvas_height);
            found_canvas = result;
        } else if (strcmp(key, "scenes") == 0) {
            result = !found_scenes &&
                     lok_parse_scenes(&reader, cinematic);
            found_scenes = result;
        } else {
            result = lok_json_skip_value(&reader);
        }
        if (!result) {
            return false;
        }
        if (lok_json_take(&reader, '}')) {
            break;
        }
        if (!lok_json_take(&reader, ',')) {
            return false;
        }
    }
    lok_json_space(&reader);
    return reader.cursor == reader.size && found_schema &&
           schema_version == 1u && found_canvas && found_scenes &&
           canvas_width <= 8192u && canvas_height <= 8192u &&
           lok_cinematic_catalog_is_valid(cinematic, canvas_width,
                                          canvas_height);
}

static bool lok_read_index(lok_cinematic *cinematic, const char *path)
{
    FILE *file;
    long length;
    char *bytes;
    size_t size;
    bool result;

    file = fopen(path, "rb");
    if (file == NULL) {
        lok_cinematic_set_error(cinematic, "cannot open cinematic index: %s",
                                strerror(errno));
        return false;
    }
    if (fseek(file, 0L, SEEK_END) != 0 ||
        (length = ftell(file)) <= 0L ||
        (unsigned long)length > LOK_CINEMATIC_INDEX_LIMIT ||
        fseek(file, 0L, SEEK_SET) != 0) {
        (void)fclose(file);
        lok_cinematic_set_error(cinematic,
                                "cinematic index has an invalid size");
        return false;
    }
    size = (size_t)length;
    bytes = malloc(size);
    if (bytes == NULL) {
        (void)fclose(file);
        lok_cinematic_set_error(cinematic,
                                "cannot allocate cinematic index");
        return false;
    }
    if (fread(bytes, 1u, size, file) != size) {
        (void)fclose(file);
        free(bytes);
        lok_cinematic_set_error(cinematic, "cannot read cinematic index");
        return false;
    }
    if (fclose(file) != 0) {
        free(bytes);
        lok_cinematic_set_error(cinematic, "cannot close cinematic index");
        return false;
    }
    result = lok_cinematic_parse_index(cinematic, bytes, size);
    free(bytes);
    if (!result) {
        lok_cinematic_set_error(cinematic,
                                "cinematic index is malformed or incompatible");
    }
    return result;
}

static bool lok_copy_path(char *destination, size_t destination_size,
                          const char *source)
{
    int length;

    if (destination == NULL || destination_size == 0u || source == NULL) {
        return false;
    }
    length = snprintf(destination, destination_size, "%s", source);
    return length >= 0 && (size_t)length < destination_size;
}

static bool lok_default_state_path(lok_cinematic *cinematic,
                                   const char *requested)
{
    const char *root;
    const char *override;
    int length;

    if (requested != NULL) {
        return lok_copy_path(cinematic->state_path,
                             sizeof cinematic->state_path, requested);
    }
    override = getenv("LOK_CINEMATIC_STATE");
    if (override != NULL) {
        if (strcmp(override, "off") == 0 ||
            strcmp(override, "none") == 0) {
            cinematic->state_path[0] = '\0';
            return true;
        }
        return lok_copy_path(cinematic->state_path,
                             sizeof cinematic->state_path, override);
    }
    root = getenv("XDG_STATE_HOME");
    if (root != NULL && root[0] != '\0') {
        length = snprintf(cinematic->state_path,
                          sizeof cinematic->state_path,
                          "%s/legend-of-kilix/cinematics.state", root);
        return length >= 0 &&
               (size_t)length < sizeof cinematic->state_path;
    }
    root = getenv("HOME");
    if (root == NULL || root[0] == '\0') {
        cinematic->state_path[0] = '\0';
        return true;
    }
    length = snprintf(cinematic->state_path, sizeof cinematic->state_path,
                      "%s/.local/state/legend-of-kilix/cinematics.state",
                      root);
    return length >= 0 && (size_t)length < sizeof cinematic->state_path;
}

static size_t lok_cinematic_find_id(const lok_cinematic *cinematic,
                                    const char *scene_id)
{
    size_t index;

    if (cinematic == NULL || scene_id == NULL) {
        return SIZE_MAX;
    }
    for (index = 0u; index < cinematic->scene_count; ++index) {
        if (strcmp(cinematic->scenes[index].id, scene_id) == 0) {
            return index;
        }
    }
    return SIZE_MAX;
}

static bool lok_load_completion_state(lok_cinematic *cinematic)
{
    FILE *file;
    char line[LOK_CINEMATIC_ID_SIZE + 16u];

    if (cinematic->state_path[0] == '\0') {
        return true;
    }
    file = fopen(cinematic->state_path, "rb");
    if (file == NULL) {
        return errno == ENOENT;
    }
    if (fgets(line, (int)sizeof line, file) == NULL) {
        (void)fclose(file);
        return false;
    }
    line[strcspn(line, "\r\n")] = '\0';
    if (strcmp(line, LOK_CINEMATIC_STATE_MAGIC) != 0) {
        (void)fclose(file);
        return false;
    }
    while (fgets(line, (int)sizeof line, file) != NULL) {
        size_t index;

        line[strcspn(line, "\r\n")] = '\0';
        index = lok_cinematic_find_id(cinematic, line);
        if (index != SIZE_MAX) {
            cinematic->completed_mask |= UINT64_C(1) << index;
        }
    }
    return fclose(file) == 0;
}

static bool lok_make_parent_directories(const char *path)
{
    char directory[4096];
    size_t index;
    size_t length;

    if (!lok_copy_path(directory, sizeof directory, path)) {
        return false;
    }
    length = strlen(directory);
    for (index = 1u; index < length; ++index) {
        if (directory[index] == '/') {
            directory[index] = '\0';
            if (mkdir(directory, 0700) != 0 && errno != EEXIST) {
                return false;
            }
            directory[index] = '/';
        }
    }
    return true;
}

static bool lok_save_completion_state(lok_cinematic *cinematic)
{
    char temporary[4160];
    FILE *file;
    int descriptor;
    size_t index;
    int length;
    bool good = true;

    if (cinematic->state_path[0] == '\0') {
        return true;
    }
    if (!lok_make_parent_directories(cinematic->state_path)) {
        return false;
    }
    length = snprintf(temporary, sizeof temporary, "%s.tmp.XXXXXX",
                      cinematic->state_path);
    if (length < 0 || (size_t)length >= sizeof temporary) {
        return false;
    }
    descriptor = mkstemp(temporary);
    if (descriptor < 0) {
        return false;
    }
    if (fchmod(descriptor, 0600) != 0) {
        (void)close(descriptor);
        (void)unlink(temporary);
        return false;
    }
    file = fdopen(descriptor, "wb");
    if (file == NULL) {
        (void)close(descriptor);
        (void)unlink(temporary);
        return false;
    }
    if (fprintf(file, "%s\n", LOK_CINEMATIC_STATE_MAGIC) < 0) {
        good = false;
    }
    for (index = 0u; good && index < cinematic->scene_count; ++index) {
        if ((cinematic->completed_mask &
             (UINT64_C(1) << index)) != 0u &&
            fprintf(file, "%s\n", cinematic->scenes[index].id) < 0) {
            good = false;
        }
    }
    if (good && fflush(file) != 0) {
        good = false;
    }
    if (good && fsync(fileno(file)) != 0) {
        good = false;
    }
    if (fclose(file) != 0) {
        good = false;
    }
    if (!good || rename(temporary, cinematic->state_path) != 0) {
        (void)unlink(temporary);
        return false;
    }
    return true;
}

static bool lok_cinematic_load_plate(lok_cinematic *cinematic,
                                     size_t scene_index)
{
    kilix_asset_locator locator;
    kilix_asset_limits limits;
    const lok_cinematic_scene *scene;
    char logical_path[LOK_CINEMATIC_PATH_SIZE + 32u];
    char resolved_path[4096];
    kilix_asset_status status;
    int length;

    if (scene_index >= cinematic->scene_count) {
        return false;
    }
    scene = &cinematic->scenes[scene_index];
    length = snprintf(logical_path, sizeof logical_path,
                      "assets/graphics/%s", scene->image);
    if (length < 0 || (size_t)length >= sizeof logical_path) {
        lok_cinematic_set_error(cinematic,
                                "cinematic image path is too long");
        return false;
    }
    kilix_asset_locator_init(&locator);
    locator.environment_variable = "LOK_ASSET_ROOT";
    locator.source_root = ".";
    locator.installed_root = LEGEND_OF_KILIX_DATA_DIR;
    status = kilix_asset_resolve(&locator, logical_path, resolved_path,
                                 sizeof resolved_path);
    if (status != KILIX_ASSET_OK) {
        lok_cinematic_set_error(cinematic, "cannot resolve %s: %s",
                                scene->id,
                                kilix_asset_status_string(status));
        return false;
    }
    kilix_asset_limits_init(&limits);
    limits.max_file_bytes = 16u * 1024u * 1024u;
    limits.max_image_bytes = 8u * 1024u * 1024u;
    limits.max_dimension = 2048u;
    kilix_asset_image_clear(&cinematic->plate);
    status = kilix_asset_image_load_png(&cinematic->plate, resolved_path,
                                        &limits);
    if (status != KILIX_ASSET_OK ||
        cinematic->plate.width != scene->width ||
        cinematic->plate.height != scene->height) {
        kilix_asset_image_clear(&cinematic->plate);
        lok_cinematic_set_error(cinematic, "cannot load %s: %s",
                                scene->id,
                                kilix_asset_status_string(status));
        return false;
    }
    cinematic->current_index = scene_index;
    cinematic->transition_seconds = cinematic->reduced_motion ?
                                    LOK_CINEMATIC_FADE_SECONDS : 0.0f;
    cinematic->transitioning_out = false;
    cinematic->transition_target = SIZE_MAX;
    cinematic->error[0] = '\0';
    return true;
}

bool lok_cinematic_init(lok_cinematic *cinematic, const char *state_path)
{
    kilix_asset_locator locator;
    char index_path[4096];
    kilix_asset_status status;

    if (cinematic == NULL) {
        return false;
    }
    (void)memset(cinematic, 0, sizeof *cinematic);
    cinematic->transition_target = SIZE_MAX;
    kilix_asset_locator_init(&locator);
    locator.environment_variable = "LOK_ASSET_ROOT";
    locator.source_root = ".";
    locator.installed_root = LEGEND_OF_KILIX_DATA_DIR;
    status = kilix_asset_resolve(&locator, LOK_CINEMATIC_INDEX,
                                 index_path, sizeof index_path);
    if (status != KILIX_ASSET_OK) {
        lok_cinematic_set_error(cinematic,
                                "cannot resolve cinematic index: %s",
                                kilix_asset_status_string(status));
        return false;
    }
    if (!lok_read_index(cinematic, index_path)) {
        return false;
    }
    if (!lok_default_state_path(cinematic, state_path)) {
        lok_cinematic_set_error(cinematic,
                                "cinematic state path is too long");
        return false;
    }
    if (!lok_load_completion_state(cinematic)) {
        cinematic->completed_mask = 0u;
        lok_cinematic_set_error(
            cinematic,
            "cinematic completion state was unreadable; starting fresh");
    }
    return true;
}

void lok_cinematic_destroy(lok_cinematic *cinematic)
{
    if (cinematic == NULL) {
        return;
    }
    kilix_asset_image_clear(&cinematic->plate);
    (void)memset(cinematic, 0, sizeof *cinematic);
}

bool lok_cinematic_start(lok_cinematic *cinematic, size_t scene_index,
                         bool sequence)
{
    if (cinematic == NULL || scene_index >= cinematic->scene_count ||
        !lok_cinematic_load_plate(cinematic, scene_index)) {
        return false;
    }
    cinematic->active = true;
    cinematic->sequence = sequence;
    cinematic->skip_hold_seconds = 0.0f;
    cinematic->skip_latched = false;
    return true;
}

bool lok_cinematic_start_id(lok_cinematic *cinematic, const char *scene_id,
                            bool sequence)
{
    size_t index = lok_cinematic_find_id(cinematic, scene_id);

    if (index == SIZE_MAX) {
        lok_cinematic_set_error(cinematic, "unknown cinematic scene: %s",
                                scene_id != NULL ? scene_id : "(null)");
        return false;
    }
    return lok_cinematic_start(cinematic, index, sequence);
}

bool lok_cinematic_start_trigger(lok_cinematic *cinematic,
                                 const char *trigger_text_id)
{
    size_t index;

    if (cinematic == NULL || trigger_text_id == NULL) {
        return false;
    }
    for (index = 0u; index < cinematic->scene_count; ++index) {
        if (strcmp(cinematic->scenes[index].trigger_text_id,
                   trigger_text_id) == 0) {
            return lok_cinematic_start(cinematic, index, false);
        }
    }
    lok_cinematic_set_error(cinematic, "unknown cinematic trigger: %s",
                            trigger_text_id);
    return false;
}

static void lok_cinematic_finish_transition(lok_cinematic *cinematic)
{
    size_t target = cinematic->transition_target;

    if (target == SIZE_MAX) {
        kilix_asset_image_clear(&cinematic->plate);
        cinematic->active = false;
        cinematic->transitioning_out = false;
        cinematic->transition_seconds = 0.0f;
        return;
    }
    if (!lok_cinematic_load_plate(cinematic, target)) {
        cinematic->active = false;
    }
}

static void lok_cinematic_begin_transition(lok_cinematic *cinematic,
                                           size_t target)
{
    cinematic->transition_target = target;
    cinematic->transitioning_out = true;
    cinematic->transition_seconds = 0.0f;
    if (cinematic->reduced_motion) {
        lok_cinematic_finish_transition(cinematic);
    }
}

static void lok_cinematic_complete_current(lok_cinematic *cinematic)
{
    uint64_t bit = UINT64_C(1) << cinematic->current_index;

    if ((cinematic->completed_mask & bit) == 0u) {
        cinematic->completed_mask |= bit;
        if (!lok_save_completion_state(cinematic)) {
            lok_cinematic_set_error(cinematic,
                                    "could not save cinematic completion");
        }
    }
}

static void lok_cinematic_advance(lok_cinematic *cinematic)
{
    size_t target = SIZE_MAX;

    lok_cinematic_complete_current(cinematic);
    if (cinematic->sequence &&
        cinematic->current_index + 1u < cinematic->scene_count) {
        target = cinematic->current_index + 1u;
    }
    lok_cinematic_begin_transition(cinematic, target);
}

void lok_cinematic_cancel(lok_cinematic *cinematic)
{
    if (cinematic == NULL) {
        return;
    }
    kilix_asset_image_clear(&cinematic->plate);
    cinematic->active = false;
    cinematic->transitioning_out = false;
    cinematic->transition_target = SIZE_MAX;
    cinematic->transition_seconds = 0.0f;
    cinematic->skip_hold_seconds = 0.0f;
}

void lok_cinematic_update(lok_cinematic *cinematic, const lok_input *input,
                          float seconds)
{
    if (cinematic == NULL || input == NULL || !cinematic->active ||
        !isfinite(seconds) || seconds < 0.0f) {
        return;
    }
    if (input->cinematic_motion_pressed) {
        cinematic->reduced_motion = !cinematic->reduced_motion;
        if (cinematic->reduced_motion && cinematic->transitioning_out) {
            lok_cinematic_finish_transition(cinematic);
            if (!cinematic->active) {
                return;
            }
        } else if (cinematic->reduced_motion) {
            cinematic->transition_seconds = LOK_CINEMATIC_FADE_SECONDS;
        }
    }
    if (cinematic->transitioning_out) {
        cinematic->transition_seconds += seconds;
        if (cinematic->transition_seconds >=
            LOK_CINEMATIC_FADE_SECONDS) {
            lok_cinematic_finish_transition(cinematic);
        }
        return;
    }
    if (cinematic->transition_seconds < LOK_CINEMATIC_FADE_SECONDS) {
        cinematic->transition_seconds += seconds;
        if (cinematic->transition_seconds >
            LOK_CINEMATIC_FADE_SECONDS) {
            cinematic->transition_seconds = LOK_CINEMATIC_FADE_SECONDS;
        }
    }
    if (input->cinematic_skip_held) {
        if (!cinematic->skip_latched) {
            cinematic->skip_hold_seconds += seconds;
            if (cinematic->skip_hold_seconds >=
                LOK_CINEMATIC_SKIP_HOLD_SECONDS) {
                cinematic->skip_latched = true;
                lok_cinematic_advance(cinematic);
                return;
            }
        }
    } else {
        cinematic->skip_hold_seconds = 0.0f;
        cinematic->skip_latched = false;
    }
    if (input->cinematic_cancel_pressed ||
        input->cinematic_gallery_pressed) {
        lok_cinematic_begin_transition(cinematic, SIZE_MAX);
    } else if (input->cinematic_previous_pressed &&
               cinematic->sequence && cinematic->current_index > 0u) {
        lok_cinematic_begin_transition(cinematic,
                                       cinematic->current_index - 1u);
    } else if (input->cinematic_confirm_pressed) {
        lok_cinematic_advance(cinematic);
    }
}

bool lok_cinematic_is_completed(const lok_cinematic *cinematic,
                                const char *scene_id)
{
    size_t index = lok_cinematic_find_id(cinematic, scene_id);

    return index != SIZE_MAX &&
           (cinematic->completed_mask & (UINT64_C(1) << index)) != 0u;
}

const lok_cinematic_scene *lok_cinematic_current(
    const lok_cinematic *cinematic)
{
    if (cinematic == NULL || !cinematic->active ||
        cinematic->current_index >= cinematic->scene_count) {
        return NULL;
    }
    return &cinematic->scenes[cinematic->current_index];
}

float lok_cinematic_plate_alpha(const lok_cinematic *cinematic)
{
    float progress;

    if (cinematic == NULL || !cinematic->active ||
        !kilix_asset_image_is_valid(&cinematic->plate) ||
        cinematic->reduced_motion) {
        return cinematic != NULL && cinematic->active ? 1.0f : 0.0f;
    }
    progress = cinematic->transition_seconds /
               LOK_CINEMATIC_FADE_SECONDS;
    if (progress < 0.0f) {
        progress = 0.0f;
    }
    if (progress > 1.0f) {
        progress = 1.0f;
    }
    return cinematic->transitioning_out ? 1.0f - progress : progress;
}

const char *lok_cinematic_error(const lok_cinematic *cinematic)
{
    return cinematic != NULL ? cinematic->error : "cinematic is null";
}
