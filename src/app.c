/*
 * The interactive session: terminal, audio, renderer, the front-end shell,
 * the campaign, the attract demo and effects, tied together by one
 * fixed-step loop. Headless modes live in main.c.
 */
#include "app.h"

#include "demo.h"
#include "fx.h"
#include "settings.h"
#include "shell.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct lok_app {
    lok_settings settings;
    lok_shell shell;
    lok_game game;
    lok_game demo_game;
    lok_demo demo;
    lok_fx fx;
    lok_audio audio;
    lok_cinematic cinematic;
    lok_renderer renderer;
    lok_input pending;
    bool game_loaded;
    bool demo_active;
    bool map_active;
    bool map_echo_layer;
    bool cinematic_from_title;
    bool quit;
    bool redraw;
    unsigned int active_slot;
} lok_app;

/* ------------------------------------------------------------------ */
/* Audio selection, unchanged from the pre-shell loop                   */
/* ------------------------------------------------------------------ */

static lok_music_scene lok_music_for_game(const lok_game *game)
{
    const lok_world_room *room = lok_world_room_at(game->current_room);
    if (room == NULL) return LOK_MUSIC_SCENE_OVERWORLD;
    if (game->vitality <= 0 || game->knockout_timer > 0.0f)
        return LOK_MUSIC_SCENE_DEFEAT;
    if ((game->world_flags &
         (uint64_t)LOK_WORLD_FLAG_COMMON_HEARTH_LIT) != 0u)
        return LOK_MUSIC_SCENE_VICTORY;
    if (game->minigame_kind != LOK_MINIGAME_NONE)
        return LOK_MUSIC_SCENE_MINIGAME;
    if (room->boss && !game->encounter_cleared)
        return LOK_MUSIC_SCENE_BOSS;
    if (strcmp(room->layer, "echo") == 0) return LOK_MUSIC_SCENE_ECHO;
    if (room->kind == LOK_WORLD_SETTLEMENT)
        return LOK_MUSIC_SCENE_SETTLEMENT;
    if (room->kind == LOK_WORLD_CAVE || room->kind == LOK_WORLD_LAIR)
        return LOK_MUSIC_SCENE_LAIR;
    return LOK_MUSIC_SCENE_OVERWORLD;
}

/*
 * Ambience follows the place rather than the situation: the music scene
 * already reacts to combat and defeat, so the bed stays with the region.
 */
static lok_audio_cue lok_ambience_for_game(const lok_game *game)
{
    const lok_world_room *room = lok_world_room_at(game->current_room);
    if (room == NULL) return LOK_AUDIO_AMBIENCE_EMBERCROSS;
    if (room->boss) return LOK_AUDIO_AMBIENCE_BOSS_ARENA;
    if ((game->world_flags &
         (uint64_t)LOK_WORLD_FLAG_COMMON_HEARTH_LIT) != 0u)
        return LOK_AUDIO_AMBIENCE_BEACON_HEARTH;
    if (strcmp(room->layer, "echo") == 0)
        return LOK_AUDIO_AMBIENCE_ECHO_LAYER;
    if (room->kind == LOK_WORLD_SETTLEMENT)
        return LOK_AUDIO_AMBIENCE_SETTLEMENT;
    if (room->kind == LOK_WORLD_CAVE || room->kind == LOK_WORLD_LAIR)
        return LOK_AUDIO_AMBIENCE_LAIR;
    if (strcmp(room->region, "sootbloom-canopy") == 0)
        return LOK_AUDIO_AMBIENCE_SOOTBLOOM;
    if (strcmp(room->region, "copperwash-delta") == 0)
        return LOK_AUDIO_AMBIENCE_COPPERWASH;
    if (strcmp(room->region, "glasswind-mesa") == 0)
        return LOK_AUDIO_AMBIENCE_GLASSWIND;
    if (strcmp(room->region, "cinderrail-barrens") == 0)
        return LOK_AUDIO_AMBIENCE_CINDERRAIL;
    if (strcmp(room->region, "frostline-crown") == 0)
        return LOK_AUDIO_AMBIENCE_FROSTLINE;
    return LOK_AUDIO_AMBIENCE_EMBERCROSS;
}

static int lok_enemy_vitality_total(const lok_game *game)
{
    int total = 0;
    size_t index;
    for (index = 0u; index < game->enemy_count; ++index)
        if (game->enemies[index].alive) total += game->enemies[index].vitality;
    return total;
}

static int lok_enemy_boss_phase_total(const lok_game *game)
{
    int total = 0;
    size_t index;
    for (index = 0u; index < game->enemy_count; ++index)
        if (game->enemies[index].boss) total += game->enemies[index].boss_phase;
    return total;
}

static size_t lok_enemy_alive_count(const lok_game *game)
{
    size_t count = 0u;
    size_t index;
    for (index = 0u; index < game->enemy_count; ++index)
        if (game->enemies[index].alive) ++count;
    return count;
}

static lok_audio_cue lok_audio_cue_for_tool(lok_tool tool)
{
    switch (tool) {
    case LOK_TOOL_ECHO_SCANNER: return LOK_AUDIO_TOOL_SCANNER;
    case LOK_TOOL_CINDER_CHARGES: return LOK_AUDIO_TOOL_CINDER;
    case LOK_TOOL_FORGE_PAWS: return LOK_AUDIO_TOOL_FORGE;
    case LOK_TOOL_MAGLINE: return LOK_AUDIO_TOOL_MAGLINE;
    case LOK_TOOL_HEARTH_PRISM: return LOK_AUDIO_TOOL_PRISM;
    case LOK_TOOL_ARCSTEP_SOLES: return LOK_AUDIO_TOOL_ARCSTEP;
    case LOK_TOOL_COUNT:
    default: return LOK_AUDIO_TOOL_SCANNER;
    }
}

static bool lok_words_differ(const uint64_t *before, const uint64_t *after,
                             size_t count)
{
    return memcmp(before, after, count * sizeof before[0]) != 0;
}

/* ------------------------------------------------------------------ */
/* Input plumbing                                                       */
/* ------------------------------------------------------------------ */

static void lok_merge_pending(lok_input *pending, const lok_input *current)
{
    pending->move_x = current->move_x;
    pending->move_y = current->move_y;
    pending->attack_pressed |= current->attack_pressed;
    pending->interact_pressed |= current->interact_pressed;
    pending->tool_pressed |= current->tool_pressed;
    pending->cinematic_confirm_pressed |= current->cinematic_confirm_pressed;
    pending->cinematic_previous_pressed |=
        current->cinematic_previous_pressed;
    pending->cinematic_gallery_pressed |= current->cinematic_gallery_pressed;
    pending->cinematic_cancel_pressed |= current->cinematic_cancel_pressed;
    pending->cinematic_motion_pressed |= current->cinematic_motion_pressed;
    pending->cinematic_skip_held = current->cinematic_skip_held;
    pending->menu_up_pressed |= current->menu_up_pressed;
    pending->menu_down_pressed |= current->menu_down_pressed;
    pending->map_pressed |= current->map_pressed;
    pending->pause_pressed |= current->pause_pressed;
    pending->inventory_pressed |= current->inventory_pressed;
    pending->help_pressed |= current->help_pressed;
    pending->mute_pressed |= current->mute_pressed;
}

static void lok_consume_edges(lok_input *input)
{
    int move_x = input->move_x;
    int move_y = input->move_y;
    bool skip = input->cinematic_skip_held;
    (void)memset(input, 0, sizeof *input);
    input->move_x = move_x;
    input->move_y = move_y;
    input->cinematic_skip_held = skip;
}

static void lok_menu_from_input(lok_app *app, const lok_input *input,
                                lok_menu_input *menu)
{
    lok_menu_input_clear(menu);
    menu->up = input->menu_up_pressed;
    menu->down = input->menu_down_pressed;
    menu->left = input->menu_left_pressed;
    menu->right = input->menu_right_pressed;
    menu->confirm = input->interact_pressed ||
                    (input->cinematic_confirm_pressed &&
                     !input->menu_right_pressed) ||
                    input->click_middle;
    menu->back = input->cinematic_cancel_pressed || input->back_pressed ||
                 input->click_right;
    menu->any = input->any_pressed;
    menu->wheel = input->wheel;
    if (input->pointer_valid) {
        int hit = lok_renderer_hit_test(&app->renderer, input->pointer_x,
                                        input->pointer_y);
        if (input->pointer_moved || input->wheel != 0) menu->hover = hit;
        if (input->click_left) menu->click = hit;
    }
}

/* ------------------------------------------------------------------ */
/* Settings, slots and sessions                                         */
/* ------------------------------------------------------------------ */

static void lok_app_apply_settings(lok_app *app)
{
    lok_settings *settings = &app->settings;
    lok_audio_set_volumes(
        &app->audio, lok_settings_volume_gain(settings->music_volume),
        lok_settings_volume_gain(settings->effects_volume),
        lok_settings_volume_gain(settings->ambience_volume));
    lok_audio_set_muted(&app->audio, settings->muted);
    lok_render_options_from_settings(&app->renderer.options, settings);
    app->fx.reduced_motion = settings->reduced_motion;
    app->fx.damage_numbers = settings->damage_numbers;
    app->fx.flashes = settings->flashes;
    app->cinematic.reduced_motion = settings->reduced_motion;
    app->game.difficulty = settings->difficulty;
}

static void lok_app_refresh_slots(lok_app *app)
{
    unsigned int slot;
    for (slot = 1u; slot <= 3u; ++slot) {
        lok_game saved;
        lok_save_status status =
            lok_game_load_slot(&saved, slot, NULL, NULL, 0u);
        lok_slot_summary *summary = &app->shell.slots[slot - 1u];
        if (status == LOK_SAVE_OK) {
            lok_slot_summary_from_game(summary, &saved);
        } else {
            (void)memset(summary, 0, sizeof *summary);
            summary->unreadable = status == LOK_SAVE_CORRUPT ||
                                  status == LOK_SAVE_INVALID;
        }
    }
    app->shell.last_slot = (unsigned int)app->settings.last_slot;
    {
        size_t scene;
        int seen = 0;
        for (scene = 0u; scene < app->cinematic.scene_count; ++scene)
            if (lok_cinematic_is_completed(
                    &app->cinematic, app->cinematic.scenes[scene].id))
                ++seen;
        app->shell.cinematics_seen = seen;
        app->shell.cinematics_total = (int)app->cinematic.scene_count;
    }
}

static void lok_app_enter_play_audio(lok_app *app)
{
    (void)lok_audio_set_scene(&app->audio, lok_music_for_game(&app->game));
    lok_audio_set_ambience(&app->audio, lok_ambience_for_game(&app->game));
}

static void lok_app_save(lok_app *app, char *message, size_t message_size)
{
    if (!app->game_loaded || app->active_slot == 0u) return;
    (void)lok_game_save_slot(&app->game, app->active_slot, NULL, message,
                             message_size);
}

static void lok_app_to_title(lok_app *app)
{
    if (app->game_loaded) lok_app_save(app, NULL, 0u);
    app->game_loaded = false;
    app->map_active = false;
    app->demo_active = false;
    app->renderer.demo_overlay = false;
    lok_app_refresh_slots(app);
    lok_shell_open_title(&app->shell);
    (void)lok_audio_set_scene(&app->audio, LOK_MUSIC_SCENE_TITLE);
    lok_fx_reset(&app->fx, NULL);
    app->redraw = true;
}

static bool lok_app_start_slot(lok_app *app, unsigned int slot, bool fresh)
{
    char message[128] = "";
    if (slot < 1u || slot > 3u) return false;
    if (fresh) {
        lok_game_init(&app->game);
        app->game.story_events |= (uint16_t)LOK_STORY_OPENING;
        if (lok_game_save_slot(&app->game, slot, NULL, message,
                               sizeof message) != LOK_SAVE_OK) {
            lok_shell_set_message(&app->shell, message[0] != '\0' ?
                                  message : "COULD NOT CREATE THE SAVE");
            return false;
        }
    } else if (lok_game_load_slot(&app->game, slot, NULL, message,
                                  sizeof message) != LOK_SAVE_OK) {
        lok_shell_set_message(&app->shell, message[0] != '\0' ?
                              message : "THAT SAVE COULD NOT BE READ");
        lok_app_refresh_slots(app);
        return false;
    }
    app->game.difficulty = app->settings.difficulty;
    app->active_slot = slot;
    app->game_loaded = true;
    app->map_active = false;
    app->shell.screen = LOK_SHELL_PLAYING;
    app->settings.last_slot = (int)slot;
    (void)lok_settings_save(&app->settings, NULL);
    lok_fx_reset(&app->fx, &app->game);
    (void)memset(&app->pending, 0, sizeof app->pending);
    if (fresh && !lok_cinematic_start_id(&app->cinematic, "opening-crash",
                                         false)) {
        lok_shell_set_message(&app->shell,
                              lok_cinematic_error(&app->cinematic));
    }
    app->cinematic_from_title = false;
    lok_app_enter_play_audio(app);
    app->redraw = true;
    return true;
}

static void lok_app_start_demo(lok_app *app)
{
    if (!lok_demo_start(&app->demo, &app->demo_game)) return;
    app->demo_active = true;
    app->renderer.demo_overlay = true;
    app->renderer.demo_time = 0.0f;
    lok_fx_reset(&app->fx, &app->demo_game);
    (void)lok_audio_set_scene(&app->audio, LOK_MUSIC_SCENE_OVERWORLD);
    app->redraw = true;
}

static void lok_app_stop_demo(lok_app *app)
{
    app->demo_active = false;
    app->renderer.demo_overlay = false;
    lok_fx_reset(&app->fx, NULL);
    lok_shell_open_title(&app->shell);
    (void)lok_audio_set_scene(&app->audio, LOK_MUSIC_SCENE_TITLE);
    app->redraw = true;
}

static void lok_app_play_sound(lok_app *app, lok_shell_sound sound)
{
    switch (sound) {
    case LOK_SHELL_SOUND_CURSOR:
        lok_audio_play(&app->audio, LOK_AUDIO_UI_CURSOR);
        break;
    case LOK_SHELL_SOUND_CONFIRM:
        lok_audio_play(&app->audio, LOK_AUDIO_UI_CONFIRM);
        break;
    case LOK_SHELL_SOUND_CANCEL:
        lok_audio_play(&app->audio, LOK_AUDIO_UI_CANCEL);
        break;
    case LOK_SHELL_SOUND_ERROR:
        lok_audio_play(&app->audio, LOK_AUDIO_UI_ERROR);
        break;
    case LOK_SHELL_SOUND_NONE:
    default:
        break;
    }
}

static void lok_app_shell_result(lok_app *app, lok_shell_result result)
{
    char message[128] = "";
    lok_app_play_sound(app, result.sound);
    if (result.sound != LOK_SHELL_SOUND_NONE) app->redraw = true;
    switch (result.action) {
    case LOK_SHELL_ACTION_NEW_GAME:
        (void)lok_app_start_slot(app, result.slot, true);
        break;
    case LOK_SHELL_ACTION_LOAD_GAME:
        (void)lok_app_start_slot(app, result.slot, false);
        break;
    case LOK_SHELL_ACTION_RESUME:
        app->shell.screen = LOK_SHELL_PLAYING;
        break;
    case LOK_SHELL_ACTION_SAVE:
        lok_app_save(app, message, sizeof message);
        if (message[0] == '\0') {
            lok_shell_set_message(&app->shell, "JOURNEY SAVED");
            lok_audio_play(&app->audio, LOK_AUDIO_UI_SAVE);
        } else {
            lok_shell_set_message(&app->shell, message);
            lok_audio_play(&app->audio, LOK_AUDIO_UI_ERROR);
        }
        break;
    case LOK_SHELL_ACTION_OPEN_MAP:
        {
            const lok_world_room *room =
                lok_world_room_at(app->game.current_room);
            app->map_active = true;
            app->map_echo_layer =
                room != NULL && strcmp(room->layer, "echo") == 0;
            lok_audio_play(&app->audio, LOK_AUDIO_UI_MAP_OPEN);
        }
        break;
    case LOK_SHELL_ACTION_QUIT_TO_TITLE:
        lok_app_to_title(app);
        break;
    case LOK_SHELL_ACTION_SAVE_AND_QUIT:
        lok_app_save(app, NULL, 0u);
        app->quit = true;
        break;
    case LOK_SHELL_ACTION_QUIT:
        app->quit = true;
        break;
    case LOK_SHELL_ACTION_GALLERY:
        if (lok_cinematic_start(&app->cinematic, 0u, true)) {
            app->cinematic_from_title = true;
            app->shell.screen = LOK_SHELL_PLAYING;
        }
        break;
    case LOK_SHELL_ACTION_SETTINGS_CHANGED:
        lok_app_apply_settings(app);
        (void)lok_settings_save(&app->settings, NULL);
        break;
    case LOK_SHELL_ACTION_START_DEMO:
        lok_app_start_demo(app);
        break;
    case LOK_SHELL_ACTION_NONE:
    default:
        break;
    }
}

/* ------------------------------------------------------------------ */
/* In-play input: hotkeys, mouse, tool cycling                          */
/* ------------------------------------------------------------------ */

static bool lok_app_overlay_open(const lok_game *game)
{
    return game->dialogue_active || game->shop_active ||
           game->inventory_active || game->transit_active ||
           game->minigame_kind != LOK_MINIGAME_NONE;
}

static void lok_app_cycle_tool(lok_app *app, int direction)
{
    int step;
    int tool = (int)app->game.selected_tool;
    for (step = 0; step < LOK_TOOL_COUNT; ++step) {
        tool = (tool + direction + LOK_TOOL_COUNT) % LOK_TOOL_COUNT;
        if (lok_game_tool_unlocked(&app->game, (lok_tool)tool)) {
            if (tool != (int)app->game.selected_tool) {
                app->game.selected_tool = (lok_tool)tool;
                lok_audio_play(&app->audio, LOK_AUDIO_UI_CURSOR);
            }
            return;
        }
    }
}

static void lok_app_face_pointer(lok_app *app, float room_x, float room_y)
{
    float dx = room_x - app->game.player_x;
    float dy = room_y - (app->game.player_y - 24.0f);
    if (fabsf(dx) >= fabsf(dy))
        app->game.facing = dx < 0.0f ? LOK_DIRECTION_LEFT :
                                       LOK_DIRECTION_RIGHT;
    else
        app->game.facing = dy < 0.0f ? LOK_DIRECTION_UP : LOK_DIRECTION_DOWN;
}

static bool lok_app_pointer_on_npc(const lok_app *app, float room_x,
                                   float room_y)
{
    const lok_world_room *room = lok_world_room_at(app->game.current_room);
    size_t index;
    if (room == NULL) return false;
    for (index = 0u; index < room->npc_count; ++index) {
        const lok_world_npc_spawn *npc = &room->npcs[index];
        float px = room_x - npc->x;
        float py = room_y - (npc->y - 28.0f);
        float kx = app->game.player_x - npc->x;
        float ky = app->game.player_y - npc->y;
        if (px * px + py * py < 34.0f * 34.0f &&
            kx * kx + ky * ky < 96.0f * 96.0f)
            return true;
    }
    return false;
}

static void lok_app_play_input(lok_app *app, lok_input *input)
{
    lok_game *game = &app->game;
    float room_x = 0.0f;
    float room_y = 0.0f;
    bool in_room = input->pointer_valid &&
                   lok_renderer_screen_to_room(&app->renderer,
                                               input->pointer_x,
                                               input->pointer_y, &room_x,
                                               &room_y);
    if (input->back_pressed) input->interact_pressed = true;
    if (lok_app_overlay_open(game)) {
        /* Mouse inside the classic overlays: click confirms, right backs. */
        if (input->click_left || input->click_middle)
            input->interact_pressed = true;
        if (input->click_right) input->cinematic_cancel_pressed = true;
        if (input->wheel < 0) input->menu_up_pressed = true;
        if (input->wheel > 0) input->menu_down_pressed = true;
        return;
    }
    if (input->help_pressed) {
        lok_shell_open_controls(&app->shell, LOK_SHELL_PLAYING);
        lok_audio_play(&app->audio, LOK_AUDIO_UI_CONFIRM);
        input->help_pressed = false;
        app->redraw = true;
        return;
    }
    if (input->cinematic_cancel_pressed || input->pause_pressed) {
        lok_shell_open_pause(&app->shell);
        lok_audio_play(&app->audio, LOK_AUDIO_UI_CONFIRM);
        app->redraw = true;
        return;
    }
    if (input->map_pressed) {
        lok_shell_result open = {LOK_SHELL_ACTION_OPEN_MAP,
                                 LOK_SHELL_SOUND_NONE, 0u};
        lok_app_shell_result(app, open);
        input->map_pressed = false;
        app->redraw = true;
        return;
    }
    if (input->cinematic_gallery_pressed) {
        if (lok_cinematic_start(&app->cinematic, 0u, true)) {
            app->cinematic_from_title = false;
            app->redraw = true;
        }
        input->cinematic_gallery_pressed = false;
        return;
    }
    if (input->tool_next_pressed || input->wheel > 0)
        lok_app_cycle_tool(app, 1);
    if (input->tool_previous_pressed || input->wheel < 0)
        lok_app_cycle_tool(app, -1);
    if (input->click_left && input->pointer_valid &&
        input->pointer_y < app->renderer.hud_height) {
        input->inventory_pressed = true;
    } else if (input->click_left && in_room) {
        if (lok_app_pointer_on_npc(app, room_x, room_y)) {
            input->interact_pressed = true;
        } else {
            if (game->movement_lock_timer <= 0.0f)
                lok_app_face_pointer(app, room_x, room_y);
            input->attack_pressed = true;
        }
    }
    if (input->click_right && in_room) {
        if (game->movement_lock_timer <= 0.0f)
            lok_app_face_pointer(app, room_x, room_y);
        input->tool_pressed = true;
    }
    if (input->click_middle) input->interact_pressed = true;
}

static void lok_app_map_input(lok_app *app, const lok_input *input)
{
    if (input->map_pressed || input->cinematic_cancel_pressed ||
        input->back_pressed || input->click_right || input->click_left ||
        input->interact_pressed) {
        app->map_active = false;
        lok_audio_play(&app->audio, LOK_AUDIO_UI_MAP_CLOSE);
        app->redraw = true;
    } else if (input->menu_left_pressed || input->wheel < 0) {
        app->map_echo_layer = false;
        lok_audio_play(&app->audio, LOK_AUDIO_UI_CURSOR);
        app->redraw = true;
    } else if (input->menu_right_pressed || input->wheel > 0) {
        app->map_echo_layer = true;
        lok_audio_play(&app->audio, LOK_AUDIO_UI_CURSOR);
        app->redraw = true;
    }
}

/* ------------------------------------------------------------------ */
/* One campaign tick and everything it should sound like                */
/* ------------------------------------------------------------------ */

static void lok_app_campaign_step(lok_app *app)
{
    lok_game *game = &app->game;
    lok_audio *audio = &app->audio;
    lok_game before = *game;
    bool attack_ready = app->pending.attack_pressed &&
                        game->attack_cooldown <= LOK_TICK_SECONDS;
    const lok_world_room *prior_room = lok_world_room_at(before.current_room);
    bool echo_before = prior_room != NULL &&
                       strcmp(prior_room->layer, "echo") == 0;
    const char *cinematic_id;
    bool cinematic_sequence = false;

    game->difficulty = app->settings.difficulty;
    lok_game_update(game, &app->pending, LOK_TICK_SECONDS);
    lok_fx_observe(&app->fx, &before, game);
    cinematic_id = lok_game_claim_cinematic(game, before.current_room,
                                            before.world_flags,
                                            &cinematic_sequence);
    if (cinematic_id != NULL &&
        !lok_cinematic_start_id(&app->cinematic, cinematic_id,
                                cinematic_sequence)) {
        (void)snprintf(game->notice, sizeof game->notice, "CINEMATIC ERROR");
        game->notice_timer = 1.8f;
    }
    if (attack_ready && before.minigame_kind == LOK_MINIGAME_NONE &&
        game->attack_cooldown > LOK_TICK_SECONDS &&
        game->last_attack != LOK_ATTACK_NONE)
        lok_audio_play(audio, game->last_attack == LOK_ATTACK_LASER ?
                       LOK_AUDIO_LASER : LOK_AUDIO_RIFLE_BUTT);
    if (before.enemy_attack_timer <= 0.0f && game->enemy_attack_timer > 0.0f &&
        game->enemy_attack_actor >= 0 &&
        (size_t)game->enemy_attack_actor < game->enemy_count) {
        float dx = game->enemies[game->enemy_attack_actor].x - game->player_x;
        lok_audio_play_pan(audio, LOK_AUDIO_ENEMY_ATTACK,
                           fmaxf(-0.85f, fminf(0.85f, dx / 200.0f)));
    }
    if (before.tool_effect_timer <= 0.0f && game->tool_effect_timer > 0.0f)
        lok_audio_play(audio, lok_audio_cue_for_tool(before.selected_tool));
    if (game->vitality < before.vitality)
        lok_audio_play(audio, LOK_AUDIO_HURT);
    if (lok_enemy_alive_count(game) < lok_enemy_alive_count(&before))
        lok_audio_play(audio, LOK_AUDIO_ENEMY_DEFEAT);
    else if (lok_enemy_vitality_total(game) <
             lok_enemy_vitality_total(&before))
        lok_audio_play(audio, LOK_AUDIO_ENEMY_HIT);
    if (!before.encounter_cleared && game->encounter_cleared) {
        const lok_world_room *room = lok_world_room_at(game->current_room);
        lok_audio_play(audio, room != NULL && room->boss ?
                       LOK_AUDIO_BOSS_DEFEAT : LOK_AUDIO_ENCOUNTER_CLEAR);
        lok_app_enter_play_audio(app);
    }
    if (lok_enemy_boss_phase_total(game) >
        lok_enemy_boss_phase_total(&before))
        lok_audio_play(audio, LOK_AUDIO_BOSS_PHASE);
    if (game->circuit_keys < before.circuit_keys)
        lok_audio_play(audio, LOK_AUDIO_DOOR_OPEN);
    else if (game->circuit_keys > before.circuit_keys &&
             ((game->world_flags ^ before.world_flags) &
              (uint64_t)LOK_WORLD_FLAG_CIRCUIT_KEY) == 0u)
        lok_audio_play(audio, LOK_AUDIO_PICKUP_KEY);
    if (strcmp(game->notice, "LOCAL CIRCUIT KEY REQUIRED") == 0 &&
        (strcmp(before.notice, game->notice) != 0 ||
         before.notice_timer <= LOK_TICK_SECONDS))
        lok_audio_play(audio, LOK_AUDIO_DOOR_LOCKED);
    if (before.minigame_kind == LOK_MINIGAME_NONE &&
        game->minigame_kind != LOK_MINIGAME_NONE) {
        lok_audio_play(audio, LOK_AUDIO_MINIGAME_START);
    } else if (before.minigame_phase == LOK_MINIGAME_PHASE_PLAY &&
               game->minigame_phase == LOK_MINIGAME_PHASE_RESULT) {
        lok_audio_play(audio, game->minigame_result_medal ?
                       LOK_AUDIO_MINIGAME_MEDAL : LOK_AUDIO_MINIGAME_FAIL);
    } else if (game->minigame_kind != LOK_MINIGAME_NONE &&
               game->minigame_phase == LOK_MINIGAME_PHASE_PLAY &&
               game->minigame_score > before.minigame_score) {
        lok_audio_play(audio, LOK_AUDIO_MINIGAME_SCORE);
    }
    if (game->current_room != before.current_room) {
        const lok_world_room *next = lok_world_room_at(game->current_room);
        bool echo_after = next != NULL && strcmp(next->layer, "echo") == 0;
        if (echo_after != echo_before)
            lok_audio_play(audio, echo_after ? LOK_AUDIO_PHASE_ENTER :
                                               LOK_AUDIO_PHASE_RETURN);
        else if (strcmp(game->notice, "BEACON TRANSIT COMPLETE") == 0)
            lok_audio_play(audio, LOK_AUDIO_TRANSIT);
    }
    if (game->world_flags != before.world_flags) {
        uint64_t gained = game->world_flags & ~before.world_flags;
        if ((gained & ((uint64_t)LOK_WORLD_FLAG_LEAF_SIGIL |
                       (uint64_t)LOK_WORLD_FLAG_WAVE_SIGIL |
                       (uint64_t)LOK_WORLD_FLAG_PEAK_SIGIL |
                       (uint64_t)LOK_WORLD_FLAG_RAIL_CORE |
                       (uint64_t)LOK_WORLD_FLAG_CROWN_CORE |
                       (uint64_t)LOK_WORLD_FLAG_COMMON_HEARTH_LIT)) != 0u)
            lok_audio_play(audio, LOK_AUDIO_BEACON_RESTORED);
        if ((gained & ((uint64_t)LOK_WORLD_FLAG_COLD_SPARK_CLEARED |
                       (uint64_t)LOK_WORLD_FLAG_BEAM_EMITTER |
                       (uint64_t)LOK_WORLD_FLAG_CINDER_CHARGES |
                       (uint64_t)LOK_WORLD_FLAG_FORGE_PAWS |
                       (uint64_t)LOK_WORLD_FLAG_MAGLINE |
                       (uint64_t)LOK_WORLD_FLAG_LEAF_SIGIL |
                       (uint64_t)LOK_WORLD_FLAG_WAVE_SIGIL |
                       (uint64_t)LOK_WORLD_FLAG_PEAK_SIGIL |
                       (uint64_t)LOK_WORLD_FLAG_ECHO_STABILIZER |
                       (uint64_t)LOK_WORLD_FLAG_PHASE_DIAL |
                       (uint64_t)LOK_WORLD_FLAG_TUNER_WHISTLE |
                       (uint64_t)LOK_WORLD_FLAG_HEARTH_PRISM |
                       (uint64_t)LOK_WORLD_FLAG_ARCSTEP_SOLES |
                       (uint64_t)LOK_WORLD_FLAG_RAIL_CORE |
                       (uint64_t)LOK_WORLD_FLAG_CROWN_CORE |
                       (uint64_t)LOK_WORLD_FLAG_SOVEREIGN_DEFEATED |
                       (uint64_t)LOK_WORLD_FLAG_COMMON_HEARTH_LIT)) != 0u)
            lok_audio_play(audio, LOK_AUDIO_OBJECTIVE);
    }
    if (game->sparks > before.sparks)
        lok_audio_play(audio, LOK_AUDIO_PICKUP_SPARK);
    if (game->rifle_charge > before.rifle_charge)
        lok_audio_play(audio, LOK_AUDIO_REFILL);
    if (!before.dialogue_active && game->dialogue_active)
        lok_audio_play(audio, LOK_AUDIO_UI_DIALOGUE);
    if (!before.shop_active && game->shop_active)
        lok_audio_play(audio, LOK_AUDIO_SHOP_OPEN);
    {
        lok_audio_cue queued;
        while (lok_game_take_cue(game, &queued)) lok_audio_play(audio, queued);
    }
    {
        lok_audio_cue footstep;
        if (lok_game_take_footstep(game, &footstep))
            lok_audio_play(audio, footstep);
    }
    if (!before.inventory_active && game->inventory_active)
        lok_audio_play(audio, LOK_AUDIO_UI_INVENTORY_OPEN);
    if (before.inventory_active && !game->inventory_active)
        lok_audio_play(audio, LOK_AUDIO_UI_INVENTORY_CLOSE);
    if (before.shop_active && game->shop_active &&
        strcmp(before.shop_message, game->shop_message) != 0)
        lok_audio_play(audio, game->sparks < before.sparks ?
                       LOK_AUDIO_PURCHASE : LOK_AUDIO_PURCHASE_DENIED);
    if (game->current_room != before.current_room ||
        game->minigame_kind != before.minigame_kind ||
        (game->vitality <= 0) != (before.vitality <= 0) ||
        ((game->world_flags ^ before.world_flags) &
         (uint64_t)LOK_WORLD_FLAG_COMMON_HEARTH_LIT) != 0u)
        lok_app_enter_play_audio(app);
    /* Progress autosaves the moment it happens, as before the overhaul. */
    if (game->current_room != before.current_room ||
        game->world_flags != before.world_flags ||
        game->story_events != before.story_events ||
        game->sparks != before.sparks ||
        game->circuit_keys != before.circuit_keys ||
        game->selected_tool != before.selected_tool ||
        game->canister_slots != before.canister_slots ||
        memcmp(before.canister_contents, game->canister_contents,
               sizeof before.canister_contents) != 0 ||
        lok_words_differ(before.cleared_rooms, game->cleared_rooms,
                         LOK_WORLD_ROOM_WORDS) ||
        lok_words_differ(before.collected_pickups, game->collected_pickups,
                         LOK_WORLD_PICKUP_WORDS) ||
        lok_words_differ(before.opened_exits, game->opened_exits,
                         LOK_WORLD_EXIT_WORDS) ||
        lok_words_differ(before.inspected_exits, game->inspected_exits,
                         LOK_WORLD_EXIT_WORDS) ||
        memcmp(before.minigame_records, game->minigame_records,
               sizeof before.minigame_records) != 0)
        lok_app_save(app, NULL, 0u);
}

static void lok_app_demo_step(lok_app *app)
{
    lok_input pilot;
    lok_game before = app->demo_game;
    lok_demo_pilot(&app->demo, &app->demo_game, &pilot, LOK_TICK_SECONDS);
    lok_game_update(&app->demo_game, &pilot, LOK_TICK_SECONDS);
    lok_fx_observe(&app->fx, &before, &app->demo_game);
    {
        lok_audio_cue cue;
        while (lok_game_take_cue(&app->demo_game, &cue)) {
        }
        (void)lok_game_take_footstep(&app->demo_game, &cue);
    }
    if (!lok_demo_advance(&app->demo, &app->demo_game, LOK_TICK_SECONDS))
        lok_app_stop_demo(app);
}

/* ------------------------------------------------------------------ */
/* Frame                                                                */
/* ------------------------------------------------------------------ */

static void lok_app_render(lok_app *app)
{
    lok_renderer *renderer = &app->renderer;
    renderer->ui_time = app->shell.clock;
    if (app->demo_active) {
        renderer->fx = &app->fx;
        renderer->hit_count = 0u;
        lok_render_frame(renderer, &app->demo_game);
    } else if (app->cinematic.active) {
        renderer->hit_count = 0u;
        lok_render_cinematic(renderer, &app->cinematic);
    } else if (app->shell.screen != LOK_SHELL_PLAYING) {
        renderer->fx = &app->fx;
        lok_render_shell(renderer, &app->shell, &app->settings,
                         app->game_loaded ? &app->game : NULL);
    } else if (app->map_active) {
        renderer->hit_count = 0u;
        lok_render_map(renderer, &app->game, app->map_echo_layer);
    } else {
        renderer->fx = &app->fx;
        renderer->hit_count = 0u;
        lok_render_frame(renderer, &app->game);
    }
}

static void lok_app_teardown(lok_app *app, kilix_game_signal_scope *signals)
{
    lok_cinematic_destroy(&app->cinematic);
    lok_audio_shutdown(&app->audio);
    lok_renderer_destroy(&app->renderer);
    lok_terminal_stop();
    kilix_game_signals_restore(signals);
}

int lok_app_run(const char *requested_scene, bool requested_sequence,
                bool force_cinematic)
{
    static lok_app app_storage;
    lok_app *app = &app_storage;
    kilix_game_signal_scope signals;
    kilix_game_clock clock;
    kilix_game_clock_options clock_options;
    uint64_t runtime_step = 0u;
    uint64_t last_presented_step = UINT64_MAX;
    int width;
    int height;
    bool stopped_by_signal;
    bool quit_key = false;

    (void)memset(app, 0, sizeof *app);
    (void)memset(&signals, 0, sizeof signals);
    (void)lok_settings_load(&app->settings, NULL);
    {
        int max_width;
        int max_height;
        lok_settings_frame_cap(&app->settings, &max_width, &max_height);
        lok_terminal_configure(max_width, max_height,
                               app->settings.transport);
    }
    if (!lok_terminal_start(&width, &height)) {
        (void)fprintf(stderr, "legend-of-kilix: terminal start failed: %s\n",
                      strerror(errno));
        return 1;
    }
    if (!kilix_game_signals_install(&signals)) {
        lok_terminal_stop();
        (void)fprintf(stderr, "legend-of-kilix: signal scope failed\n");
        return 1;
    }
    if (!lok_renderer_init(&app->renderer, width, height)) {
        lok_terminal_stop();
        kilix_game_signals_restore(&signals);
        (void)fprintf(
            stderr, "legend-of-kilix: renderer initialization failed%s%s\n",
            lok_renderer_asset_error(&app->renderer)[0] != '\0' ? ": " : "",
            lok_renderer_asset_error(&app->renderer));
        return 1;
    }
    if (!lok_audio_init(&app->audio, true)) {
        lok_renderer_destroy(&app->renderer);
        lok_terminal_stop();
        kilix_game_signals_restore(&signals);
        (void)fprintf(stderr, "legend-of-kilix: audio initialization failed\n");
        return 1;
    }
    if (!lok_cinematic_init(&app->cinematic, NULL)) {
        lok_audio_shutdown(&app->audio);
        lok_renderer_destroy(&app->renderer);
        lok_terminal_stop();
        kilix_game_signals_restore(&signals);
        (void)fprintf(stderr, "legend-of-kilix: %s\n",
                      lok_cinematic_error(&app->cinematic));
        return 1;
    }
    lok_fx_init(&app->fx, UINT32_C(0x51ed270b));
    app->renderer.fx = &app->fx;
    lok_shell_init(&app->shell);
    lok_game_init(&app->game);
    lok_app_apply_settings(app);
    lok_app_refresh_slots(app);
    lok_shell_open_title(&app->shell);
    {
        bool unreadable = false;
        unsigned int slot;
        for (slot = 0u; slot < 3u; ++slot)
            unreadable |= app->shell.slots[slot].unreadable;
        if (unreadable)
            lok_shell_set_message(&app->shell,
                                  "ONE OR MORE SAVES ARE UNREADABLE");
    }
    (void)lok_audio_set_scene(&app->audio, force_cinematic ?
                              LOK_MUSIC_SCENE_OVERWORLD :
                              LOK_MUSIC_SCENE_TITLE);
    if (force_cinematic) {
        bool started = requested_sequence ?
            lok_cinematic_start(&app->cinematic, 0u, true) :
            lok_cinematic_start_id(&app->cinematic, requested_scene, false);
        if (!started) {
            char error[256];
            (void)snprintf(error, sizeof error, "%s",
                           lok_cinematic_error(&app->cinematic));
            lok_app_teardown(app, &signals);
            (void)fprintf(stderr, "legend-of-kilix: %s\n", error);
            return 1;
        }
        app->cinematic_from_title = true;
        app->shell.screen = LOK_SHELL_PLAYING;
    }
    kilix_game_clock_options_init(&clock_options);
    clock_options.step_ns = KILIX_GAME_NANOSECONDS_PER_SECOND /
                            LOK_SIMULATION_HZ;
    if (!kilix_game_clock_init(&clock, &clock_options)) {
        lok_app_teardown(app, &signals);
        (void)fprintf(stderr, "legend-of-kilix: clock initialization failed\n");
        return 1;
    }
    app->redraw = true;

    while (!app->quit && !quit_key &&
           !kilix_game_signals_requested(&signals)) {
        lok_input input;
        kilix_game_frame frame;
        uint32_t step;
        int resized_width;
        int resized_height;
        int64_t now;

        if (!lok_terminal_poll(&input, &quit_key)) break;
        if (quit_key && app->game_loaded) lok_app_save(app, NULL, 0u);
        app->renderer.pointer_active = input.pointer_valid;
        app->renderer.pointer_x = input.pointer_x;
        app->renderer.pointer_y = input.pointer_y;
        if (input.pointer_moved) app->redraw = true;
        if (input.mute_pressed) {
            app->settings.muted = !app->settings.muted;
            lok_audio_set_muted(&app->audio, app->settings.muted);
            (void)lok_settings_save(&app->settings, NULL);
            input.mute_pressed = false;
        }

        if (app->demo_active) {
            if (input.any_pressed) {
                lok_app_stop_demo(app);
                app->shell.idle_seconds = 0.0f;
            }
        } else if (app->cinematic.active) {
            lok_merge_pending(&app->pending, &input);
        } else if (app->shell.screen != LOK_SHELL_PLAYING) {
            lok_menu_input menu;
            lok_menu_from_input(app, &input, &menu);
            if (app->shell.screen == LOK_SHELL_PAUSE && input.pause_pressed)
                menu.back = true;
            if (app->shell.screen == LOK_SHELL_CONTROLS && input.help_pressed)
                menu.back = true;
            lok_app_shell_result(app, lok_shell_handle(&app->shell,
                                                        &app->settings,
                                                        &menu));
            if (menu.any || menu.hover >= 0) app->redraw = true;
            (void)memset(&app->pending, 0, sizeof app->pending);
        } else if (app->map_active) {
            lok_app_map_input(app, &input);
            (void)memset(&app->pending, 0, sizeof app->pending);
        } else {
            lok_app_play_input(app, &input);
            if (app->shell.screen == LOK_SHELL_PLAYING && !app->map_active)
                lok_merge_pending(&app->pending, &input);
        }

        now = kilix_game_monotonic_ns();
        frame = kilix_game_clock_advance(&clock, now);
        for (step = 0u; step < frame.steps; ++step) {
            lok_shell_result tick =
                lok_shell_tick(&app->shell, LOK_TICK_SECONDS);
            if (!app->demo_active && !app->cinematic.active &&
                app->shell.screen == LOK_SHELL_TITLE)
                lok_app_shell_result(app, tick);
            if (app->demo_active) {
                app->renderer.demo_time += LOK_TICK_SECONDS;
                if (!lok_fx_transition_active(&app->fx))
                    lok_app_demo_step(app);
                lok_fx_update(&app->fx, &app->demo_game, LOK_TICK_SECONDS);
            } else if (app->cinematic.active) {
                lok_cinematic_update(&app->cinematic, &app->pending,
                                     LOK_TICK_SECONDS);
                if (!app->cinematic.active) {
                    app->redraw = true;
                    if (app->cinematic_from_title && !force_cinematic) {
                        app->cinematic_from_title = false;
                        lok_app_refresh_slots(app);
                        lok_shell_open_title(&app->shell);
                        (void)lok_audio_set_scene(&app->audio,
                                                  LOK_MUSIC_SCENE_TITLE);
                    } else if (force_cinematic) {
                        app->quit = true;
                    } else {
                        lok_app_enter_play_audio(app);
                    }
                }
            } else if (app->shell.screen == LOK_SHELL_PLAYING &&
                       app->game_loaded && !app->map_active) {
                if (!lok_fx_transition_active(&app->fx))
                    lok_app_campaign_step(app);
                lok_fx_update(&app->fx, &app->game, LOK_TICK_SECONDS);
            }
            lok_audio_update(&app->audio, LOK_TICK_SECONDS);
            lok_consume_edges(&app->pending);
            runtime_step += 1u;
        }

        if (lok_terminal_check_resize(&resized_width, &resized_height)) {
            if (!lok_renderer_resize(&app->renderer, resized_width,
                                     resized_height))
                break;
            width = resized_width;
            height = resized_height;
            app->redraw = true;
        }

        if (app->redraw || runtime_step / 2u != last_presented_step / 2u) {
            const uint8_t *pixels;
            lok_app_render(app);
            pixels = lok_renderer_pixels(&app->renderer);
            if (pixels == NULL ||
                !lok_terminal_present(pixels, width, height))
                break;
            app->redraw = false;
            last_presented_step = runtime_step;
        }
        if (frame.steps == 0u)
            (void)kilix_game_sleep_until_ns(now + INT64_C(1000000));
    }

    stopped_by_signal = kilix_game_signals_requested(&signals);
    if (app->game_loaded) lok_app_save(app, NULL, 0u);
    (void)lok_settings_save(&app->settings, NULL);
    lok_app_teardown(app, &signals);
    return app->quit || quit_key || stopped_by_signal ? 0 : 1;
}
