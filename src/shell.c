#include "shell.h"

#include <stdio.h>
#include <string.h>

void lok_menu_input_clear(lok_menu_input *input)
{
    if (input == NULL) return;
    (void)memset(input, 0, sizeof *input);
    input->hover = -1;
    input->click = -1;
}

void lok_shell_init(lok_shell *shell)
{
    if (shell == NULL) return;
    (void)memset(shell, 0, sizeof *shell);
    shell->screen = LOK_SHELL_TITLE;
    shell->back_screen = LOK_SHELL_TITLE;
    shell->last_slot = 1u;
    shell->confirm_cursor = 1;
}

bool lok_shell_any_save(const lok_shell *shell)
{
    unsigned int slot;
    if (shell == NULL) return false;
    for (slot = 0u; slot < 3u; ++slot)
        if (shell->slots[slot].exists) return true;
    return false;
}

unsigned int lok_shell_continue_slot(const lok_shell *shell)
{
    unsigned int slot;
    if (shell == NULL) return 0u;
    if (shell->last_slot >= 1u && shell->last_slot <= 3u &&
        shell->slots[shell->last_slot - 1u].exists)
        return shell->last_slot;
    for (slot = 1u; slot <= 3u; ++slot)
        if (shell->slots[slot - 1u].exists) return slot;
    return 0u;
}

bool lok_shell_title_item_enabled(const lok_shell *shell,
                                  lok_title_item item)
{
    if (shell == NULL || item < 0 || item >= LOK_TITLE_ITEM_COUNT)
        return false;
    if (item == LOK_TITLE_CONTINUE || item == LOK_TITLE_LOAD_GAME)
        return lok_shell_any_save(shell);
    return true;
}

void lok_shell_open_title(lok_shell *shell)
{
    if (shell == NULL) return;
    shell->screen = LOK_SHELL_TITLE;
    shell->back_screen = LOK_SHELL_TITLE;
    shell->confirm = LOK_CONFIRM_NONE;
    shell->idle_seconds = 0.0f;
    shell->title_cursor = lok_shell_any_save(shell) ?
                          LOK_TITLE_CONTINUE : LOK_TITLE_NEW_GAME;
}

void lok_shell_open_controls(lok_shell *shell, lok_shell_screen back)
{
    if (shell == NULL) return;
    shell->back_screen = back;
    shell->screen = LOK_SHELL_CONTROLS;
}

void lok_shell_open_pause(lok_shell *shell)
{
    if (shell == NULL) return;
    shell->screen = LOK_SHELL_PAUSE;
    shell->back_screen = LOK_SHELL_PAUSE;
    shell->pause_cursor = LOK_PAUSE_RESUME;
    shell->confirm = LOK_CONFIRM_NONE;
    shell->message[0] = '\0';
    shell->message_timer = 0.0f;
}

void lok_shell_set_message(lok_shell *shell, const char *message)
{
    if (shell == NULL) return;
    (void)snprintf(shell->message, sizeof shell->message, "%s",
                   message != NULL ? message : "");
    shell->message_timer = shell->message[0] != '\0' ? 3.0f : 0.0f;
}

const char *lok_shell_title_label(lok_title_item item)
{
    switch (item) {
    case LOK_TITLE_CONTINUE: return "CONTINUE";
    case LOK_TITLE_NEW_GAME: return "NEW JOURNEY";
    case LOK_TITLE_LOAD_GAME: return "LOAD JOURNEY";
    case LOK_TITLE_SETTINGS: return "SETTINGS";
    case LOK_TITLE_CONTROLS: return "CONTROLS";
    case LOK_TITLE_RECORDS: return "RECORDS";
    case LOK_TITLE_GALLERY: return "CINEMATICS";
    case LOK_TITLE_QUIT: return "QUIT";
    case LOK_TITLE_ITEM_COUNT:
    default: return "";
    }
}

const char *lok_shell_pause_label(lok_pause_item item)
{
    switch (item) {
    case LOK_PAUSE_RESUME: return "RESUME";
    case LOK_PAUSE_SAVE: return "SAVE NOW";
    case LOK_PAUSE_MAP: return "FIELD MAP";
    case LOK_PAUSE_SETTINGS: return "SETTINGS";
    case LOK_PAUSE_CONTROLS: return "CONTROLS";
    case LOK_PAUSE_QUIT_TITLE: return "QUIT TO TITLE";
    case LOK_PAUSE_SAVE_QUIT: return "SAVE AND QUIT";
    case LOK_PAUSE_ITEM_COUNT:
    default: return "";
    }
}

static lok_shell_result lok_result(lok_shell_action action,
                                   lok_shell_sound sound,
                                   unsigned int slot)
{
    lok_shell_result result;
    result.action = action;
    result.sound = sound;
    result.slot = slot;
    return result;
}

static int lok_wrap(int value, int count)
{
    if (count <= 0) return 0;
    while (value < 0) value += count;
    while (value >= count) value -= count;
    return value;
}

/* Vertical step for the list on screen; -1 up, +1 down, 0 none. */
static int lok_vertical(const lok_menu_input *input)
{
    int step = 0;
    if (input->up) step -= 1;
    if (input->down) step += 1;
    if (input->wheel < 0) step -= 1;
    if (input->wheel > 0) step += 1;
    return step;
}

static void lok_open_confirm(lok_shell *shell, lok_confirm_kind kind,
                             unsigned int slot)
{
    shell->confirm = kind;
    shell->confirm_slot = slot;
    shell->confirm_return = shell->screen;
    shell->confirm_cursor = 1; /* NO is the safe default */
    shell->screen = LOK_SHELL_CONFIRM;
}

static void lok_open_slots(lok_shell *shell, bool for_new_game)
{
    unsigned int slot;
    shell->slots_for_new_game = for_new_game;
    shell->slot_cursor = 0;
    for (slot = 0u; slot < 3u; ++slot) {
        bool exists = shell->slots[slot].exists;
        if ((for_new_game && !exists) || (!for_new_game && exists)) {
            shell->slot_cursor = (int)slot;
            break;
        }
    }
    if (!for_new_game) {
        unsigned int last = lok_shell_continue_slot(shell);
        if (last != 0u) shell->slot_cursor = (int)last - 1;
    }
    shell->screen = LOK_SHELL_SLOTS;
}

static lok_shell_result lok_title_confirm(lok_shell *shell)
{
    lok_title_item item = (lok_title_item)shell->title_cursor;
    if (!lok_shell_title_item_enabled(shell, item))
        return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_ERROR, 0u);
    switch (item) {
    case LOK_TITLE_CONTINUE:
        return lok_result(LOK_SHELL_ACTION_LOAD_GAME,
                          LOK_SHELL_SOUND_CONFIRM,
                          lok_shell_continue_slot(shell));
    case LOK_TITLE_NEW_GAME:
        lok_open_slots(shell, true);
        break;
    case LOK_TITLE_LOAD_GAME:
        lok_open_slots(shell, false);
        break;
    case LOK_TITLE_SETTINGS:
        shell->back_screen = LOK_SHELL_TITLE;
        shell->settings_cursor = 0;
        shell->screen = LOK_SHELL_SETTINGS;
        break;
    case LOK_TITLE_CONTROLS:
        shell->back_screen = LOK_SHELL_TITLE;
        shell->screen = LOK_SHELL_CONTROLS;
        break;
    case LOK_TITLE_RECORDS:
        shell->back_screen = LOK_SHELL_TITLE;
        shell->screen = LOK_SHELL_RECORDS;
        break;
    case LOK_TITLE_GALLERY:
        return lok_result(LOK_SHELL_ACTION_GALLERY,
                          LOK_SHELL_SOUND_CONFIRM, 0u);
    case LOK_TITLE_QUIT:
        /* One click or Enter asks first. Escape already uses this prompt,
         * and Yes is what actually leaves. */
        lok_open_confirm(shell, LOK_CONFIRM_QUIT_GAME, 0u);
        break;
    case LOK_TITLE_ITEM_COUNT:
    default:
        break;
    }
    return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_CONFIRM, 0u);
}

static lok_shell_result lok_handle_title(lok_shell *shell,
                                         const lok_menu_input *input)
{
    int step = lok_vertical(input);
    int guard;
    if (input->hover >= 0 && LOK_HIT_KIND(input->hover) == 0 &&
        LOK_HIT_INDEX(input->hover) < LOK_TITLE_ITEM_COUNT &&
        lok_shell_title_item_enabled(
            shell, (lok_title_item)LOK_HIT_INDEX(input->hover)) &&
        shell->title_cursor != LOK_HIT_INDEX(input->hover)) {
        shell->title_cursor = LOK_HIT_INDEX(input->hover);
        if (input->click < 0)
            return lok_result(LOK_SHELL_ACTION_NONE,
                              LOK_SHELL_SOUND_CURSOR, 0u);
    }
    if (input->click >= 0 && LOK_HIT_KIND(input->click) == 0 &&
        LOK_HIT_INDEX(input->click) < LOK_TITLE_ITEM_COUNT) {
        shell->title_cursor = LOK_HIT_INDEX(input->click);
        return lok_title_confirm(shell);
    }
    if (step != 0) {
        int cursor = shell->title_cursor;
        for (guard = 0; guard < LOK_TITLE_ITEM_COUNT; ++guard) {
            cursor = lok_wrap(cursor + step, LOK_TITLE_ITEM_COUNT);
            if (lok_shell_title_item_enabled(shell,
                                             (lok_title_item)cursor))
                break;
        }
        shell->title_cursor = cursor;
        return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_CURSOR,
                          0u);
    }
    if (input->confirm) return lok_title_confirm(shell);
    if (input->back) {
        lok_open_confirm(shell, LOK_CONFIRM_QUIT_GAME, 0u);
        return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_CANCEL,
                          0u);
    }
    return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_NONE, 0u);
}

static lok_shell_result lok_slot_confirm(lok_shell *shell)
{
    unsigned int slot = (unsigned int)shell->slot_cursor + 1u;
    const lok_slot_summary *summary = &shell->slots[slot - 1u];
    if (shell->slots_for_new_game) {
        if (summary->exists || summary->unreadable) {
            lok_open_confirm(shell, LOK_CONFIRM_OVERWRITE_SLOT, slot);
            return lok_result(LOK_SHELL_ACTION_NONE,
                              LOK_SHELL_SOUND_CONFIRM, 0u);
        }
        return lok_result(LOK_SHELL_ACTION_NEW_GAME,
                          LOK_SHELL_SOUND_CONFIRM, slot);
    }
    if (!summary->exists)
        return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_ERROR, 0u);
    return lok_result(LOK_SHELL_ACTION_LOAD_GAME, LOK_SHELL_SOUND_CONFIRM,
                      slot);
}

static lok_shell_result lok_handle_slots(lok_shell *shell,
                                         const lok_menu_input *input)
{
    int step = lok_vertical(input);
    if (input->hover >= 0 && LOK_HIT_KIND(input->hover) == 0 &&
        LOK_HIT_INDEX(input->hover) < 3 &&
        shell->slot_cursor != LOK_HIT_INDEX(input->hover)) {
        shell->slot_cursor = LOK_HIT_INDEX(input->hover);
        if (input->click < 0)
            return lok_result(LOK_SHELL_ACTION_NONE,
                              LOK_SHELL_SOUND_CURSOR, 0u);
    }
    if (input->click == LOK_HIT_BACK || input->back) {
        shell->screen = LOK_SHELL_TITLE;
        return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_CANCEL,
                          0u);
    }
    if (input->click >= 0 && LOK_HIT_KIND(input->click) == 0 &&
        LOK_HIT_INDEX(input->click) < 3) {
        shell->slot_cursor = LOK_HIT_INDEX(input->click);
        return lok_slot_confirm(shell);
    }
    if (step != 0) {
        shell->slot_cursor = lok_wrap(shell->slot_cursor + step, 3);
        return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_CURSOR,
                          0u);
    }
    if (input->confirm) return lok_slot_confirm(shell);
    return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_NONE, 0u);
}

static lok_shell_result lok_settings_leave(lok_shell *shell)
{
    shell->screen = shell->back_screen;
    if (shell->restart_needed)
        lok_shell_set_message(
            shell, "RESOLUTION AND TRANSPORT APPLY ON NEXT LAUNCH");
    shell->restart_needed = false;
    return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_CANCEL, 0u);
}

static lok_shell_result lok_settings_step(lok_shell *shell,
                                          lok_settings *settings,
                                          int direction)
{
    lok_setting_row row = (lok_setting_row)shell->settings_cursor;
    if (!lok_settings_adjust(settings, row, direction))
        return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_ERROR, 0u);
    shell->settings_dirty = true;
    if (lok_setting_row_needs_restart(row)) shell->restart_needed = true;
    return lok_result(LOK_SHELL_ACTION_SETTINGS_CHANGED,
                      LOK_SHELL_SOUND_CURSOR, 0u);
}

static lok_shell_result lok_handle_settings(lok_shell *shell,
                                            lok_settings *settings,
                                            const lok_menu_input *input)
{
    int step = 0;
    if (input->up) step -= 1;
    if (input->down) step += 1;
    if (input->hover >= 0 && LOK_HIT_INDEX(input->hover) <
            LOK_SETTING_ROW_COUNT &&
        LOK_HIT_KIND(input->hover) != LOK_HIT_BACK &&
        shell->settings_cursor != LOK_HIT_INDEX(input->hover)) {
        shell->settings_cursor = LOK_HIT_INDEX(input->hover);
        if (input->click < 0)
            return lok_result(LOK_SHELL_ACTION_NONE,
                              LOK_SHELL_SOUND_CURSOR, 0u);
    }
    if (input->click == LOK_HIT_BACK || input->back)
        return lok_settings_leave(shell);
    if (input->click >= 0 &&
        LOK_HIT_INDEX(input->click) < LOK_SETTING_ROW_COUNT) {
        shell->settings_cursor = LOK_HIT_INDEX(input->click);
        return lok_settings_step(
            shell, settings,
            LOK_HIT_KIND(input->click) == 0x100 ? -1 : 1);
    }
    if (input->wheel != 0 && input->hover >= 0 &&
        LOK_HIT_KIND(input->hover) != LOK_HIT_BACK)
        return lok_settings_step(shell, settings, input->wheel < 0 ? 1 : -1);
    if (step != 0) {
        shell->settings_cursor =
            lok_wrap(shell->settings_cursor + step, LOK_SETTING_ROW_COUNT);
        return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_CURSOR,
                          0u);
    }
    if (input->left) return lok_settings_step(shell, settings, -1);
    if (input->right || input->confirm)
        return lok_settings_step(shell, settings, 1);
    return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_NONE, 0u);
}

static lok_shell_result lok_handle_info(lok_shell *shell,
                                        const lok_menu_input *input)
{
    if (input->back || input->confirm || input->click == LOK_HIT_BACK) {
        shell->screen = shell->back_screen;
        return lok_result(shell->screen == LOK_SHELL_PLAYING ?
                          LOK_SHELL_ACTION_RESUME : LOK_SHELL_ACTION_NONE,
                          LOK_SHELL_SOUND_CANCEL, 0u);
    }
    return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_NONE, 0u);
}

static lok_shell_result lok_pause_confirm(lok_shell *shell)
{
    switch ((lok_pause_item)shell->pause_cursor) {
    case LOK_PAUSE_RESUME:
        shell->screen = LOK_SHELL_PLAYING;
        return lok_result(LOK_SHELL_ACTION_RESUME, LOK_SHELL_SOUND_CANCEL,
                          0u);
    case LOK_PAUSE_SAVE:
        return lok_result(LOK_SHELL_ACTION_SAVE, LOK_SHELL_SOUND_NONE, 0u);
    case LOK_PAUSE_MAP:
        shell->screen = LOK_SHELL_PLAYING;
        return lok_result(LOK_SHELL_ACTION_OPEN_MAP, LOK_SHELL_SOUND_NONE,
                          0u);
    case LOK_PAUSE_SETTINGS:
        shell->back_screen = LOK_SHELL_PAUSE;
        shell->settings_cursor = 0;
        shell->screen = LOK_SHELL_SETTINGS;
        break;
    case LOK_PAUSE_CONTROLS:
        shell->back_screen = LOK_SHELL_PAUSE;
        shell->screen = LOK_SHELL_CONTROLS;
        break;
    case LOK_PAUSE_QUIT_TITLE:
        lok_open_confirm(shell, LOK_CONFIRM_QUIT_TO_TITLE, 0u);
        break;
    case LOK_PAUSE_SAVE_QUIT:
        return lok_result(LOK_SHELL_ACTION_SAVE_AND_QUIT,
                          LOK_SHELL_SOUND_CONFIRM, 0u);
    case LOK_PAUSE_ITEM_COUNT:
    default:
        break;
    }
    return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_CONFIRM, 0u);
}

static lok_shell_result lok_handle_pause(lok_shell *shell,
                                         const lok_menu_input *input)
{
    int step = lok_vertical(input);
    if (input->hover >= 0 && LOK_HIT_KIND(input->hover) == 0 &&
        LOK_HIT_INDEX(input->hover) < LOK_PAUSE_ITEM_COUNT &&
        shell->pause_cursor != LOK_HIT_INDEX(input->hover)) {
        shell->pause_cursor = LOK_HIT_INDEX(input->hover);
        if (input->click < 0)
            return lok_result(LOK_SHELL_ACTION_NONE,
                              LOK_SHELL_SOUND_CURSOR, 0u);
    }
    if (input->click >= 0 && LOK_HIT_KIND(input->click) == 0 &&
        LOK_HIT_INDEX(input->click) < LOK_PAUSE_ITEM_COUNT) {
        shell->pause_cursor = LOK_HIT_INDEX(input->click);
        return lok_pause_confirm(shell);
    }
    if (input->back) {
        shell->screen = LOK_SHELL_PLAYING;
        return lok_result(LOK_SHELL_ACTION_RESUME, LOK_SHELL_SOUND_CANCEL,
                          0u);
    }
    if (step != 0) {
        shell->pause_cursor =
            lok_wrap(shell->pause_cursor + step, LOK_PAUSE_ITEM_COUNT);
        return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_CURSOR,
                          0u);
    }
    if (input->confirm) return lok_pause_confirm(shell);
    return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_NONE, 0u);
}

static lok_shell_result lok_confirm_choose(lok_shell *shell, bool yes)
{
    lok_confirm_kind kind = shell->confirm;
    unsigned int slot = shell->confirm_slot;
    shell->screen = shell->confirm_return;
    shell->confirm = LOK_CONFIRM_NONE;
    if (!yes)
        return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_CANCEL,
                          0u);
    switch (kind) {
    case LOK_CONFIRM_OVERWRITE_SLOT:
        return lok_result(LOK_SHELL_ACTION_NEW_GAME,
                          LOK_SHELL_SOUND_CONFIRM, slot);
    case LOK_CONFIRM_QUIT_TO_TITLE:
        return lok_result(LOK_SHELL_ACTION_QUIT_TO_TITLE,
                          LOK_SHELL_SOUND_CONFIRM, 0u);
    case LOK_CONFIRM_QUIT_GAME:
        return lok_result(LOK_SHELL_ACTION_QUIT, LOK_SHELL_SOUND_CONFIRM,
                          0u);
    case LOK_CONFIRM_NONE:
    default:
        return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_NONE, 0u);
    }
}

static lok_shell_result lok_handle_confirm(lok_shell *shell,
                                           const lok_menu_input *input)
{
    if (input->hover >= 0 && LOK_HIT_KIND(input->hover) == 0 &&
        LOK_HIT_INDEX(input->hover) < 2 &&
        shell->confirm_cursor != LOK_HIT_INDEX(input->hover)) {
        shell->confirm_cursor = LOK_HIT_INDEX(input->hover);
        if (input->click < 0)
            return lok_result(LOK_SHELL_ACTION_NONE,
                              LOK_SHELL_SOUND_CURSOR, 0u);
    }
    if (input->click >= 0 && LOK_HIT_KIND(input->click) == 0 &&
        LOK_HIT_INDEX(input->click) < 2)
        return lok_confirm_choose(shell, LOK_HIT_INDEX(input->click) == 0);
    if (input->back) return lok_confirm_choose(shell, false);
    if (input->left || input->right || input->up || input->down) {
        shell->confirm_cursor = shell->confirm_cursor == 0 ? 1 : 0;
        return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_CURSOR,
                          0u);
    }
    if (input->confirm)
        return lok_confirm_choose(shell, shell->confirm_cursor == 0);
    return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_NONE, 0u);
}

lok_shell_result lok_shell_handle(lok_shell *shell, lok_settings *settings,
                                  const lok_menu_input *input)
{
    if (shell == NULL || settings == NULL || input == NULL)
        return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_NONE, 0u);
    if (input->any || input->click >= 0) shell->idle_seconds = 0.0f;
    switch (shell->screen) {
    case LOK_SHELL_TITLE: return lok_handle_title(shell, input);
    case LOK_SHELL_SLOTS: return lok_handle_slots(shell, input);
    case LOK_SHELL_SETTINGS:
        return lok_handle_settings(shell, settings, input);
    case LOK_SHELL_CONTROLS:
    case LOK_SHELL_RECORDS:
        return lok_handle_info(shell, input);
    case LOK_SHELL_PAUSE: return lok_handle_pause(shell, input);
    case LOK_SHELL_CONFIRM: return lok_handle_confirm(shell, input);
    case LOK_SHELL_PLAYING:
    case LOK_SHELL_SCREEN_COUNT:
    default:
        return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_NONE, 0u);
    }
}

lok_shell_result lok_shell_tick(lok_shell *shell, float seconds)
{
    if (shell == NULL || !(seconds > 0.0f))
        return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_NONE, 0u);
    shell->clock += seconds;
    if (shell->clock > 3600.0f) shell->clock -= 3600.0f;
    if (shell->message_timer > 0.0f) {
        shell->message_timer -= seconds;
        if (shell->message_timer <= 0.0f) {
            shell->message_timer = 0.0f;
            shell->message[0] = '\0';
        }
    }
    if (shell->screen == LOK_SHELL_TITLE) {
        shell->idle_seconds += seconds;
        if (shell->idle_seconds >= LOK_SHELL_DEMO_IDLE_SECONDS) {
            shell->idle_seconds = 0.0f;
            return lok_result(LOK_SHELL_ACTION_START_DEMO,
                              LOK_SHELL_SOUND_NONE, 0u);
        }
    } else {
        shell->idle_seconds = 0.0f;
    }
    return lok_result(LOK_SHELL_ACTION_NONE, LOK_SHELL_SOUND_NONE, 0u);
}

static int lok_count_bits(const uint64_t *words, size_t word_count)
{
    size_t index;
    int count = 0;
    for (index = 0u; index < word_count; ++index) {
        uint64_t word = words[index];
        while (word != 0u) {
            word &= word - 1u;
            count += 1;
        }
    }
    return count;
}

void lok_slot_summary_from_game(lok_slot_summary *summary,
                                const lok_game *game)
{
    static const uint64_t beacons[] = {
        LOK_WORLD_FLAG_COLD_SPARK_CLEARED, LOK_WORLD_FLAG_LEAF_SIGIL,
        LOK_WORLD_FLAG_WAVE_SIGIL, LOK_WORLD_FLAG_PEAK_SIGIL,
        LOK_WORLD_FLAG_RAIL_CORE, LOK_WORLD_FLAG_CROWN_CORE,
    };
    const lok_world_room *room;
    size_t index;
    int tool;
    int rooms_total;
    int pickups_total;
    int story_bits;
    int pickups;
    if (summary == NULL) return;
    (void)memset(summary, 0, sizeof *summary);
    if (game == NULL) return;
    summary->exists = true;
    summary->play_ticks = game->play_time_ticks;
    for (index = 0u; index < sizeof beacons / sizeof beacons[0]; ++index)
        if ((game->world_flags & beacons[index]) != 0u)
            summary->beacons += 1;
    for (tool = 0; tool < LOK_TOOL_COUNT; ++tool)
        if (lok_game_tool_unlocked(game, (lok_tool)tool))
            summary->tools += 1;
    summary->maximum_vitality = game->maximum_vitality;
    summary->sparks = game->sparks;
    summary->rooms_visited =
        lok_count_bits(game->visited_rooms, LOK_WORLD_ROOM_WORDS);
    summary->bosses = summary->beacons -
                      ((game->world_flags &
                        LOK_WORLD_FLAG_COLD_SPARK_CLEARED) != 0u ? 1 : 0) +
                      ((game->world_flags &
                        LOK_WORLD_FLAG_SOVEREIGN_DEFEATED) != 0u ? 1 : 0);
    for (index = 0u; index < LOK_MINIGAME_COUNT - 1; ++index)
        summary->records[index] = game->minigame_records[index];
    rooms_total = (int)lok_world_room_count;
    pickups_total = (int)lok_world_pickup_count;
    pickups = lok_count_bits(game->collected_pickups,
                             LOK_WORLD_PICKUP_WORDS);
    story_bits = lok_count_bits(
        &(uint64_t){(uint64_t)game->story_events}, 1u);
    summary->completion_percent =
        (rooms_total > 0 ? summary->rooms_visited * 40 / rooms_total : 0) +
        (pickups_total > 0 ? pickups * 30 / pickups_total : 0) +
        story_bits * 30 / 11;
    if (summary->completion_percent > 100) summary->completion_percent = 100;
    room = lok_world_room_at(game->current_room);
    if (room != NULL)
        lok_world_room_display_name(room, summary->area,
                                    sizeof summary->area);
}
