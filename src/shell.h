#ifndef LEGEND_OF_KILIX_SHELL_H
#define LEGEND_OF_KILIX_SHELL_H

/*
 * The front end around the campaign: title menu, slot picker, settings,
 * controls, records, pause menu and confirmations. This module is pure
 * state - it never touches the terminal, the audio device or the disk - so
 * every screen transition can be driven and checked headlessly. The
 * interactive loop turns raw input into a lok_menu_input, hands it here, and
 * carries out whatever lok_shell_result asks for.
 */

#include "legend_of_kilix.h"
#include "settings.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum lok_shell_screen {
    LOK_SHELL_PLAYING = 0,
    LOK_SHELL_TITLE,
    LOK_SHELL_SLOTS,
    LOK_SHELL_SETTINGS,
    LOK_SHELL_CONTROLS,
    LOK_SHELL_RECORDS,
    LOK_SHELL_PAUSE,
    LOK_SHELL_CONFIRM,
    LOK_SHELL_SCREEN_COUNT
} lok_shell_screen;

typedef enum lok_title_item {
    LOK_TITLE_CONTINUE = 0,
    LOK_TITLE_NEW_GAME,
    LOK_TITLE_LOAD_GAME,
    LOK_TITLE_SETTINGS,
    LOK_TITLE_CONTROLS,
    LOK_TITLE_RECORDS,
    LOK_TITLE_GALLERY,
    LOK_TITLE_QUIT,
    LOK_TITLE_ITEM_COUNT
} lok_title_item;

typedef enum lok_pause_item {
    LOK_PAUSE_RESUME = 0,
    LOK_PAUSE_SAVE,
    LOK_PAUSE_MAP,
    LOK_PAUSE_SETTINGS,
    LOK_PAUSE_CONTROLS,
    LOK_PAUSE_QUIT_TITLE,
    LOK_PAUSE_SAVE_QUIT,
    LOK_PAUSE_ITEM_COUNT
} lok_pause_item;

typedef enum lok_confirm_kind {
    LOK_CONFIRM_NONE = 0,
    LOK_CONFIRM_OVERWRITE_SLOT,
    LOK_CONFIRM_QUIT_TO_TITLE,
    LOK_CONFIRM_QUIT_GAME
} lok_confirm_kind;

typedef enum lok_shell_action {
    LOK_SHELL_ACTION_NONE = 0,
    LOK_SHELL_ACTION_NEW_GAME,      /* slot */
    LOK_SHELL_ACTION_LOAD_GAME,     /* slot */
    LOK_SHELL_ACTION_RESUME,
    LOK_SHELL_ACTION_SAVE,
    LOK_SHELL_ACTION_OPEN_MAP,
    LOK_SHELL_ACTION_QUIT_TO_TITLE,
    LOK_SHELL_ACTION_SAVE_AND_QUIT,
    LOK_SHELL_ACTION_QUIT,
    LOK_SHELL_ACTION_GALLERY,
    LOK_SHELL_ACTION_SETTINGS_CHANGED,
    LOK_SHELL_ACTION_START_DEMO
} lok_shell_action;

typedef enum lok_shell_sound {
    LOK_SHELL_SOUND_NONE = 0,
    LOK_SHELL_SOUND_CURSOR,
    LOK_SHELL_SOUND_CONFIRM,
    LOK_SHELL_SOUND_CANCEL,
    LOK_SHELL_SOUND_ERROR
} lok_shell_sound;

/* Mouse hit ids, registered by the renderer and resolved by the loop. */
#define LOK_HIT_ROW(index) ((int)(index))
#define LOK_HIT_DECREMENT(index) (0x100 | (int)(index))
#define LOK_HIT_INCREMENT(index) (0x200 | (int)(index))
#define LOK_HIT_BACK 0x400
#define LOK_HIT_KIND(id) ((id) & 0x700)
#define LOK_HIT_INDEX(id) ((id) & 0xff)

typedef struct lok_menu_input {
    bool up;
    bool down;
    bool left;
    bool right;
    bool confirm;
    bool back;
    /* Any key, button or click at all: ends the attract demo. */
    bool any;
    /* Mouse: hit id under the pointer this frame, or -1. */
    int hover;
    /* Mouse: hit id clicked this frame, or -1. */
    int click;
    int wheel;
} lok_menu_input;

typedef struct lok_slot_summary {
    bool exists;
    bool unreadable;
    uint64_t play_ticks;
    int beacons;
    int tools;
    int maximum_vitality;
    int sparks;
    int rooms_visited;
    int bosses;
    int completion_percent;
    uint32_t records[LOK_MINIGAME_COUNT - 1];
    char area[48];
} lok_slot_summary;

typedef struct lok_shell_result {
    lok_shell_action action;
    lok_shell_sound sound;
    unsigned int slot;
} lok_shell_result;

typedef struct lok_shell {
    lok_shell_screen screen;
    /* Where settings/controls return to: the title or the pause menu. */
    lok_shell_screen back_screen;
    int title_cursor;
    int slot_cursor;
    int settings_cursor;
    int pause_cursor;
    int confirm_cursor;
    bool slots_for_new_game;
    lok_confirm_kind confirm;
    lok_shell_screen confirm_return;
    unsigned int confirm_slot;
    lok_slot_summary slots[3];
    unsigned int last_slot;
    float idle_seconds;
    float clock;
    float message_timer;
    char message[96];
    bool settings_dirty;
    bool restart_needed;
    int cinematics_seen;
    int cinematics_total;
} lok_shell;

/* Seconds of title-screen idleness before the attract demo starts. */
#define LOK_SHELL_DEMO_IDLE_SECONDS 24.0f

void lok_shell_init(lok_shell *shell);
void lok_shell_open_title(lok_shell *shell);
void lok_shell_open_pause(lok_shell *shell);
void lok_shell_open_controls(lok_shell *shell, lok_shell_screen back);
bool lok_shell_title_item_enabled(const lok_shell *shell,
                                  lok_title_item item);
const char *lok_shell_title_label(lok_title_item item);
const char *lok_shell_pause_label(lok_pause_item item);
bool lok_shell_any_save(const lok_shell *shell);
/* The slot Continue loads: the last one played if it still exists. */
unsigned int lok_shell_continue_slot(const lok_shell *shell);
void lok_shell_set_message(lok_shell *shell, const char *message);

lok_shell_result lok_shell_handle(lok_shell *shell, lok_settings *settings,
                                  const lok_menu_input *input);
/* Advances animation and idle clocks; may ask for the attract demo. */
lok_shell_result lok_shell_tick(lok_shell *shell, float seconds);

void lok_slot_summary_from_game(lok_slot_summary *summary,
                                const lok_game *game);
void lok_menu_input_clear(lok_menu_input *input);

#endif
