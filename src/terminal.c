#include "legend_of_kilix.h"

#include "kitty_terminal_session.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static kittyts_session lok_session;
static bool lok_session_initialized;
static bool lok_session_active;
static uint32_t lok_last_movement_key;

static int lok_parse_dimension(const char *value, int fallback, int minimum)
{
    char *end = NULL;
    long parsed;

    if (value == NULL || *value == '\0') {
        return fallback;
    }
    errno = 0;
    parsed = strtol(value, &end, 10);
    if (errno != 0 || end == value || *end != '\0' || parsed < minimum ||
        parsed > 10000L) {
        return fallback;
    }
    return (int)parsed;
}

bool lok_terminal_start(int *width, int *height)
{
    kittyts_options options;

    if (width == NULL || height == NULL) {
        errno = EINVAL;
        return false;
    }
    if (!lok_session_initialized) {
        kittyts_session_init(&lok_session);
        lok_session_initialized = true;
    }
    kittyts_options_init(&options);
    options.framebuffer.min_width = 640;
    options.framebuffer.min_height = 400;
    options.framebuffer.max_width = lok_parse_dimension(
        getenv("KILIX_MAX_W"), 1600, 640);
    options.framebuffer.max_height = lok_parse_dimension(
        getenv("KILIX_MAX_H"), 1000, 400);
    options.framebuffer.probe_graphics = getenv("KILIX_SKIP_PROBE") == NULL;

    if (kittyts_start(&lok_session, STDIN_FILENO, STDOUT_FILENO, &options) !=
        0) {
        return false;
    }
    lok_session_active = true;
    lok_last_movement_key = KITTYKB_KEY_NONE;
    *width = kittyts_width(&lok_session);
    *height = kittyts_height(&lok_session);
    return true;
}

void lok_terminal_stop(void)
{
    if (lok_session_active) {
        kittyts_stop(&lok_session);
        lok_session_active = false;
    }
}

void lok_terminal_emergency_restore(void)
{
    if (lok_session_active) {
        kittyts_emergency_restore(&lok_session);
        lok_session_active = false;
    }
}

static bool lok_key_is_down(uint32_t key, uint32_t alternative)
{
    return kittyts_key_down(&lok_session, key) ||
           kittyts_key_down(&lok_session, alternative);
}

static bool lok_movement_key_is_down(uint32_t key)
{
    switch (key) {
    case KITTYKB_KEY_UP:
        return lok_key_is_down(KITTYKB_KEY_UP, (uint32_t)'w');
    case KITTYKB_KEY_DOWN:
        return lok_key_is_down(KITTYKB_KEY_DOWN, (uint32_t)'s');
    case KITTYKB_KEY_LEFT:
        return lok_key_is_down(KITTYKB_KEY_LEFT, (uint32_t)'a');
    case KITTYKB_KEY_RIGHT:
        return lok_key_is_down(KITTYKB_KEY_RIGHT, (uint32_t)'d');
    default:
        return kittyts_key_down(&lok_session, key);
    }
}

static uint32_t lok_normalize_movement_key(uint32_t key)
{
    if (key == (uint32_t)'w' || key == (uint32_t)'W') {
        return KITTYKB_KEY_UP;
    }
    if (key == (uint32_t)'s' || key == (uint32_t)'S') {
        return KITTYKB_KEY_DOWN;
    }
    if (key == (uint32_t)'a' || key == (uint32_t)'A') {
        return KITTYKB_KEY_LEFT;
    }
    if (key == (uint32_t)'d' || key == (uint32_t)'D') {
        return KITTYKB_KEY_RIGHT;
    }
    if (key == KITTYKB_KEY_UP || key == KITTYKB_KEY_DOWN ||
        key == KITTYKB_KEY_LEFT || key == KITTYKB_KEY_RIGHT) {
        return key;
    }
    return KITTYKB_KEY_NONE;
}

static void lok_apply_movement_key(lok_input *input, uint32_t key)
{
    if (key == KITTYKB_KEY_UP) {
        input->move_y = -1;
    } else if (key == KITTYKB_KEY_DOWN) {
        input->move_y = 1;
    } else if (key == KITTYKB_KEY_LEFT) {
        input->move_x = -1;
    } else if (key == KITTYKB_KEY_RIGHT) {
        input->move_x = 1;
    }
}

bool lok_terminal_poll(lok_input *input, bool *quit_requested)
{
    kittykb_event event;
    uint32_t movement_key;

    if (!lok_session_active || input == NULL || quit_requested == NULL) {
        errno = EINVAL;
        return false;
    }
    (void)memset(input, 0, sizeof *input);
    if (kittyts_read_input(&lok_session) < 0 && errno != EAGAIN &&
        errno != EWOULDBLOCK) {
        return false;
    }

    while (kittyts_next_key_event(&lok_session, &event)) {
        movement_key = lok_normalize_movement_key(event.key);
        if (movement_key != KITTYKB_KEY_NONE &&
            event.action != KITTYKB_ACTION_RELEASE) {
            lok_last_movement_key = movement_key;
        }
        if (event.action != KITTYKB_ACTION_PRESS) {
            continue;
        }
        if (event.key == (uint32_t)'q' ||
            event.key == (uint32_t)'Q') {
            *quit_requested = true;
        } else if (event.key == KITTYKB_KEY_ESCAPE) {
            input->cinematic_cancel_pressed = true;
        } else if (event.key == KITTYKB_KEY_UP ||
                   event.key == (uint32_t)'w' ||
                   event.key == (uint32_t)'W') {
            input->menu_up_pressed = true;
        } else if (event.key == KITTYKB_KEY_DOWN ||
                   event.key == (uint32_t)'s' ||
                   event.key == (uint32_t)'S') {
            input->menu_down_pressed = true;
        } else if (event.key == (uint32_t)'z' ||
                   event.key == (uint32_t)'Z' ||
                   event.key == (uint32_t)' ') {
            input->attack_pressed = true;
            input->cinematic_confirm_pressed = true;
        } else if (event.key == KITTYKB_KEY_ENTER ||
                   event.key == KITTYKB_KEY_KP_ENTER) {
            input->cinematic_confirm_pressed = true;
            input->interact_pressed = true;
        } else if (event.key == KITTYKB_KEY_RIGHT) {
            input->cinematic_confirm_pressed = true;
        } else if (event.key == KITTYKB_KEY_LEFT) {
            input->cinematic_previous_pressed = true;
        } else if (event.key == (uint32_t)'e' ||
                   event.key == (uint32_t)'E') {
            input->toggle_emitter_pressed = true;
        } else if (event.key == (uint32_t)'h' ||
                   event.key == (uint32_t)'H') {
            input->damage_pressed = true;
        } else if (event.key == (uint32_t)'r' ||
                   event.key == (uint32_t)'R') {
            input->refill_pressed = true;
        } else if (event.key == (uint32_t)'c' ||
                   event.key == (uint32_t)'C') {
            input->cinematic_gallery_pressed = true;
        } else if (event.key == (uint32_t)'m' ||
                   event.key == (uint32_t)'M') {
            input->cinematic_motion_pressed = true;
            input->map_pressed = true;
        } else if (event.key == (uint32_t)'p' ||
                   event.key == (uint32_t)'P') {
            input->pause_pressed = true;
        } else if (event.key == KITTYKB_KEY_TAB ||
                   event.key == (uint32_t)'i' ||
                   event.key == (uint32_t)'I') {
            input->inventory_pressed = true;
        } else if (event.key == (uint32_t)'v' ||
                   event.key == (uint32_t)'V') {
            input->mute_pressed = true;
        }
    }

    if (lok_last_movement_key != KITTYKB_KEY_NONE &&
        lok_movement_key_is_down(lok_last_movement_key)) {
        lok_apply_movement_key(input, lok_last_movement_key);
    } else if (lok_movement_key_is_down(KITTYKB_KEY_UP)) {
        lok_apply_movement_key(input, KITTYKB_KEY_UP);
    } else if (lok_movement_key_is_down(KITTYKB_KEY_DOWN)) {
        lok_apply_movement_key(input, KITTYKB_KEY_DOWN);
    } else if (lok_movement_key_is_down(KITTYKB_KEY_LEFT)) {
        lok_apply_movement_key(input, KITTYKB_KEY_LEFT);
    } else if (lok_movement_key_is_down(KITTYKB_KEY_RIGHT)) {
        lok_apply_movement_key(input, KITTYKB_KEY_RIGHT);
    }
    input->cinematic_skip_held =
        kittyts_key_down(&lok_session, (uint32_t)'s') ||
        kittyts_key_down(&lok_session, (uint32_t)'S');
    return true;
}

bool lok_terminal_check_resize(int *width, int *height)
{
    return lok_session_active &&
           kittyts_check_resize(&lok_session, width, height);
}

bool lok_terminal_present(const uint8_t *rgba, int width, int height)
{
    return lok_session_active &&
           kittyts_present(&lok_session, rgba, width, height);
}
