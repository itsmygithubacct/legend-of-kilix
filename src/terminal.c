#include "legend_of_kilix.h"

#include "kitty_terminal_session.h"

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

/* A terminal that is still opening its tab can answer the graphics probe
 * late: give it longer, then probe once more, so a late reply still counts
 * instead of ending the game before it starts. */
static int start_terminal(kittyts_session *session, int input_fd,
                          int output_fd, const kittyts_options *options)
{
    kittyts_options patient = *options;
    if (patient.framebuffer.probe_timeout_ms < 3000)
        patient.framebuffer.probe_timeout_ms = 3000;
    if (kittyts_start(session, input_fd, output_fd, &patient) == 0) return 0;
    if (errno != ENOTSUP) return -1;
    return kittyts_start(session, input_fd, output_fd, &patient);
}

static kittyts_session lok_session;
static bool lok_session_initialized;
static bool lok_session_active;
static uint32_t lok_last_movement_key;

/* Requested before start: frame cap and transport from the settings. */
static int lok_config_max_width;
static int lok_config_max_height;
static lok_transport_setting lok_config_transport = LOK_TRANSPORT_AUTO;

/* Pointer state, in framebuffer pixels. */
static int lok_pointer_x = -1;
static int lok_pointer_y = -1;

/* Gamepad: Linux joystick devices, polled alongside the terminal. */
static kittyin_gamepads lok_gamepads;
static bool lok_gamepads_ready;
static int16_t lok_pad_axes[8];
static bool lok_pad_buttons[16];
#define LOK_PAD_DEAD_ZONE 12000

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
        getenv("KILIX_MAX_W"),
        lok_config_max_width > 0 ? lok_config_max_width : 1600, 640);
    options.framebuffer.max_height = lok_parse_dimension(
        getenv("KILIX_MAX_H"),
        lok_config_max_height > 0 ? lok_config_max_height : 1000, 400);
    options.framebuffer.probe_graphics = getenv("KILIX_SKIP_PROBE") == NULL;
    /* The KITTYFB_TRANSPORT environment variable still wins in the SDK. */
    if (lok_config_transport == LOK_TRANSPORT_SHARED_MEMORY)
        options.framebuffer.transport = KITTYFB_TRANSPORT_SHM;
    else if (lok_config_transport == LOK_TRANSPORT_INLINE)
        options.framebuffer.transport = KITTYFB_TRANSPORT_INLINE;
    options.mouse_tracking = getenv("LOK_NO_MOUSE") != NULL ?
                             KITTYIN_MOUSE_TRACKING_OFF :
                             KITTYIN_MOUSE_TRACKING_MOTION;
    options.pixel_mouse = true;

    if (start_terminal(&lok_session, STDIN_FILENO, STDOUT_FILENO, &options) !=
        0) {
        return false;
    }
    lok_session_active = true;
    lok_load_bindings();
    lok_last_movement_key = KITTYKB_KEY_NONE;
    lok_pointer_x = -1;
    lok_pointer_y = -1;
    if (!lok_gamepads_ready && getenv("LOK_NO_GAMEPAD") == NULL) {
        kittyin_gamepads_init(&lok_gamepads);
        lok_gamepads_ready = true;
    }
    (void)memset(lok_pad_axes, 0, sizeof lok_pad_axes);
    (void)memset(lok_pad_buttons, 0, sizeof lok_pad_buttons);
    *width = kittyts_width(&lok_session);
    *height = kittyts_height(&lok_session);
    return true;
}

void lok_terminal_configure(int max_width, int max_height,
                            lok_transport_setting transport)
{
    lok_config_max_width = max_width;
    lok_config_max_height = max_height;
    lok_config_transport = transport;
}

void lok_terminal_stop(void)
{
    if (lok_session_active) {
        kittyts_stop(&lok_session);
        lok_session_active = false;
    }
    if (lok_gamepads_ready) {
        kittyin_gamepads_close(&lok_gamepads);
        lok_gamepads_ready = false;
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

/*
 * The framebuffer is drawn at its native pixel size and centred on the cell
 * grid by kitty-framebuffer; mouse reports are window pixels. Recompute the
 * same centring here to translate. (SDK-CHANGES.md proposes exporting it.)
 */
static void lok_pointer_origin(int *origin_x, int *origin_y)
{
    struct winsize window;
    int cell_width = kittyts_cell_width(&lok_session);
    int cell_height = kittyts_cell_height(&lok_session);
    int width = kittyts_width(&lok_session);
    int height = kittyts_height(&lok_session);
    int columns = 80;
    int rows = 24;
    int image_columns;
    int image_rows;
    int origin_column;
    int origin_row;
    *origin_x = 0;
    *origin_y = 0;
    if (cell_width <= 0 || cell_height <= 0) return;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &window) == 0 &&
        window.ws_col > 0 && window.ws_row > 0) {
        columns = (int)window.ws_col;
        rows = (int)window.ws_row;
    }
    rows = rows > 1 ? rows - 1 : 1;
    image_columns = (width + cell_width - 1) / cell_width;
    image_rows = (height + cell_height - 1) / cell_height;
    origin_column = 1 + (columns - image_columns) / 2;
    origin_row = 1 + (rows - image_rows) / 2;
    if (origin_column < 1) origin_column = 1;
    if (origin_row < 1) origin_row = 1;
    *origin_x = (origin_column - 1) * cell_width;
    *origin_y = (origin_row - 1) * cell_height;
}

static void lok_apply_mouse(lok_input *input, const kittyin_mouse_event *mouse)
{
    int origin_x;
    int origin_y;
    int x = mouse->x;
    int y = mouse->y;
    if (!mouse->pixel_coordinates) {
        x = x * kittyts_cell_width(&lok_session) +
            kittyts_cell_width(&lok_session) / 2;
        y = y * kittyts_cell_height(&lok_session) +
            kittyts_cell_height(&lok_session) / 2;
    }
    lok_pointer_origin(&origin_x, &origin_y);
    x -= origin_x;
    y -= origin_y;
    if (x != lok_pointer_x || y != lok_pointer_y) input->pointer_moved = true;
    lok_pointer_x = x;
    lok_pointer_y = y;
    switch ((kittyin_mouse_action)mouse->action) {
    case KITTYIN_MOUSE_PRESS:
        input->any_pressed = true;
        if (mouse->button == 1u) input->click_left = true;
        else if (mouse->button == 2u) input->click_middle = true;
        else if (mouse->button == 3u) input->click_right = true;
        break;
    case KITTYIN_MOUSE_WHEEL:
        input->any_pressed = true;
        if (mouse->wheel_y < 0) input->wheel -= 1;
        else if (mouse->wheel_y > 0) input->wheel += 1;
        break;
    case KITTYIN_MOUSE_RELEASE:
    case KITTYIN_MOUSE_MOVE:
    default:
        break;
    }
}

static void lok_apply_key(lok_input *input, const kittykb_event *event,
                          bool *quit_requested)
{
    uint32_t movement_key = lok_normalize_movement_key(event->key);
    if (movement_key != KITTYKB_KEY_NONE &&
        event->action != KITTYKB_ACTION_RELEASE) {
        lok_last_movement_key = movement_key;
    }
    if (event->action != KITTYKB_ACTION_PRESS) {
        /* Held arrows repeat menu steps, which long lists need. */
        if (event->action == KITTYKB_ACTION_REPEAT) {
            if (event->key == KITTYKB_KEY_UP) input->menu_up_pressed = true;
            else if (event->key == KITTYKB_KEY_DOWN)
                input->menu_down_pressed = true;
            else if (event->key == KITTYKB_KEY_LEFT)
                input->menu_left_pressed = true;
            else if (event->key == KITTYKB_KEY_RIGHT)
                input->menu_right_pressed = true;
        }
        return;
    }
    input->any_pressed = true;
    if (lok_binding_matches(event->key, lok_bindings.quit)) {
        *quit_requested = true;
    } else if (event->key == KITTYKB_KEY_ESCAPE) {
        input->cinematic_cancel_pressed = true;
    } else if (event->key == KITTYKB_KEY_UP ||
               lok_binding_matches(event->key, lok_bindings.up)) {
        input->menu_up_pressed = true;
    } else if (event->key == KITTYKB_KEY_DOWN ||
               lok_binding_matches(event->key, lok_bindings.down)) {
        input->menu_down_pressed = true;
    } else if (lok_binding_matches(event->key, lok_bindings.attack) ||
               event->key == (uint32_t)' ') {
        input->attack_pressed = true;
        input->cinematic_confirm_pressed = true;
    } else if (event->key == KITTYKB_KEY_ENTER ||
               event->key == KITTYKB_KEY_KP_ENTER ||
               lok_binding_matches(event->key, lok_bindings.interact)) {
        input->cinematic_confirm_pressed = true;
        input->interact_pressed = true;
    } else if (event->key == KITTYKB_KEY_RIGHT ||
               lok_binding_matches(event->key, lok_bindings.right)) {
        if (event->key == KITTYKB_KEY_RIGHT)
            input->cinematic_confirm_pressed = true;
        input->menu_right_pressed = true;
    } else if (event->key == KITTYKB_KEY_LEFT ||
               lok_binding_matches(event->key, lok_bindings.left)) {
        if (event->key == KITTYKB_KEY_LEFT)
            input->cinematic_previous_pressed = true;
        input->menu_left_pressed = true;
    } else if (lok_binding_matches(event->key, lok_bindings.tool)) {
        input->tool_pressed = true;
    } else if (lok_binding_matches(event->key, lok_bindings.help) ||
               event->key == (uint32_t)'?') {
        input->help_pressed = true;
    } else if (lok_binding_matches(event->key, lok_bindings.gallery)) {
        input->cinematic_gallery_pressed = true;
    } else if (lok_binding_matches(event->key, lok_bindings.map)) {
        input->cinematic_motion_pressed = true;
        input->map_pressed = true;
    } else if (lok_binding_matches(event->key, lok_bindings.pause)) {
        input->pause_pressed = true;
    } else if (event->key == KITTYKB_KEY_TAB ||
               lok_binding_matches(event->key, lok_bindings.inventory)) {
        input->inventory_pressed = true;
    } else if (lok_binding_matches(event->key, lok_bindings.mute)) {
        input->mute_pressed = true;
    } else if (event->key == (uint32_t)'[') {
        input->tool_previous_pressed = true;
    } else if (event->key == (uint32_t)']') {
        input->tool_next_pressed = true;
    }
}

/*
 * Linux js numbering as reported by the common xpad-style drivers:
 * buttons A B X Y LB RB BACK START, axes LX LY LT RX RY RT DPADX DPADY.
 */
static void lok_apply_gamepad_button(lok_input *input, uint8_t button)
{
    input->any_pressed = true;
    switch (button) {
    case 0u: /* A */
        input->attack_pressed = true;
        input->cinematic_confirm_pressed = true;
        break;
    case 1u: /* B */
        input->back_pressed = true;
        break;
    case 2u: /* X */
        input->tool_pressed = true;
        break;
    case 3u: /* Y */
        input->inventory_pressed = true;
        break;
    case 4u:
        input->tool_previous_pressed = true;
        break;
    case 5u:
        input->tool_next_pressed = true;
        break;
    case 6u: /* BACK / SELECT */
        input->map_pressed = true;
        break;
    case 7u: /* START */
        input->pause_pressed = true;
        break;
    default:
        break;
    }
}

static void lok_poll_gamepads(lok_input *input)
{
    kittyin_gamepad_event event;
    struct timespec now;
    int64_t now_ms;
    if (!lok_gamepads_ready) return;
    (void)clock_gettime(CLOCK_MONOTONIC, &now);
    now_ms = (int64_t)now.tv_sec * 1000 + (int64_t)(now.tv_nsec / 1000000);
    kittyin_gamepads_poll(&lok_gamepads, now_ms);
    while (kittyin_gamepads_next(&lok_gamepads, &event)) {
        if (event.initial) continue;
        if (event.kind == KITTYIN_GAMEPAD_BUTTON && event.control < 16u) {
            bool down = event.value != 0;
            if (down && !lok_pad_buttons[event.control])
                lok_apply_gamepad_button(input, event.control);
            lok_pad_buttons[event.control] = down;
        } else if (event.kind == KITTYIN_GAMEPAD_AXIS &&
                   event.control < 8u) {
            int16_t before = lok_pad_axes[event.control];
            int16_t after = event.value;
            bool was_neg = before < -LOK_PAD_DEAD_ZONE;
            bool was_pos = before > LOK_PAD_DEAD_ZONE;
            bool is_neg = after < -LOK_PAD_DEAD_ZONE;
            bool is_pos = after > LOK_PAD_DEAD_ZONE;
            lok_pad_axes[event.control] = after;
            /* Stick and d-pad edges drive menus like arrow presses. */
            if (event.control == 1u || event.control == 7u) {
                if (is_neg && !was_neg) {
                    input->menu_up_pressed = true;
                    input->any_pressed = true;
                }
                if (is_pos && !was_pos) {
                    input->menu_down_pressed = true;
                    input->any_pressed = true;
                }
            } else if (event.control == 0u || event.control == 6u) {
                if (is_neg && !was_neg) {
                    input->menu_left_pressed = true;
                    input->cinematic_previous_pressed = true;
                    input->any_pressed = true;
                }
                if (is_pos && !was_pos) {
                    input->menu_right_pressed = true;
                    input->any_pressed = true;
                }
            } else if (event.control == 2u || event.control == 5u) {
                /* Triggers: tool cycling for pads without bumpers. */
                if (is_pos && !was_pos) {
                    if (event.control == 2u)
                        input->tool_previous_pressed = true;
                    else
                        input->tool_next_pressed = true;
                }
            }
        }
    }
}

static void lok_gamepad_movement(lok_input *input)
{
    int x = lok_pad_axes[6] != 0 ? lok_pad_axes[6] : lok_pad_axes[0];
    int y = lok_pad_axes[7] != 0 ? lok_pad_axes[7] : lok_pad_axes[1];
    int ax = x < 0 ? -x : x;
    int ay = y < 0 ? -y : y;
    if (input->move_x != 0 || input->move_y != 0) return;
    /* One axis at a time, like the keyboard: the stronger one wins. */
    if (ax > LOK_PAD_DEAD_ZONE && ax >= ay) input->move_x = x < 0 ? -1 : 1;
    else if (ay > LOK_PAD_DEAD_ZONE) input->move_y = y < 0 ? -1 : 1;
}

bool lok_terminal_poll(lok_input *input, bool *quit_requested)
{
    kittyin_event event;

    if (!lok_session_active || input == NULL || quit_requested == NULL) {
        errno = EINVAL;
        return false;
    }
    (void)memset(input, 0, sizeof *input);
    if (kittyts_read_input(&lok_session) < 0 && errno != EAGAIN &&
        errno != EWOULDBLOCK) {
        return false;
    }

    while (kittyts_next_event(&lok_session, &event)) {
        if (event.kind == KITTYIN_EVENT_KEY)
            lok_apply_key(input, &event.data.key, quit_requested);
        else if (event.kind == KITTYIN_EVENT_MOUSE)
            lok_apply_mouse(input, &event.data.mouse);
    }
    lok_poll_gamepads(input);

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
    lok_gamepad_movement(input);
    input->cinematic_skip_held =
        lok_binding_down(lok_bindings.skip) || lok_pad_buttons[3];
    input->pointer_valid = lok_pointer_x >= 0 && lok_pointer_y >= 0;
    input->pointer_x = lok_pointer_x;
    input->pointer_y = lok_pointer_y;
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
