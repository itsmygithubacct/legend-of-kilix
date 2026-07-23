#ifndef LEGEND_OF_KILIX_H
#define LEGEND_OF_KILIX_H

#include "kilix_game_kit.h"
#include "kilix_top_down.h"
#include "kilix_world.h"
#include "kilix_world_top_down.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LOK_ROOM_WIDTH 512
#define LOK_ROOM_HEIGHT 352
#define LOK_TILE_SIZE 32
#define LOK_ROOM_COLUMNS 16
#define LOK_ROOM_ROWS 11
#define LOK_WORLD_COLUMNS 16
#define LOK_WORLD_ROWS 8
#define LOK_SIMULATION_HZ 60
#define LOK_PRESENTATION_HZ 30
#define LOK_TICK_SECONDS (1.0f / 60.0f)
#define LOK_RIFLE_BUTT_ANIMATION_SECONDS 0.44f
#define LOK_RIFLE_FIRE_ANIMATION_SECONDS 0.385f
#define LOK_HURT_ANIMATION_SECONDS 0.20f

struct lok_runtime_assets;

typedef enum lok_direction {
    LOK_DIRECTION_DOWN = 0,
    LOK_DIRECTION_LEFT = 1,
    LOK_DIRECTION_RIGHT = 2,
    LOK_DIRECTION_UP = 3
} lok_direction;

typedef enum lok_attack_kind {
    LOK_ATTACK_NONE = 0,
    LOK_ATTACK_RIFLE_BUTT = 1,
    LOK_ATTACK_LASER = 2
} lok_attack_kind;

typedef enum lok_audio_cue {
    LOK_AUDIO_RIFLE_BUTT = 0,
    LOK_AUDIO_LASER,
    LOK_AUDIO_HURT,
    LOK_AUDIO_EMITTER,
    LOK_AUDIO_REFILL,
    LOK_AUDIO_CUE_COUNT
} lok_audio_cue;

typedef struct lok_audio {
    kilix_game_audio runtime;
} lok_audio;

typedef struct lok_input {
    int move_x;
    int move_y;
    bool attack_pressed;
    bool toggle_emitter_pressed;
    bool damage_pressed;
    bool refill_pressed;
} lok_input;

typedef struct lok_laser {
    float x;
    float y;
    float velocity_x;
    float velocity_y;
    bool active;
} lok_laser;

typedef struct lok_game {
    float player_x;
    float player_y;
    int vitality;
    int maximum_vitality;
    int rifle_charge;
    int maximum_rifle_charge;
    lok_direction facing;
    lok_attack_kind last_attack;
    float attack_cooldown;
    float rifle_butt_timer;
    float muzzle_flash_timer;
    float attack_animation_timer;
    float hurt_animation_timer;
    bool player_moving;
    bool beam_emitter_unlocked;
    lok_laser laser;
    uint64_t simulation_tick;
} lok_game;

typedef struct lok_renderer {
    ki_td_soft_renderer backend;
    ki_td_view world_view;
    int width;
    int height;
    int hud_height;
    struct lok_runtime_assets *assets;
    char asset_error[256];
} lok_renderer;

void lok_game_init(lok_game *game);
void lok_game_update(lok_game *game, const lok_input *input, float seconds);
lok_attack_kind lok_game_try_attack(lok_game *game);
void lok_game_toggle_emitter(lok_game *game);
void lok_game_toggle_demo_damage(lok_game *game);
void lok_game_refill(lok_game *game);
bool lok_game_validate(const lok_game *game, char *error, size_t error_size);

bool lok_audio_init(lok_audio *audio, bool live);
void lok_audio_play(lok_audio *audio, lok_audio_cue cue);
void lok_audio_update(lok_audio *audio, float seconds);
void lok_audio_shutdown(lok_audio *audio);
bool lok_audio_selftest(size_t *loaded_cues, size_t *loaded_variants);

bool lok_renderer_init(lok_renderer *renderer, int width, int height);
bool lok_renderer_resize(lok_renderer *renderer, int width, int height);
void lok_renderer_destroy(lok_renderer *renderer);
bool lok_renderer_assets_ready(const lok_renderer *renderer);
const char *lok_renderer_asset_error(const lok_renderer *renderer);
void lok_render_frame(lok_renderer *renderer, const lok_game *game);
const uint8_t *lok_renderer_pixels(lok_renderer *renderer);
size_t lok_renderer_pixel_count(const lok_renderer *renderer);
uint64_t lok_renderer_hash(lok_renderer *renderer);
bool lok_renderer_write_ppm(lok_renderer *renderer, const char *path);

bool lok_terminal_start(int *width, int *height);
void lok_terminal_stop(void);
void lok_terminal_emergency_restore(void);
bool lok_terminal_poll(lok_input *input, bool *quit_requested);
bool lok_terminal_check_resize(int *width, int *height);
bool lok_terminal_present(const uint8_t *rgba, int width, int height);

#endif
