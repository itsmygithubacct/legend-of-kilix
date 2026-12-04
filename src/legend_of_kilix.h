#ifndef LEGEND_OF_KILIX_H
#define LEGEND_OF_KILIX_H

#include "kilix_assets.h"
#include "kilix_game_kit.h"
#include "kilix_top_down.h"
#include "kilix_world.h"
#include "kilix_world_top_down.h"
#include "settings.h"
#include "world.h"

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
#define LOK_MAX_WORLD_ROOMS 256
#define LOK_WORLD_ROOM_WORDS (LOK_MAX_WORLD_ROOMS / 64)
#define LOK_MAX_WORLD_PICKUPS 512
#define LOK_WORLD_PICKUP_WORDS (LOK_MAX_WORLD_PICKUPS / 64)
#define LOK_MAX_WORLD_EXITS 512
#define LOK_WORLD_EXIT_WORDS (LOK_MAX_WORLD_EXITS / 64)
#define LOK_LAIR_SITE_COUNT 7
#define LOK_MAX_CANISTERS 3
#define LOK_TRANSIT_STOP_COUNT 6
#define LOK_ENEMY_ATTACK_SECONDS 0.62f
#define LOK_ENEMY_ATTACK_IMPACT_SECONDS 0.14f
#define LOK_ENEMY_INITIAL_COOLDOWN_SECONDS 1.15f
#define LOK_ENEMY_RECOVERY_SECONDS 0.95f
/* Enemy movement once an encounter is awake (pixels, pixels per second). */
#define LOK_ENEMY_AWARENESS_RADIUS 132.0f
#define LOK_ENEMY_MELEE_SPEED 44.0f
#define LOK_ENEMY_MELEE_REACH 58.0f
#define LOK_ENEMY_RANGED_SPEED 34.0f
#define LOK_ENEMY_RANGED_NEAR 118.0f
#define LOK_ENEMY_RANGED_FAR 210.0f
#define LOK_ENEMY_BOSS_AWARENESS_RADIUS 240.0f
#define LOK_ENEMY_AWARENESS_DELAY_SECONDS 0.6f
#define LOK_ENEMY_RECOVERY_GRACE_SECONDS 2.5f
#define LOK_ENEMY_HURT_SECONDS 0.18f
#define LOK_PLAYER_INVULNERABILITY_SECONDS 0.72f
#define LOK_ATTACK_MOVEMENT_LOCK_SECONDS 0.10f
#define LOK_HIT_STOP_SECONDS 0.035f
#define LOK_CAMERA_SHAKE_SECONDS 0.16f
#define LOK_KNOCKOUT_RECOVERY_SECONDS 1.50f
#define LOK_ITEM_RAISE_SECONDS 0.72f
#define LOK_TOOL_EFFECT_SECONDS 0.34f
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

typedef enum lok_tool {
    LOK_TOOL_ECHO_SCANNER = 0,
    LOK_TOOL_CINDER_CHARGES,
    LOK_TOOL_FORGE_PAWS,
    LOK_TOOL_MAGLINE,
    LOK_TOOL_HEARTH_PRISM,
    LOK_TOOL_ARCSTEP_SOLES,
    LOK_TOOL_COUNT
} lok_tool;

typedef enum lok_minigame_kind {
    LOK_MINIGAME_NONE = 0,
    LOK_MINIGAME_EMBER_RANGE,
    LOK_MINIGAME_CIRCUIT_WEAVE,
    LOK_MINIGAME_RELAY_RUN,
    LOK_MINIGAME_COUNT
} lok_minigame_kind;

typedef enum lok_minigame_phase {
    LOK_MINIGAME_PHASE_NONE = 0,
    LOK_MINIGAME_PHASE_ENTER,
    LOK_MINIGAME_PHASE_BRIEFING,
    LOK_MINIGAME_PHASE_PLAY,
    LOK_MINIGAME_PHASE_RESULT,
    LOK_MINIGAME_PHASE_RETRY,
    LOK_MINIGAME_PHASE_EXIT,
    LOK_MINIGAME_PHASE_COUNT
} lok_minigame_phase;

typedef enum lok_canister_content {
    LOK_CANISTER_EMPTY = 0,
    LOK_CANISTER_EMBER_GEL,
    LOK_CANISTER_CHARGE_COOLANT,
    LOK_CANISTER_UTILITY_MOTE,
    LOK_CANISTER_CONTENT_COUNT
} lok_canister_content;

typedef enum lok_story_event {
    LOK_STORY_OPENING = UINT16_C(1) << 0,
    LOK_STORY_COLD_SPARK_VISION = UINT16_C(1) << 1,
    LOK_STORY_SOOTBLOOM_RESTORED = UINT16_C(1) << 2,
    LOK_STORY_COPPERWASH_RESTORED = UINT16_C(1) << 3,
    LOK_STORY_GLASSWIND_RESTORED = UINT16_C(1) << 4,
    LOK_STORY_VENN_RESCUED = UINT16_C(1) << 5,
    LOK_STORY_CINDERRAIL_RESTORED = UINT16_C(1) << 6,
    LOK_STORY_FROSTLINE_RESTORED = UINT16_C(1) << 7,
    LOK_STORY_SOVEREIGN_CONFRONTED = UINT16_C(1) << 8,
    LOK_STORY_COMMON_HEARTH = UINT16_C(1) << 9,
    LOK_STORY_EPILOGUE = UINT16_C(1) << 10
} lok_story_event;

typedef enum lok_audio_cue {
    LOK_AUDIO_RIFLE_BUTT = 0,
    LOK_AUDIO_LASER,
    LOK_AUDIO_HURT,
    LOK_AUDIO_EMITTER,
    LOK_AUDIO_REFILL,
    LOK_AUDIO_UI_CONFIRM,
    LOK_AUDIO_UI_CANCEL,
    LOK_AUDIO_UI_CURSOR,
    LOK_AUDIO_UI_DIALOGUE,
    LOK_AUDIO_UI_SAVE,
    LOK_AUDIO_UI_INVENTORY_OPEN,
    LOK_AUDIO_UI_INVENTORY_CLOSE,
    LOK_AUDIO_UI_MAP_OPEN,
    LOK_AUDIO_UI_MAP_CLOSE,
    LOK_AUDIO_UI_ERROR,
    LOK_AUDIO_PICKUP_SPARK,
    LOK_AUDIO_PICKUP_TOOL,
    LOK_AUDIO_PICKUP_KEY,
    LOK_AUDIO_SHOP_OPEN,
    LOK_AUDIO_PURCHASE,
    LOK_AUDIO_PURCHASE_DENIED,
    LOK_AUDIO_ENEMY_HIT,
    LOK_AUDIO_ENEMY_DEFEAT,
    LOK_AUDIO_ENCOUNTER_CLEAR,
    LOK_AUDIO_BOSS_DEFEAT,
    LOK_AUDIO_TOOL_SCANNER,
    LOK_AUDIO_TOOL_CINDER,
    LOK_AUDIO_TOOL_FORGE,
    LOK_AUDIO_TOOL_MAGLINE,
    LOK_AUDIO_TOOL_PRISM,
    LOK_AUDIO_TOOL_ARCSTEP,
    LOK_AUDIO_PHASE_ENTER,
    LOK_AUDIO_PHASE_RETURN,
    LOK_AUDIO_TRANSIT,
    LOK_AUDIO_DOOR_OPEN,
    LOK_AUDIO_DOOR_LOCKED,
    LOK_AUDIO_MINIGAME_START,
    LOK_AUDIO_MINIGAME_SCORE,
    LOK_AUDIO_MINIGAME_MEDAL,
    LOK_AUDIO_MINIGAME_FAIL,
    LOK_AUDIO_BOSS_PHASE,
    LOK_AUDIO_BEACON_RESTORED,
    LOK_AUDIO_OBJECTIVE,
    LOK_AUDIO_ENEMY_ATTACK,
    /*
     * Region ambience beds. Eleven were authored and shipped with no cue
     * entry, so none of them could ever play; they loop on the SDK's own
     * ambience bus, which the manifest already gives a 0.66 default gain.
     */
    LOK_AUDIO_AMBIENCE_EMBERCROSS,
    LOK_AUDIO_AMBIENCE_SOOTBLOOM,
    LOK_AUDIO_AMBIENCE_COPPERWASH,
    LOK_AUDIO_AMBIENCE_GLASSWIND,
    LOK_AUDIO_AMBIENCE_CINDERRAIL,
    LOK_AUDIO_AMBIENCE_FROSTLINE,
    LOK_AUDIO_AMBIENCE_ECHO_LAYER,
    LOK_AUDIO_AMBIENCE_SETTLEMENT,
    LOK_AUDIO_AMBIENCE_LAIR,
    LOK_AUDIO_AMBIENCE_BOSS_ARENA,
    LOK_AUDIO_AMBIENCE_BEACON_HEARTH,
    LOK_AUDIO_MUSIC_TITLE,
    LOK_AUDIO_MUSIC_OVERWORLD,
    LOK_AUDIO_MUSIC_SETTLEMENT,
    LOK_AUDIO_MUSIC_LAIR,
    LOK_AUDIO_MUSIC_BOSS,
    LOK_AUDIO_MUSIC_ECHO,
    LOK_AUDIO_MUSIC_MINIGAME,
    LOK_AUDIO_MUSIC_DEFEAT,
    LOK_AUDIO_MUSIC_VICTORY,
    /* Past the split: these live in the second bank. */
    LOK_AUDIO_STEP_DIRT,
    LOK_AUDIO_STEP_GRASS,
    LOK_AUDIO_STEP_GRAVEL,
    LOK_AUDIO_STEP_STONE,
    LOK_AUDIO_STEP_WOOD,
    LOK_AUDIO_STEP_SNOW,
    LOK_AUDIO_STEP_METAL,
    LOK_AUDIO_LASER_IMPACT_ENEMY,
    LOK_AUDIO_LASER_IMPACT_STONE,
    LOK_AUDIO_RIFLE_BUTT_HIT_ENEMY,
    LOK_AUDIO_RIFLE_BUTT_HIT_STONE,
    LOK_AUDIO_DRY_SHOT,
    LOK_AUDIO_PICKUP_VITALITY,
    LOK_AUDIO_PICKUP_CHARGE,
    LOK_AUDIO_PICKUP_RELAY_SIGIL,
    LOK_AUDIO_PICKUP_BEACON_CORE,
    LOK_AUDIO_PICKUP_HEARTH_CORE,
    LOK_AUDIO_PICKUP_CORE_FRAGMENT,
    LOK_AUDIO_PICKUP_CAPACITOR_SHARD,
    LOK_AUDIO_PICKUP_SITE_SCHEMATIC,
    LOK_AUDIO_PICKUP_PULSE_LOCATOR,
    LOK_AUDIO_CUE_COUNT
} lok_audio_cue;

typedef enum lok_music_scene {
    LOK_MUSIC_SCENE_TITLE = 0,
    LOK_MUSIC_SCENE_OVERWORLD,
    LOK_MUSIC_SCENE_SETTLEMENT,
    LOK_MUSIC_SCENE_LAIR,
    LOK_MUSIC_SCENE_BOSS,
    LOK_MUSIC_SCENE_ECHO,
    LOK_MUSIC_SCENE_MINIGAME,
    LOK_MUSIC_SCENE_DEFEAT,
    LOK_MUSIC_SCENE_VICTORY,
    LOK_MUSIC_SCENE_COUNT
} lok_music_scene;

typedef enum lok_save_status {
    LOK_SAVE_OK = 0,
    LOK_SAVE_NOT_FOUND,
    LOK_SAVE_CORRUPT,
    LOK_SAVE_INVALID,
    LOK_SAVE_IO_ERROR
} lok_save_status;

/*
 * One pcmmix bank holds PCMMIX_BANK_CUES_MAX cues, and the game had filled
 * it exactly, which is why most of the audio it ships could never be reached.
 * A second bank doubles the ceiling without touching the shared SDK: cues
 * below the split live in the first, the rest in the second, and a cue's
 * index within its own bank is its global index minus the split.
 *
 * Everything through the music scenes stays in the first bank on purpose.
 * kilix_game_music_scene_spec addresses cues by index and the scene machinery
 * only knows one runtime, so music must not cross the boundary. New cues are
 * appended after the music block and land in the second bank.
 */
#define LOK_AUDIO_BANK_SPLIT 64

typedef struct lok_audio {
    kilix_game_audio runtime;
    kilix_game_audio overflow;
    bool overflow_ready;
    bool muted;
    /* Bed currently looping, so a region change restarts it and a room
       change within the same region does not. */
    lok_audio_cue ambience;
} lok_audio;

typedef struct lok_input {
    int move_x;
    int move_y;
    bool attack_pressed;
    bool interact_pressed;
    bool tool_pressed;
    bool help_pressed;
    bool cinematic_confirm_pressed;
    bool cinematic_previous_pressed;
    bool cinematic_gallery_pressed;
    bool cinematic_cancel_pressed;
    bool cinematic_motion_pressed;
    bool cinematic_skip_held;
    bool menu_up_pressed;
    bool menu_down_pressed;
    bool map_pressed;
    bool pause_pressed;
    bool inventory_pressed;
    bool mute_pressed;
    /* Overhaul additions: menus, mouse and gamepad. */
    bool menu_left_pressed;
    bool menu_right_pressed;
    bool back_pressed;       /* gamepad B: back in menus, talk in play */
    bool any_pressed;        /* any key, button or click this poll */
    bool tool_next_pressed;
    bool tool_previous_pressed;
    bool pointer_valid;
    bool pointer_moved;
    int pointer_x;           /* framebuffer pixels */
    int pointer_y;
    bool click_left;
    bool click_right;
    bool click_middle;
    int wheel;               /* -1 up, +1 down */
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
    int boss_atlas_index;
    int boss_phase;
    uint64_t stable_key;
    bool ranged;
    bool boss;
    bool alive;
} lok_enemy;

typedef struct lok_game {
    float player_vx, player_vy;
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
    /* Ground covered since the last footstep, so steps are paced by distance
       rather than by frames and stay even at any speed. */
    float step_distance;
    /*
     * Sounds the simulation earned this tick, drained by the caller. The
     * game knows what was struck and the audio layer does not, so the two
     * meet here rather than the caller inferring impacts from state.
     */
    lok_audio_cue pending_cues[4];
    uint8_t pending_cue_count;
    bool beam_emitter_unlocked;
    size_t current_room;
    uint64_t world_flags;
    uint64_t visited_rooms[LOK_WORLD_ROOM_WORDS];
    uint64_t cleared_rooms[LOK_WORLD_ROOM_WORDS];
    uint64_t collected_pickups[LOK_WORLD_PICKUP_WORDS];
    uint64_t opened_exits[LOK_WORLD_EXIT_WORDS];
    uint64_t inspected_exits[LOK_WORLD_EXIT_WORDS];
    uint8_t lair_keys[LOK_LAIR_SITE_COUNT];
    uint8_t site_schematics;
    uint8_t pulse_locators;
    uint16_t story_events;
    int sparks;
    int circuit_keys;
    lok_tool selected_tool;
    float tool_cooldown;
    float tool_effect_timer;
    float scanner_timer;
    bool inventory_active;
    int inventory_cursor;
    bool transit_active;
    int transit_selection;
    uint8_t canister_slots;
    uint8_t canister_contents[LOK_MAX_CANISTERS];
    lok_minigame_kind minigame_kind;
    lok_minigame_phase minigame_phase;
    int minigame_score;
    int minigame_cursor;
    int minigame_target;
    int minigame_steps;
    float minigame_timer;
    bool minigame_practice;
    bool minigame_result_medal;
    uint32_t minigame_records[LOK_MINIGAME_COUNT - 1];
    float notice_timer;
    char notice[64];
    float item_raise_timer;
    lok_world_pickup_kind item_raise_kind;
    uint64_t play_time_ticks;
    bool dialogue_active;
    bool shop_active;
    int shop_selection;
    int dialogue_portrait;
    char dialogue_speaker[32];
    char dialogue_text[256];
    char shop_message[96];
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
    /*
     * Shell-owned, never saved: the player's difficulty preference is a
     * setting, so the shell stamps it on after every init or load. Zero is
     * Normal, which is the campaign exactly as it was tuned.
     */
    lok_difficulty difficulty;
    /* Seconds before a quiet encounter can notice Kilix (entry, recovery). */
    float enemy_awareness_delay;
    /* Sparks lost to the most recent Hard knockout, for the overlay. */
    int knockout_spark_loss;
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

struct lok_fx;
struct lok_shell;

typedef struct lok_hit_rect {
    int x;
    int y;
    int width;
    int height;
    int id;
} lok_hit_rect;

#define LOK_MAX_HIT_RECTS 48

/* Presentation preferences mirrored from lok_settings by the shell. */
typedef struct lok_render_options {
    bool screen_shake;
    bool flashes;
    bool reduced_motion;
    bool damage_numbers;
    bool show_hints;
} lok_render_options;

typedef struct lok_renderer {
    ki_td_soft_renderer backend;
    ki_td_view world_view;
    int width;
    int height;
    int hud_height;
    uint32_t *room_background;
    size_t room_background_pixels;
    size_t room_background_room;
    uint64_t room_background_flags;
    bool room_background_valid;
    struct lok_runtime_assets *assets;
    char asset_error[256];
    /* Optional, borrowed: live effects. NULL renders the bare simulation. */
    struct lok_fx *fx;
    lok_render_options options;
    /* Clickable regions registered by the last menu frame. */
    lok_hit_rect hits[LOK_MAX_HIT_RECTS];
    size_t hit_count;
    /* Room-slide frame copies, sized with the framebuffer. */
    uint32_t *transition_from;
    uint32_t *transition_scratch;
    size_t transition_pixels;
    /* Pointer position in framebuffer pixels, for hover highlights. */
    int pointer_x;
    int pointer_y;
    bool pointer_active;
    /* Attract-mode badge over the campaign frame. */
    bool demo_overlay;
    float demo_time;
    float ui_time;
} lok_renderer;

void lok_game_init(lok_game *game);
const char *lok_game_boss_title(int boss_atlas_index);
int lok_difficulty_scale_damage(lok_difficulty difficulty, int damage,
                                bool boss);
float lok_difficulty_scale_cooldown(lok_difficulty difficulty,
                                    float seconds);
float lok_difficulty_scale_speed(lok_difficulty difficulty, float speed);
int lok_difficulty_knockout_spark_loss(lok_difficulty difficulty,
                                       int sparks);
bool lok_game_enter_room(lok_game *game, size_t room_index,
                         float spawn_x, float spawn_y);
bool lok_game_room_visited(const lok_game *game, size_t room_index);
bool lok_game_room_cleared(const lok_game *game, size_t room_index);
bool lok_game_take_footstep(lok_game *game, lok_audio_cue *cue);
bool lok_game_take_cue(lok_game *game, lok_audio_cue *cue);
bool lok_game_pickup_collected(const lok_game *game,
                               size_t pickup_index);
void lok_game_update(lok_game *game, const lok_input *input, float seconds);
lok_attack_kind lok_combat_resolve_primary_attack(const lok_game *game);
lok_attack_kind lok_game_try_attack(lok_game *game);
bool lok_game_can_fire_laser(const lok_game *game);
bool lok_game_enemy_position(const lok_game *game, int enemy_index,
                             float *x, float *y);
bool lok_game_enemy_is_ranged(const lok_game *game, int enemy_index);
bool lok_game_enemy_alive(const lok_game *game, int enemy_index);
bool lok_game_tool_unlocked(const lok_game *game, lok_tool tool);
bool lok_game_use_selected_tool(lok_game *game);
bool lok_game_use_canister(lok_game *game, size_t slot);
const char *lok_game_tool_name(lok_tool tool);
const char *lok_game_canister_name(lok_canister_content content);
bool lok_game_transit_unlocked(const lok_game *game);
const char *lok_game_transit_stop_name(size_t stop);
size_t lok_game_transit_stop_room(size_t stop);
const char *lok_game_objective(const lok_game *game);
const char *lok_game_claim_cinematic(
    lok_game *game, size_t previous_room, uint64_t previous_flags,
    bool *sequence);
bool lok_game_validate(const lok_game *game, char *error, size_t error_size);
lok_save_status lok_game_save_slot(const lok_game *game, unsigned int slot,
                                   const char *base_directory, char *error,
                                   size_t error_size);
lok_save_status lok_game_load_slot(lok_game *game, unsigned int slot,
                                   const char *base_directory, char *error,
                                   size_t error_size);
lok_save_status lok_game_delete_slot(unsigned int slot,
                                     const char *base_directory,
                                     char *error, size_t error_size);
bool lok_game_save_slot_exists(unsigned int slot,
                               const char *base_directory);
const char *lok_save_status_name(lok_save_status status);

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
void lok_audio_play_pan(lok_audio *audio, lok_audio_cue cue, float pan);
void lok_audio_play(lok_audio *audio, lok_audio_cue cue);
bool lok_audio_set_scene(lok_audio *audio, lok_music_scene scene);
void lok_audio_set_ambience(lok_audio *audio, lok_audio_cue cue);
void lok_audio_set_muted(lok_audio *audio, bool muted);
bool lok_audio_is_muted(const lok_audio *audio);
void lok_audio_set_volumes(lok_audio *audio, float music, float effects,
                           float ambience);
void lok_audio_update(lok_audio *audio, float seconds);
void lok_audio_shutdown(lok_audio *audio);
bool lok_audio_selftest(size_t *loaded_cues, size_t *loaded_variants);

bool lok_renderer_init(lok_renderer *renderer, int width, int height);
bool lok_renderer_resize(lok_renderer *renderer, int width, int height);
void lok_renderer_destroy(lok_renderer *renderer);
bool lok_renderer_assets_ready(const lok_renderer *renderer);
const char *lok_renderer_asset_error(const lok_renderer *renderer);
void lok_render_frame(lok_renderer *renderer, const lok_game *game);
void lok_render_map(lok_renderer *renderer, const lok_game *game,
                    bool show_echo_layer);
void lok_render_help(lok_renderer *renderer, const lok_game *game);
void lok_render_pause(lok_renderer *renderer, const lok_game *game,
                      bool save_selected, const char *message);
void lok_render_cinematic(lok_renderer *renderer,
                          const lok_cinematic *cinematic);
void lok_render_options_default(lok_render_options *options);
void lok_render_options_from_settings(lok_render_options *options,
                                      const lok_settings *settings);
/* Title, slot picker, settings, controls, records, pause and confirm. */
void lok_render_shell(lok_renderer *renderer, const struct lok_shell *shell,
                      const lok_settings *settings, const lok_game *game);
int lok_renderer_hit_test(const lok_renderer *renderer, int x, int y);
bool lok_renderer_screen_to_room(const lok_renderer *renderer, int x, int y,
                                 float *room_x, float *room_y);
const uint8_t *lok_renderer_pixels(lok_renderer *renderer);
size_t lok_renderer_pixel_count(const lok_renderer *renderer);
uint64_t lok_renderer_hash(lok_renderer *renderer);

/*
 * Panel layout guard, used by --layout-test: reset before a frame, then ask
 * how many text draws overran the panel that declared their span.
 */
void lok_layout_guard_reset(void);
int lok_layout_guard_violations(const char **worst, int *overrun);
bool lok_renderer_write_ppm(lok_renderer *renderer, const char *path);

/* Raw joystick number restated in xpad order for this device name.
 * -1 when that control is not one of the named buttons or axes. */
int lok_gamepad_canonical_button(const char *device_name, int raw);
int lok_gamepad_canonical_axis(const char *device_name, int raw);

void lok_terminal_configure(int max_width, int max_height,
                            lok_transport_setting transport);
bool lok_terminal_start(int *width, int *height);
void lok_terminal_stop(void);
void lok_terminal_emergency_restore(void);
bool lok_terminal_poll(lok_input *input, bool *quit_requested);
bool lok_terminal_check_resize(int *width, int *height);
bool lok_terminal_present(const uint8_t *rgba, int width, int height);

#endif
