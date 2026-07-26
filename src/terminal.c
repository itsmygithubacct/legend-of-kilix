#include "legend_of_kilix.h"

#include "kitty_terminal_session.h"

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static kittyts_session lok_session;
static bool lok_session_initialized;
static bool lok_session_active;
static uint32_t lok_last_movement_key;

typedef struct lok_key_bindings {
    uint32_t up;
    uint32_t down;
    uint32_t left;
    uint32_t right;
    uint32_t attack;
    uint32_t interact;
    uint32_t tool;
    uint32_t help;
    uint32_t gallery;
    uint32_t map;
    uint32_t pause;
    uint32_t inventory;
    uint32_t mute;
    uint32_t quit;
    uint32_t skip;
} lok_key_bindings;

static lok_key_bindings lok_bindings;

static uint32_t lok_binding_value(const char *name, uint32_t fallback)
{
    const char *value = getenv(name);
    unsigned char byte;
    if (value == NULL || value[0] == '\0' || value[1] != '\0')
        return fallback;
    byte = (unsigned char)value[0];
    return isgraph(byte) ? (uint32_t)byte : fallback;
}

static void lok_load_bindings(void)
{
    lok_bindings = (lok_key_bindings){
        (uint32_t)'w', (uint32_t)'s',
        (uint32_t)'a', (uint32_t)'d',
        (uint32_t)'z', (uint32_t)'x',
        (uint32_t)'e', (uint32_t)'h',
        (uint32_t)'c', (uint32_t)'m',
        (uint32_t)'p', (uint32_t)'i',
        (uint32_t)'v', (uint32_t)'q',
        (uint32_t)'s',
    };
    lok_bindings.up =
        lok_binding_value("LOK_BIND_UP", lok_bindings.up);
    lok_bindings.down =
        lok_binding_value("LOK_BIND_DOWN", lok_bindings.down);
    lok_bindings.left =
        lok_binding_value("LOK_BIND_LEFT", lok_bindings.left);
    lok_bindings.right =
        lok_binding_value("LOK_BIND_RIGHT", lok_bindings.right);
    lok_bindings.attack =
        lok_binding_value("LOK_BIND_ATTACK", lok_bindings.attack);
    lok_bindings.interact =
        lok_binding_value("LOK_BIND_INTERACT", lok_bindings.interact);
    lok_bindings.tool =
        lok_binding_value("LOK_BIND_TOOL", lok_bindings.tool);
    lok_bindings.help =
        lok_binding_value("LOK_BIND_HELP", lok_bindings.help);
    lok_bindings.gallery =
        lok_binding_value("LOK_BIND_GALLERY", lok_bindings.gallery);
    lok_bindings.map =
        lok_binding_value("LOK_BIND_MAP", lok_bindings.map);
    lok_bindings.pause =
        lok_binding_value("LOK_BIND_PAUSE", lok_bindings.pause);
    lok_bindings.inventory =
        lok_binding_value("LOK_BIND_INVENTORY", lok_bindings.inventory);
    lok_bindings.mute =
        lok_binding_value("LOK_BIND_MUTE", lok_bindings.mute);
    lok_bindings.quit =
        lok_binding_value("LOK_BIND_QUIT", lok_bindings.quit);
    lok_bindings.skip =
        lok_binding_value("LOK_BIND_SKIP", lok_bindings.skip);
}

static bool lok_binding_matches(uint32_t key, uint32_t binding)
{
    if (key == binding) return true;
    if (binding <= UINT32_C(0x7f) &&
        isalpha((unsigned char)binding))
        return key == (uint32_t)tolower((unsigned char)binding) ||
               key == (uint32_t)toupper((unsigned char)binding);
    return false;
}

static bool lok_binding_down(uint32_t binding)
{
    if (kittyts_key_down(&lok_session, binding)) return true;
    if (binding <= UINT32_C(0x7f) &&
        isalpha((unsigned char)binding))
        return kittyts_key_down(
                   &lok_session,
                   (uint32_t)tolower((unsigned char)binding)) ||
               kittyts_key_down(
                   &lok_session,
                   (uint32_t)toupper((unsigned char)binding));
    return false;
}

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
    lok_load_bindings();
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

static bool lok_movement_key_is_down(uint32_t key)
{
    switch (key) {
    case KITTYKB_KEY_UP:
        return kittyts_key_down(&lok_session, KITTYKB_KEY_UP) ||
               lok_binding_down(lok_bindings.up);
    case KITTYKB_KEY_DOWN:
        return kittyts_key_down(&lok_session, KITTYKB_KEY_DOWN) ||
               lok_binding_down(lok_bindings.down);
    case KITTYKB_KEY_LEFT:
        return kittyts_key_down(&lok_session, KITTYKB_KEY_LEFT) ||
               lok_binding_down(lok_bindings.left);
    case KITTYKB_KEY_RIGHT:
        return kittyts_key_down(&lok_session, KITTYKB_KEY_RIGHT) ||
               lok_binding_down(lok_bindings.right);
    default:
        return kittyts_key_down(&lok_session, key);
    }
}

static uint32_t lok_normalize_movement_key(uint32_t key)
{
    if (lok_binding_matches(key, lok_bindings.up)) {
        return KITTYKB_KEY_UP;
    }
    if (lok_binding_matches(key, lok_bindings.down)) {
        return KITTYKB_KEY_DOWN;
    }
    if (lok_binding_matches(key, lok_bindings.left)) {
        return KITTYKB_KEY_LEFT;
    }
    if (lok_binding_matches(key, lok_bindings.right)) {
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
        if (lok_binding_matches(event.key, lok_bindings.quit)) {
            *quit_requested = true;
        } else if (event.key == KITTYKB_KEY_ESCAPE) {
            input->cinematic_cancel_pressed = true;
        } else if (event.key == KITTYKB_KEY_UP ||
                   lok_binding_matches(
                       event.key, lok_bindings.up)) {
            input->menu_up_pressed = true;
        } else if (event.key == KITTYKB_KEY_DOWN ||
                   lok_binding_matches(
                       event.key, lok_bindings.down)) {
            input->menu_down_pressed = true;
        } else if (lok_binding_matches(
                       event.key, lok_bindings.attack) ||
                   event.key == (uint32_t)' ') {
            input->attack_pressed = true;
            input->cinematic_confirm_pressed = true;
        } else if (event.key == KITTYKB_KEY_ENTER ||
                   event.key == KITTYKB_KEY_KP_ENTER ||
                   lok_binding_matches(
                       event.key, lok_bindings.interact)) {
            input->cinematic_confirm_pressed = true;
            input->interact_pressed = true;
        } else if (event.key == KITTYKB_KEY_RIGHT) {
            input->cinematic_confirm_pressed = true;
        } else if (event.key == KITTYKB_KEY_LEFT) {
            input->cinematic_previous_pressed = true;
        } else if (lok_binding_matches(
                       event.key, lok_bindings.tool)) {
            input->tool_pressed = true;
        } else if (lok_binding_matches(
                       event.key, lok_bindings.help) ||
                   event.key == (uint32_t)'?') {
            input->help_pressed = true;
        } else if (lok_binding_matches(
                       event.key, lok_bindings.gallery)) {
            input->cinematic_gallery_pressed = true;
        } else if (lok_binding_matches(
                       event.key, lok_bindings.map)) {
            input->cinematic_motion_pressed = true;
            input->map_pressed = true;
        } else if (lok_binding_matches(
                       event.key, lok_bindings.pause)) {
            input->pause_pressed = true;
        } else if (event.key == KITTYKB_KEY_TAB ||
                   lok_binding_matches(
                       event.key, lok_bindings.inventory)) {
            input->inventory_pressed = true;
        } else if (lok_binding_matches(
                       event.key, lok_bindings.mute)) {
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
        lok_binding_down(lok_bindings.skip);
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
