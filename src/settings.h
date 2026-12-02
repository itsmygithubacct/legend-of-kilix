#ifndef LEGEND_OF_KILIX_SETTINGS_H
#define LEGEND_OF_KILIX_SETTINGS_H

/*
 * Player preferences. They are deliberately not part of a save slot: the
 * same person playing three slots wants one volume and one difficulty, and
 * a slot shared between people should not carry one player's accessibility
 * choices to the next.
 *
 * The file is plain "key = value" text in the same private state directory
 * as the save slots, written atomically, so it can be read and edited by
 * hand. Unknown keys are ignored and out-of-range values are clamped, so an
 * old or hand-edited file always loads into something valid.
 */

#include <stdbool.h>
#include <stddef.h>

#define LOK_SETTINGS_VOLUME_MAX 10
#define LOK_SETTINGS_FILENAME "settings.cfg"

typedef enum lok_difficulty {
    /* Zero is Normal so a zeroed or freshly loaded game plays as shipped. */
    LOK_DIFFICULTY_NORMAL = 0,
    LOK_DIFFICULTY_STORY = 1,
    LOK_DIFFICULTY_HARD = 2,
    LOK_DIFFICULTY_COUNT
} lok_difficulty;

typedef enum lok_transport_setting {
    LOK_TRANSPORT_AUTO = 0,
    LOK_TRANSPORT_SHARED_MEMORY,
    LOK_TRANSPORT_INLINE,
    LOK_TRANSPORT_COUNT
} lok_transport_setting;

typedef enum lok_resolution_setting {
    LOK_RESOLUTION_AUTO = 0, /* up to 1600x1000 */
    LOK_RESOLUTION_1280,     /* up to 1280x800 */
    LOK_RESOLUTION_960,      /* up to 960x600 */
    LOK_RESOLUTION_640,      /* 640x400 */
    LOK_RESOLUTION_COUNT
} lok_resolution_setting;

typedef struct lok_settings {
    int music_volume;
    int effects_volume;
    int ambience_volume;
    lok_difficulty difficulty;
    bool screen_shake;
    bool flashes;
    bool reduced_motion;
    bool damage_numbers;
    bool show_hints;
    bool muted;
    lok_transport_setting transport;
    lok_resolution_setting resolution;
    /* Not on the settings screen: the slot Continue resumes. */
    int last_slot;
} lok_settings;

/* The rows of the settings screen, in display order. */
typedef enum lok_setting_row {
    LOK_SETTING_MUSIC = 0,
    LOK_SETTING_EFFECTS,
    LOK_SETTING_AMBIENCE,
    LOK_SETTING_DIFFICULTY,
    LOK_SETTING_SCREEN_SHAKE,
    LOK_SETTING_FLASHES,
    LOK_SETTING_REDUCED_MOTION,
    LOK_SETTING_DAMAGE_NUMBERS,
    LOK_SETTING_HINTS,
    LOK_SETTING_RESOLUTION,
    LOK_SETTING_TRANSPORT,
    LOK_SETTING_ROW_COUNT
} lok_setting_row;

void lok_settings_defaults(lok_settings *settings);
void lok_settings_clamp(lok_settings *settings);

/* Text form. parse() starts from defaults and applies every known line. */
void lok_settings_parse(lok_settings *settings, const char *text,
                        size_t length);
size_t lok_settings_format(const lok_settings *settings, char *buffer,
                           size_t buffer_size);

/* NULL base_directory selects the platform state directory. */
bool lok_settings_load(lok_settings *settings, const char *base_directory);
bool lok_settings_save(const lok_settings *settings,
                       const char *base_directory);

/* Settings-screen model: step a row left (-1) or right (+1). */
bool lok_settings_adjust(lok_settings *settings, lok_setting_row row,
                         int direction);
const char *lok_setting_row_label(lok_setting_row row);
void lok_setting_row_value(const lok_settings *settings, lok_setting_row row,
                           char *buffer, size_t buffer_size);
const char *lok_setting_row_help(lok_setting_row row);
/* Rows that only take effect when the game next starts. */
bool lok_setting_row_needs_restart(lok_setting_row row);

const char *lok_difficulty_name(lok_difficulty difficulty);
const char *lok_difficulty_summary(lok_difficulty difficulty);

/* 0..1 bus gain for a 0..10 volume step; perceptual, 0 is silent. */
float lok_settings_volume_gain(int volume);
void lok_settings_frame_cap(const lok_settings *settings, int *max_width,
                            int *max_height);

#endif
