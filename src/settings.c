#include "settings.h"

#include "kilix_state.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LOK_SETTINGS_APP_ID "legend-of-kilix"
#define LOK_SETTINGS_MAX_BYTES 2048u

void lok_settings_defaults(lok_settings *settings)
{
    if (settings == NULL) return;
    (void)memset(settings, 0, sizeof *settings);
    settings->music_volume = 7;
    settings->effects_volume = 8;
    settings->ambience_volume = 6;
    settings->difficulty = LOK_DIFFICULTY_NORMAL;
    settings->screen_shake = true;
    settings->flashes = true;
    settings->reduced_motion = false;
    settings->damage_numbers = true;
    settings->show_hints = true;
    settings->muted = false;
    settings->transport = LOK_TRANSPORT_AUTO;
    settings->resolution = LOK_RESOLUTION_AUTO;
    settings->last_slot = 1;
}

static int lok_clamp_int(int value, int low, int high)
{
    return value < low ? low : (value > high ? high : value);
}

void lok_settings_clamp(lok_settings *settings)
{
    if (settings == NULL) return;
    settings->music_volume =
        lok_clamp_int(settings->music_volume, 0, LOK_SETTINGS_VOLUME_MAX);
    settings->effects_volume =
        lok_clamp_int(settings->effects_volume, 0, LOK_SETTINGS_VOLUME_MAX);
    settings->ambience_volume =
        lok_clamp_int(settings->ambience_volume, 0, LOK_SETTINGS_VOLUME_MAX);
    if ((int)settings->difficulty < 0 ||
        (int)settings->difficulty >= (int)LOK_DIFFICULTY_COUNT)
        settings->difficulty = LOK_DIFFICULTY_NORMAL;
    if ((int)settings->transport < 0 ||
        (int)settings->transport >= (int)LOK_TRANSPORT_COUNT)
        settings->transport = LOK_TRANSPORT_AUTO;
    if ((int)settings->resolution < 0 ||
        (int)settings->resolution >= (int)LOK_RESOLUTION_COUNT)
        settings->resolution = LOK_RESOLUTION_AUTO;
    settings->last_slot = lok_clamp_int(settings->last_slot, 1, 3);
}

static const char *const lok_difficulty_keys[LOK_DIFFICULTY_COUNT] = {
    "normal", "story", "hard"
};
static const char *const lok_transport_keys[LOK_TRANSPORT_COUNT] = {
    "auto", "shm", "inline"
};
static const char *const lok_resolution_keys[LOK_RESOLUTION_COUNT] = {
    "auto", "1280", "960", "640"
};

static bool lok_parse_bool(const char *value, bool fallback)
{
    if (strcmp(value, "1") == 0 || strcmp(value, "on") == 0 ||
        strcmp(value, "true") == 0 || strcmp(value, "yes") == 0)
        return true;
    if (strcmp(value, "0") == 0 || strcmp(value, "off") == 0 ||
        strcmp(value, "false") == 0 || strcmp(value, "no") == 0)
        return false;
    return fallback;
}

static int lok_parse_int(const char *value, int fallback)
{
    char *end = NULL;
    long parsed = strtol(value, &end, 10);
    if (end == value || *end != '\0' || parsed < -1000L || parsed > 1000L)
        return fallback;
    return (int)parsed;
}

static int lok_parse_key(const char *value, const char *const *keys,
                         int count, int fallback)
{
    int index;
    for (index = 0; index < count; ++index)
        if (strcmp(value, keys[index]) == 0) return index;
    return fallback;
}

static void lok_settings_apply(lok_settings *settings, const char *key,
                               const char *value)
{
    if (strcmp(key, "music_volume") == 0)
        settings->music_volume =
            lok_parse_int(value, settings->music_volume);
    else if (strcmp(key, "effects_volume") == 0)
        settings->effects_volume =
            lok_parse_int(value, settings->effects_volume);
    else if (strcmp(key, "ambience_volume") == 0)
        settings->ambience_volume =
            lok_parse_int(value, settings->ambience_volume);
    else if (strcmp(key, "difficulty") == 0)
        settings->difficulty = (lok_difficulty)lok_parse_key(
            value, lok_difficulty_keys, LOK_DIFFICULTY_COUNT,
            (int)settings->difficulty);
    else if (strcmp(key, "screen_shake") == 0)
        settings->screen_shake =
            lok_parse_bool(value, settings->screen_shake);
    else if (strcmp(key, "flashes") == 0)
        settings->flashes = lok_parse_bool(value, settings->flashes);
    else if (strcmp(key, "reduced_motion") == 0)
        settings->reduced_motion =
            lok_parse_bool(value, settings->reduced_motion);
    else if (strcmp(key, "damage_numbers") == 0)
        settings->damage_numbers =
            lok_parse_bool(value, settings->damage_numbers);
    else if (strcmp(key, "show_hints") == 0)
        settings->show_hints = lok_parse_bool(value, settings->show_hints);
    else if (strcmp(key, "muted") == 0)
        settings->muted = lok_parse_bool(value, settings->muted);
    else if (strcmp(key, "transport") == 0)
        settings->transport = (lok_transport_setting)lok_parse_key(
            value, lok_transport_keys, LOK_TRANSPORT_COUNT,
            (int)settings->transport);
    else if (strcmp(key, "last_slot") == 0)
        settings->last_slot = lok_parse_int(value, settings->last_slot);
    else if (strcmp(key, "resolution") == 0)
        settings->resolution = (lok_resolution_setting)lok_parse_key(
            value, lok_resolution_keys, LOK_RESOLUTION_COUNT,
            (int)settings->resolution);
}

static void lok_trim(char *text)
{
    size_t length = strlen(text);
    size_t start = 0u;
    while (length > 0u && isspace((unsigned char)text[length - 1u]))
        text[--length] = '\0';
    while (text[start] != '\0' && isspace((unsigned char)text[start]))
        ++start;
    if (start > 0u) (void)memmove(text, text + start, length - start + 1u);
}

void lok_settings_parse(lok_settings *settings, const char *text,
                        size_t length)
{
    size_t position = 0u;
    if (settings == NULL) return;
    lok_settings_defaults(settings);
    if (text == NULL) return;
    while (position < length) {
        char line[128];
        size_t line_length = 0u;
        char *equals;
        while (position < length && text[position] != '\n') {
            if (line_length + 1u < sizeof line)
                line[line_length++] = text[position];
            ++position;
        }
        ++position;
        line[line_length] = '\0';
        if (line[0] == '#' || line[0] == ';') continue;
        equals = strchr(line, '=');
        if (equals == NULL) continue;
        *equals = '\0';
        lok_trim(line);
        lok_trim(equals + 1);
        {
            char *cursor;
            for (cursor = equals + 1; *cursor != '\0'; ++cursor)
                *cursor = (char)tolower((unsigned char)*cursor);
        }
        lok_settings_apply(settings, line, equals + 1);
    }
    lok_settings_clamp(settings);
}

size_t lok_settings_format(const lok_settings *settings, char *buffer,
                           size_t buffer_size)
{
    lok_settings copy;
    int written;
    if (settings == NULL || buffer == NULL || buffer_size == 0u) return 0u;
    copy = *settings;
    lok_settings_clamp(&copy);
    written = snprintf(
        buffer, buffer_size,
        "# Legend of Kilix settings. Edit freely; unknown keys are ignored.\n"
        "music_volume = %d\n"
        "effects_volume = %d\n"
        "ambience_volume = %d\n"
        "difficulty = %s\n"
        "screen_shake = %s\n"
        "flashes = %s\n"
        "reduced_motion = %s\n"
        "damage_numbers = %s\n"
        "show_hints = %s\n"
        "muted = %s\n"
        "resolution = %s\n"
        "transport = %s\n"
        "last_slot = %d\n",
        copy.music_volume, copy.effects_volume, copy.ambience_volume,
        lok_difficulty_keys[copy.difficulty],
        copy.screen_shake ? "on" : "off",
        copy.flashes ? "on" : "off",
        copy.reduced_motion ? "on" : "off",
        copy.damage_numbers ? "on" : "off",
        copy.show_hints ? "on" : "off",
        copy.muted ? "on" : "off",
        lok_resolution_keys[copy.resolution],
        lok_transport_keys[copy.transport], copy.last_slot);
    if (written < 0 || (size_t)written >= buffer_size) {
        buffer[0] = '\0';
        return 0u;
    }
    return (size_t)written;
}

static bool lok_settings_store(kilixstate_store *store,
                               const char *base_directory)
{
    kilixstate_options options;
    kilixstate_options_init(&options);
    options.app_id = LOK_SETTINGS_APP_ID;
    options.filename = LOK_SETTINGS_FILENAME;
    options.base_directory = base_directory;
    options.max_payload = LOK_SETTINGS_MAX_BYTES;
    options.format = KILIXSTATE_FORMAT_RAW;
    return kilixstate_store_init(store, &options) == KILIXSTATE_OK;
}

bool lok_settings_load(lok_settings *settings, const char *base_directory)
{
    kilixstate_store store;
    char text[LOK_SETTINGS_MAX_BYTES];
    size_t size = 0u;
    bool loaded;
    if (settings == NULL) return false;
    lok_settings_defaults(settings);
    if (!lok_settings_store(&store, base_directory)) return false;
    loaded = kilixstate_load(&store, text, sizeof text, &size) ==
             KILIXSTATE_OK;
    kilixstate_store_close(&store);
    if (loaded) lok_settings_parse(settings, text, size);
    return loaded;
}

bool lok_settings_save(const lok_settings *settings,
                       const char *base_directory)
{
    kilixstate_store store;
    char text[LOK_SETTINGS_MAX_BYTES];
    size_t size;
    bool saved;
    if (settings == NULL) return false;
    size = lok_settings_format(settings, text, sizeof text);
    if (size == 0u || !lok_settings_store(&store, base_directory))
        return false;
    saved = kilixstate_save(&store, text, size) == KILIXSTATE_OK;
    kilixstate_store_close(&store);
    return saved;
}

static int lok_cycle(int value, int count, int direction)
{
    value += direction;
    if (value < 0) value = count - 1;
    if (value >= count) value = 0;
    return value;
}

bool lok_settings_adjust(lok_settings *settings, lok_setting_row row,
                         int direction)
{
    lok_settings before;
    if (settings == NULL || direction == 0) return false;
    direction = direction < 0 ? -1 : 1;
    before = *settings;
    switch (row) {
    case LOK_SETTING_MUSIC:
        settings->music_volume += direction;
        break;
    case LOK_SETTING_EFFECTS:
        settings->effects_volume += direction;
        break;
    case LOK_SETTING_AMBIENCE:
        settings->ambience_volume += direction;
        break;
    case LOK_SETTING_DIFFICULTY:
        /* Display order is Story, Normal, Hard. */
        {
            static const lok_difficulty order[3] = {
                LOK_DIFFICULTY_STORY, LOK_DIFFICULTY_NORMAL,
                LOK_DIFFICULTY_HARD};
            int position = 1;
            int index;
            for (index = 0; index < 3; ++index)
                if (order[index] == settings->difficulty) position = index;
            position += direction;
            if (position < 0 || position > 2) return false;
            settings->difficulty = order[position];
        }
        break;
    case LOK_SETTING_SCREEN_SHAKE:
        settings->screen_shake = !settings->screen_shake;
        break;
    case LOK_SETTING_FLASHES:
        settings->flashes = !settings->flashes;
        break;
    case LOK_SETTING_REDUCED_MOTION:
        settings->reduced_motion = !settings->reduced_motion;
        break;
    case LOK_SETTING_DAMAGE_NUMBERS:
        settings->damage_numbers = !settings->damage_numbers;
        break;
    case LOK_SETTING_HINTS:
        settings->show_hints = !settings->show_hints;
        break;
    case LOK_SETTING_RESOLUTION:
        settings->resolution = (lok_resolution_setting)lok_cycle(
            (int)settings->resolution, LOK_RESOLUTION_COUNT, direction);
        break;
    case LOK_SETTING_TRANSPORT:
        settings->transport = (lok_transport_setting)lok_cycle(
            (int)settings->transport, LOK_TRANSPORT_COUNT, direction);
        break;
    case LOK_SETTING_ROW_COUNT:
    default:
        return false;
    }
    lok_settings_clamp(settings);
    return memcmp(&before, settings, sizeof before) != 0;
}

const char *lok_setting_row_label(lok_setting_row row)
{
    switch (row) {
    case LOK_SETTING_MUSIC: return "MUSIC";
    case LOK_SETTING_EFFECTS: return "EFFECTS";
    case LOK_SETTING_AMBIENCE: return "AMBIENCE";
    case LOK_SETTING_DIFFICULTY: return "DIFFICULTY";
    case LOK_SETTING_SCREEN_SHAKE: return "SCREEN SHAKE";
    case LOK_SETTING_FLASHES: return "HIT FLASHES";
    case LOK_SETTING_REDUCED_MOTION: return "REDUCED MOTION";
    case LOK_SETTING_DAMAGE_NUMBERS: return "DAMAGE NUMBERS";
    case LOK_SETTING_HINTS: return "CONTROL HINTS";
    case LOK_SETTING_RESOLUTION: return "RESOLUTION";
    case LOK_SETTING_TRANSPORT: return "FRAME TRANSPORT";
    case LOK_SETTING_ROW_COUNT:
    default: return "";
    }
}

static void lok_volume_value(int volume, char *buffer, size_t buffer_size)
{
    char bar[LOK_SETTINGS_VOLUME_MAX + 1];
    int index;
    for (index = 0; index < LOK_SETTINGS_VOLUME_MAX; ++index)
        bar[index] = index < volume ? '|' : '.';
    bar[LOK_SETTINGS_VOLUME_MAX] = '\0';
    (void)snprintf(buffer, buffer_size, "%s %3d%%", bar, volume * 10);
}

void lok_setting_row_value(const lok_settings *settings, lok_setting_row row,
                           char *buffer, size_t buffer_size)
{
    if (buffer == NULL || buffer_size == 0u) return;
    buffer[0] = '\0';
    if (settings == NULL) return;
    switch (row) {
    case LOK_SETTING_MUSIC:
        lok_volume_value(settings->music_volume, buffer, buffer_size);
        break;
    case LOK_SETTING_EFFECTS:
        lok_volume_value(settings->effects_volume, buffer, buffer_size);
        break;
    case LOK_SETTING_AMBIENCE:
        lok_volume_value(settings->ambience_volume, buffer, buffer_size);
        break;
    case LOK_SETTING_DIFFICULTY:
        (void)snprintf(buffer, buffer_size, "%s",
                       lok_difficulty_name(settings->difficulty));
        break;
    case LOK_SETTING_SCREEN_SHAKE:
        (void)snprintf(buffer, buffer_size, "%s",
                       settings->screen_shake ? "ON" : "OFF");
        break;
    case LOK_SETTING_FLASHES:
        (void)snprintf(buffer, buffer_size, "%s",
                       settings->flashes ? "ON" : "OFF");
        break;
    case LOK_SETTING_REDUCED_MOTION:
        (void)snprintf(buffer, buffer_size, "%s",
                       settings->reduced_motion ? "ON" : "OFF");
        break;
    case LOK_SETTING_DAMAGE_NUMBERS:
        (void)snprintf(buffer, buffer_size, "%s",
                       settings->damage_numbers ? "ON" : "OFF");
        break;
    case LOK_SETTING_HINTS:
        (void)snprintf(buffer, buffer_size, "%s",
                       settings->show_hints ? "ON" : "OFF");
        break;
    case LOK_SETTING_RESOLUTION:
        {
            static const char *const names[LOK_RESOLUTION_COUNT] = {
                "AUTO (UP TO 1600X1000)", "UP TO 1280X800",
                "UP TO 960X600", "640X400"};
            (void)snprintf(buffer, buffer_size, "%s",
                           names[settings->resolution]);
        }
        break;
    case LOK_SETTING_TRANSPORT:
        {
            static const char *const names[LOK_TRANSPORT_COUNT] = {
                "AUTO", "SHARED MEMORY", "INLINE KITTY"};
            (void)snprintf(buffer, buffer_size, "%s",
                           names[settings->transport]);
        }
        break;
    case LOK_SETTING_ROW_COUNT:
    default:
        break;
    }
}

const char *lok_setting_row_help(lok_setting_row row)
{
    switch (row) {
    case LOK_SETTING_MUSIC: return "AREA, BOSS AND MENU MUSIC";
    case LOK_SETTING_EFFECTS: return "COMBAT, TOOLS, PICKUPS AND MENUS";
    case LOK_SETTING_AMBIENCE: return "REGION SOUND BEDS";
    case LOK_SETTING_DIFFICULTY: return "CHANGE ANY TIME; SAVES ARE SHARED";
    case LOK_SETTING_SCREEN_SHAKE: return "CAMERA KICK ON HITS AND BLASTS";
    case LOK_SETTING_FLASHES: return "WHITE HIT FLASH AND HURT GLOW";
    case LOK_SETTING_REDUCED_MOTION:
        return "NO ROOM SLIDES, CALMER PARTICLES";
    case LOK_SETTING_DAMAGE_NUMBERS: return "FLOATING HIT AND PICKUP NUMBERS";
    case LOK_SETTING_HINTS: return "BUTTON HINT LINE IN THE HUD";
    case LOK_SETTING_RESOLUTION: return "FRAME SIZE CAP; APPLIES ON RESTART";
    case LOK_SETTING_TRANSPORT:
        return "SHARED MEMORY IS FASTEST LOCALLY; APPLIES ON RESTART";
    case LOK_SETTING_ROW_COUNT:
    default: return "";
    }
}

bool lok_setting_row_needs_restart(lok_setting_row row)
{
    return row == LOK_SETTING_RESOLUTION || row == LOK_SETTING_TRANSPORT;
}

const char *lok_difficulty_name(lok_difficulty difficulty)
{
    switch (difficulty) {
    case LOK_DIFFICULTY_STORY: return "STORY";
    case LOK_DIFFICULTY_HARD: return "HARD";
    case LOK_DIFFICULTY_NORMAL:
    case LOK_DIFFICULTY_COUNT:
    default: return "NORMAL";
    }
}

const char *lok_difficulty_summary(lok_difficulty difficulty)
{
    switch (difficulty) {
    case LOK_DIFFICULTY_STORY:
        return "SLOWER FOES, LIGHTER BOSS HITS, ROOM CLEARS HEAL";
    case LOK_DIFFICULTY_HARD:
        return "FASTER FOES, HEAVIER HITS, KNOCKOUTS COST SPARKS";
    case LOK_DIFFICULTY_NORMAL:
    case LOK_DIFFICULTY_COUNT:
    default:
        return "THE CAMPAIGN AS DESIGNED";
    }
}

float lok_settings_volume_gain(int volume)
{
    float step;
    volume = lok_clamp_int(volume, 0, LOK_SETTINGS_VOLUME_MAX);
    step = (float)volume / (float)LOK_SETTINGS_VOLUME_MAX;
    /* Squared for a roughly perceptual taper. */
    return step * step;
}

void lok_settings_frame_cap(const lok_settings *settings, int *max_width,
                            int *max_height)
{
    static const int widths[LOK_RESOLUTION_COUNT] = {1600, 1280, 960, 640};
    static const int heights[LOK_RESOLUTION_COUNT] = {1000, 800, 600, 400};
    lok_resolution_setting resolution =
        settings != NULL ? settings->resolution : LOK_RESOLUTION_AUTO;
    if ((int)resolution < 0 || (int)resolution >= (int)LOK_RESOLUTION_COUNT)
        resolution = LOK_RESOLUTION_AUTO;
    if (max_width != NULL) *max_width = widths[resolution];
    if (max_height != NULL) *max_height = heights[resolution];
}
