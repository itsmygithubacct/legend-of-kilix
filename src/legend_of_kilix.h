#ifndef LEGEND_OF_KILIX_H
#define LEGEND_OF_KILIX_H

#include "kilix_assets.h"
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
#define LOK_MAX_ROOM_ENEMIES 16
#define LOK_DEMO_ROOM_ENEMY_COUNT 2
#define LOK_ENEMY_ATTACK_SECONDS 0.62f
#define LOK_ENEMY_ATTACK_IMPACT_SECONDS 0.14f
#define LOK_ENEMY_INITIAL_COOLDOWN_SECONDS 1.15f
#define LOK_ENEMY_RECOVERY_SECONDS 0.95f
#define LOK_ENEMY_HURT_SECONDS 0.18f
#define LOK_PLAYER_INVULNERABILITY_SECONDS 0.72f
#define LOK_ATTACK_MOVEMENT_LOCK_SECONDS 0.10f
#define LOK_HIT_STOP_SECONDS 0.035f
#define LOK_CAMERA_SHAKE_SECONDS 0.16f
#define LOK_KNOCKOUT_RECOVERY_SECONDS 1.50f
#define LOK_CINEMATIC_MAX_SCENES 32
#define LOK_CINEMATIC_ID_SIZE 64
#define LOK_CINEMATIC_PATH_SIZE 256
#define LOK_CINEMATIC_TRIGGER_SIZE 96
#define LOK_CINEMATIC_STORY_BEAT_SIZE 256
#define LOK_CINEMATIC_FADE_SECONDS 0.35f
#define LOK_CINEMATIC_SKIP_HOLD_SECONDS 0.75f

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
    bool cinematic_confirm_pressed;
    bool cinematic_previous_pressed;
    bool cinematic_gallery_pressed;
    bool cinematic_cancel_pressed;
    bool cinematic_motion_pressed;
    bool cinematic_skip_held;
} lok_input;

typedef struct lok_laser {
    float x;
    float y;
    float velocity_x;
    float velocity_y;
    bool active;
} lok_laser;

typedef struct lok_enemy {
    float x;
    float y;
    float knockback_x;
    float knockback_y;
    float hurt_timer;
    float invulnerability_timer;
    int vitality;
    int maximum_vitality;
    int atlas_index;
    bool ranged;
    bool alive;
} lok_enemy;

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
    float player_invulnerability_timer;
    float movement_lock_timer;
    float hit_stop_timer;
    float camera_shake_timer;
    float player_knockback_x;
    float player_knockback_y;
    bool player_moving;
    bool beam_emitter_unlocked;
    lok_laser laser;
    lok_enemy enemies[LOK_MAX_ROOM_ENEMIES];
    size_t enemy_count;
    int enemy_attack_actor;
    float enemy_attack_timer;
    float enemy_attack_cooldown;
    float enemy_attack_target_x;
    float enemy_attack_target_y;
    float knockout_timer;
    bool enemy_combat_active;
    bool enemy_attack_landed;
    bool enemy_attack_hit;
    bool encounter_cleared;
    uint64_t simulation_tick;
} lok_game;

typedef struct lok_cinematic_scene {
    char id[LOK_CINEMATIC_ID_SIZE];
    char image[LOK_CINEMATIC_PATH_SIZE];
    char trigger_text_id[LOK_CINEMATIC_TRIGGER_SIZE];
    char story_beat[LOK_CINEMATIC_STORY_BEAT_SIZE];
    uint32_t order;
    uint32_t width;
    uint32_t height;
} lok_cinematic_scene;

typedef struct lok_cinematic {
    lok_cinematic_scene scenes[LOK_CINEMATIC_MAX_SCENES];
    size_t scene_count;
    size_t current_index;
    size_t transition_target;
    kilix_asset_image plate;
    uint64_t completed_mask;
    float transition_seconds;
    float skip_hold_seconds;
    bool active;
    bool sequence;
    bool reduced_motion;
    bool transitioning_out;
    bool skip_latched;
    char state_path[4096];
    char error[256];
} lok_cinematic;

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
lok_attack_kind lok_combat_resolve_primary_attack(const lok_game *game);
lok_attack_kind lok_game_try_attack(lok_game *game);
bool lok_game_can_fire_laser(const lok_game *game);
bool lok_game_enemy_position(const lok_game *game, int enemy_index,
                             float *x, float *y);
bool lok_game_enemy_is_ranged(const lok_game *game, int enemy_index);
bool lok_game_enemy_alive(const lok_game *game, int enemy_index);
void lok_game_toggle_emitter(lok_game *game);
void lok_game_toggle_demo_damage(lok_game *game);
void lok_game_refill(lok_game *game);
bool lok_game_validate(const lok_game *game, char *error, size_t error_size);

bool lok_cinematic_init(lok_cinematic *cinematic, const char *state_path);
void lok_cinematic_destroy(lok_cinematic *cinematic);
bool lok_cinematic_start(lok_cinematic *cinematic, size_t scene_index,
                         bool sequence);
bool lok_cinematic_start_id(lok_cinematic *cinematic, const char *scene_id,
                            bool sequence);
bool lok_cinematic_start_trigger(lok_cinematic *cinematic,
                                 const char *trigger_text_id);
void lok_cinematic_update(lok_cinematic *cinematic, const lok_input *input,
                          float seconds);
void lok_cinematic_cancel(lok_cinematic *cinematic);
bool lok_cinematic_is_completed(const lok_cinematic *cinematic,
                                const char *scene_id);
const lok_cinematic_scene *lok_cinematic_current(
    const lok_cinematic *cinematic);
float lok_cinematic_plate_alpha(const lok_cinematic *cinematic);
const char *lok_cinematic_error(const lok_cinematic *cinematic);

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
void lok_render_cinematic(lok_renderer *renderer,
                          const lok_cinematic *cinematic);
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
