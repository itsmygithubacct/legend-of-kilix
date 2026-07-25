#include "legend_of_kilix.h"

#include "kilix_game_kit.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void lok_print_usage(FILE *stream, const char *program)
{
    (void)fprintf(stream,
                  "usage: %s [--help | --smoke-test | --audio-test | "
                  "--route-test | --snapshot FILE | "
                  "--title-snapshot FILE | --map-snapshot FILE | "
                  "--cinematic [SCENE|all] | "
                  "--cinematic-test | "
                  "--cinematic-snapshot SCENE FILE]\n",
                  program);
}

static int lok_headless_route_test(void)
{
    uint64_t visited[LOK_WORLD_ROOM_WORDS] = {0u};
    uint64_t final_flags = 0u;
    size_t visited_count = 0u;
    size_t room_index;
    char error[256];
    if (!lok_world_catalog_validate(error, sizeof error) ||
        !lok_world_progression_reachable(
            LOK_WORLD_FLAG_NONE, visited,
            sizeof visited / sizeof visited[0], &final_flags)) {
        (void)fprintf(stderr, "legend-of-kilix: route audit failed: %s\n",
                      error[0] != '\0' ? error : "unreachable campaign");
        return 1;
    }
    for (room_index = 0u;
         room_index < lok_world_room_count; ++room_index)
        if ((visited[room_index / 64u] &
             (UINT64_C(1) << (room_index % 64u))) != 0u)
            ++visited_count;
    if (visited_count != lok_world_room_count ||
        (final_flags &
         ((uint64_t)LOK_WORLD_FLAG_SALVAGED_RIFLE |
          (uint64_t)LOK_WORLD_FLAG_ECHO_SCANNER |
          (uint64_t)LOK_WORLD_FLAG_CIRCUIT_KEY |
          (uint64_t)LOK_WORLD_FLAG_COLD_SPARK_CLEARED |
          (uint64_t)LOK_WORLD_FLAG_BEAM_EMITTER)) !=
         ((uint64_t)LOK_WORLD_FLAG_SALVAGED_RIFLE |
          (uint64_t)LOK_WORLD_FLAG_ECHO_SCANNER |
          (uint64_t)LOK_WORLD_FLAG_CIRCUIT_KEY |
          (uint64_t)LOK_WORLD_FLAG_COLD_SPARK_CLEARED |
          (uint64_t)LOK_WORLD_FLAG_BEAM_EMITTER)) {
        (void)fprintf(stderr,
                      "legend-of-kilix: route audit is incomplete\n");
        return 1;
    }
    (void)printf(
        "PASS: route rooms=%zu flags=%016llx world_sha256=%s\n",
        visited_count, (unsigned long long)final_flags,
        lok_world_source_sha256);
    return 0;
}

static int lok_ui_snapshot(bool title, const char *path)
{
    lok_game game;
    lok_renderer renderer;
    uint64_t hash;
    size_t index;
    lok_game_init(&game);
    if (!lok_renderer_init(&renderer, 1280, 800)) {
        (void)fprintf(stderr,
                      "legend-of-kilix: renderer initialization failed\n");
        return 1;
    }
    if (title) {
        lok_render_title(&renderer, true, true, "");
    } else {
        for (index = 0u;
             index < lok_world_room_count && index < 8u; ++index)
            (void)lok_game_enter_room(
                &game, index, 256.0f, 176.0f);
        lok_render_map(&renderer, &game);
    }
    hash = lok_renderer_hash(&renderer);
    if (!lok_renderer_write_ppm(&renderer, path)) {
        (void)fprintf(stderr, "legend-of-kilix: could not write %s: %s\n",
                      path, strerror(errno));
        lok_renderer_destroy(&renderer);
        return 1;
    }
    (void)printf("PASS: ui=%s frame_hash=%016llx snapshot=%s\n",
                 title ? "title" : "map",
                 (unsigned long long)hash, path);
    lok_renderer_destroy(&renderer);
    return hash == 0u ? 1 : 0;
}

static int lok_headless_run(const char *snapshot_path)
{
    lok_game game;
    lok_renderer renderer;
    lok_input input;
    int tick;
    uint64_t hash;

    lok_game_init(&game);
    (void)memset(&input, 0, sizeof input);
    for (tick = 0; tick < 180; ++tick) {
        input.move_x = tick < 60 ? 1 : 0;
        input.move_y = tick >= 60 && tick < 120 ? -1 : 0;
        input.attack_pressed = tick == 12 || tick == 96;
        lok_game_update(&game, &input, LOK_TICK_SECONDS);
    }
    if (!lok_renderer_init(&renderer, 640, 400)) {
        (void)fprintf(
            stderr, "legend-of-kilix: renderer initialization failed%s%s\n",
            lok_renderer_asset_error(&renderer)[0] != '\0' ? ": " : "",
            lok_renderer_asset_error(&renderer));
        return 1;
    }
    lok_render_frame(&renderer, &game);
    hash = lok_renderer_hash(&renderer);
    if (snapshot_path != NULL &&
        !lok_renderer_write_ppm(&renderer, snapshot_path)) {
        (void)fprintf(stderr, "legend-of-kilix: could not write %s: %s\n",
                      snapshot_path, strerror(errno));
        lok_renderer_destroy(&renderer);
        return 1;
    }
    (void)printf("PASS: ticks=%llu attack=%d vitality=%d/%d charge=%d/%d "
                 "frame_hash=%016llx%s%s\n",
                 (unsigned long long)game.simulation_tick,
                 (int)game.last_attack, game.vitality,
                 game.maximum_vitality, game.rifle_charge,
                 game.maximum_rifle_charge, (unsigned long long)hash,
                 snapshot_path != NULL ? " snapshot=" : "",
                 snapshot_path != NULL ? snapshot_path : "");
    lok_renderer_destroy(&renderer);
    return hash == 0u ? 1 : 0;
}

static int lok_cinematic_headless_test(void)
{
    lok_cinematic cinematic;
    lok_renderer renderer;
    uint64_t hashes[LOK_CINEMATIC_MAX_SCENES];
    uint64_t aggregate = UINT64_C(1469598103934665603);
    size_t maximum_decoded = 0u;
    size_t index;

    (void)memset(&cinematic, 0, sizeof cinematic);
    if (!lok_cinematic_init(&cinematic, "")) {
        (void)fprintf(stderr, "legend-of-kilix: %s\n",
                      lok_cinematic_error(&cinematic));
        return 1;
    }
    if (!lok_renderer_init(&renderer, 640, 400)) {
        (void)fprintf(stderr,
                      "legend-of-kilix: renderer initialization failed\n");
        lok_cinematic_destroy(&cinematic);
        return 1;
    }
    for (index = 0u; index < cinematic.scene_count; ++index) {
        size_t prior;

        cinematic.reduced_motion = true;
        if (!lok_cinematic_start(&cinematic, index, false) ||
            !kilix_asset_image_is_valid(&cinematic.plate) ||
            cinematic.plate.width != cinematic.scenes[index].width ||
            cinematic.plate.height != cinematic.scenes[index].height) {
            (void)fprintf(stderr, "legend-of-kilix: %s\n",
                          lok_cinematic_error(&cinematic));
            lok_renderer_destroy(&renderer);
            lok_cinematic_destroy(&cinematic);
            return 1;
        }
        if (cinematic.plate.byte_count > maximum_decoded) {
            maximum_decoded = cinematic.plate.byte_count;
        }
        lok_render_cinematic(&renderer, &cinematic);
        hashes[index] = lok_renderer_hash(&renderer);
        if (hashes[index] == 0u) {
            (void)fprintf(stderr,
                          "legend-of-kilix: empty cinematic frame\n");
            lok_renderer_destroy(&renderer);
            lok_cinematic_destroy(&cinematic);
            return 1;
        }
        for (prior = 0u; prior < index; ++prior) {
            if (hashes[index] == hashes[prior]) {
                (void)fprintf(stderr,
                              "legend-of-kilix: duplicate cinematic frame\n");
                lok_renderer_destroy(&renderer);
                lok_cinematic_destroy(&cinematic);
                return 1;
            }
        }
        aggregate ^= hashes[index];
        aggregate *= UINT64_C(1099511628211);
        lok_cinematic_cancel(&cinematic);
        if (kilix_asset_image_is_valid(&cinematic.plate)) {
            (void)fprintf(stderr,
                          "legend-of-kilix: cinematic plate was retained\n");
            lok_renderer_destroy(&renderer);
            lok_cinematic_destroy(&cinematic);
            return 1;
        }
    }
    (void)printf("PASS: cinematic-scenes=%zu max-decoded-bytes=%zu "
                 "sequence-hash=%016llx\n",
                 cinematic.scene_count, maximum_decoded,
                 (unsigned long long)aggregate);
    lok_renderer_destroy(&renderer);
    lok_cinematic_destroy(&cinematic);
    return 0;
}

static int lok_cinematic_snapshot(const char *scene_id, const char *path)
{
    lok_cinematic cinematic;
    lok_renderer renderer;
    uint64_t hash;

    (void)memset(&cinematic, 0, sizeof cinematic);
    if (!lok_cinematic_init(&cinematic, "")) {
        (void)fprintf(stderr, "legend-of-kilix: %s\n",
                      lok_cinematic_error(&cinematic));
        return 1;
    }
    cinematic.reduced_motion = true;
    if (!lok_cinematic_start_id(&cinematic, scene_id, false)) {
        (void)fprintf(stderr, "legend-of-kilix: %s\n",
                      lok_cinematic_error(&cinematic));
        lok_cinematic_destroy(&cinematic);
        return 1;
    }
    if (!lok_renderer_init(&renderer, 1280, 800)) {
        (void)fprintf(stderr,
                      "legend-of-kilix: renderer initialization failed\n");
        lok_cinematic_destroy(&cinematic);
        return 1;
    }
    lok_render_cinematic(&renderer, &cinematic);
    hash = lok_renderer_hash(&renderer);
    if (!lok_renderer_write_ppm(&renderer, path)) {
        (void)fprintf(stderr, "legend-of-kilix: could not write %s: %s\n",
                      path, strerror(errno));
        lok_renderer_destroy(&renderer);
        lok_cinematic_destroy(&cinematic);
        return 1;
    }
    (void)printf("PASS: cinematic=%s frame_hash=%016llx snapshot=%s\n",
                 scene_id, (unsigned long long)hash, path);
    lok_renderer_destroy(&renderer);
    lok_cinematic_destroy(&cinematic);
    return hash == 0u ? 1 : 0;
}

static void lok_merge_pending_input(lok_input *pending,
                                    const lok_input *current)
{
    pending->move_x = current->move_x;
    pending->move_y = current->move_y;
    pending->attack_pressed = pending->attack_pressed ||
                              current->attack_pressed;
    pending->interact_pressed = pending->interact_pressed ||
                                current->interact_pressed;
    pending->cinematic_confirm_pressed =
        pending->cinematic_confirm_pressed ||
        current->cinematic_confirm_pressed;
    pending->cinematic_previous_pressed =
        pending->cinematic_previous_pressed ||
        current->cinematic_previous_pressed;
    pending->cinematic_gallery_pressed =
        pending->cinematic_gallery_pressed ||
        current->cinematic_gallery_pressed;
    pending->cinematic_cancel_pressed =
        pending->cinematic_cancel_pressed ||
        current->cinematic_cancel_pressed;
    pending->cinematic_motion_pressed =
        pending->cinematic_motion_pressed ||
        current->cinematic_motion_pressed;
    pending->cinematic_skip_held = current->cinematic_skip_held;
    pending->menu_up_pressed = pending->menu_up_pressed ||
                              current->menu_up_pressed;
    pending->menu_down_pressed = pending->menu_down_pressed ||
                                current->menu_down_pressed;
    pending->map_pressed = pending->map_pressed ||
                          current->map_pressed;
    pending->pause_pressed = pending->pause_pressed ||
                            current->pause_pressed;
    pending->inventory_pressed = pending->inventory_pressed ||
                                current->inventory_pressed;
    pending->mute_pressed = pending->mute_pressed ||
                           current->mute_pressed;
}

static void lok_consume_edge_input(lok_input *input)
{
    input->attack_pressed = false;
    input->interact_pressed = false;
    input->cinematic_confirm_pressed = false;
    input->cinematic_previous_pressed = false;
    input->cinematic_gallery_pressed = false;
    input->cinematic_cancel_pressed = false;
    input->cinematic_motion_pressed = false;
    input->menu_up_pressed = false;
    input->menu_down_pressed = false;
    input->map_pressed = false;
    input->pause_pressed = false;
    input->inventory_pressed = false;
    input->mute_pressed = false;
}

static lok_music_scene lok_music_for_game(const lok_game *game)
{
    const lok_world_room *room =
        lok_world_room_at(game->current_room);
    if (room == NULL) return LOK_MUSIC_SCENE_OVERWORLD;
    if (room->boss && !game->encounter_cleared)
        return LOK_MUSIC_SCENE_BOSS;
    if (room->kind == LOK_WORLD_SETTLEMENT)
        return LOK_MUSIC_SCENE_SETTLEMENT;
    if (room->kind == LOK_WORLD_CAVE ||
        room->kind == LOK_WORLD_LAIR)
        return LOK_MUSIC_SCENE_LAIR;
    return LOK_MUSIC_SCENE_OVERWORLD;
}

static int lok_enemy_vitality_total(const lok_game *game)
{
    int total = 0;
    size_t index;
    for (index = 0u; index < game->enemy_count; ++index)
        if (game->enemies[index].alive)
            total += game->enemies[index].vitality;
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

static int lok_interactive_run(const char *requested_scene,
                               bool requested_sequence,
                               bool force_cinematic)
{
    kilix_game_signal_scope signals;
    lok_game game;
    lok_audio audio;
    lok_cinematic cinematic;
    lok_renderer renderer;
    lok_input current_input;
    lok_input pending_input;
    kilix_game_clock clock;
    kilix_game_clock_options clock_options;
    bool quit_requested = false;
    bool first_frame = true;
    bool title_active = !force_cinematic;
    bool title_has_save = false;
    bool title_continue_selected = false;
    bool map_active = false;
    bool pause_active = false;
    bool game_started = false;
    char title_message[128] = "";
    char pause_message[128] = "";
    uint64_t last_presented_step = UINT64_MAX;
    uint64_t runtime_step = 0u;
    int width;
    int height;
    bool stopped_by_signal;

    (void)memset(&signals, 0, sizeof signals);
    (void)memset(&audio, 0, sizeof audio);
    (void)memset(&cinematic, 0, sizeof cinematic);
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
    if (!lok_renderer_init(&renderer, width, height)) {
        lok_terminal_stop();
        kilix_game_signals_restore(&signals);
        (void)fprintf(
            stderr, "legend-of-kilix: renderer initialization failed%s%s\n",
            lok_renderer_asset_error(&renderer)[0] != '\0' ? ": " : "",
            lok_renderer_asset_error(&renderer));
        return 1;
    }
    if (!lok_audio_init(&audio, true)) {
        lok_renderer_destroy(&renderer);
        lok_terminal_stop();
        kilix_game_signals_restore(&signals);
        (void)fprintf(stderr, "legend-of-kilix: audio initialization failed\n");
        return 1;
    }
    (void)lok_audio_set_scene(
        &audio, force_cinematic ?
        LOK_MUSIC_SCENE_OVERWORLD : LOK_MUSIC_SCENE_TITLE);
    if (!lok_cinematic_init(&cinematic, NULL)) {
        lok_audio_shutdown(&audio);
        lok_renderer_destroy(&renderer);
        lok_terminal_stop();
        kilix_game_signals_restore(&signals);
        (void)fprintf(stderr, "legend-of-kilix: %s\n",
                      lok_cinematic_error(&cinematic));
        return 1;
    }

    lok_game_init(&game);
    if (!force_cinematic) {
        lok_game saved_game;
        lok_save_status save_status =
            lok_game_load_slot(&saved_game, 1u, NULL, NULL, 0u);
        title_has_save = save_status == LOK_SAVE_OK;
        title_continue_selected = title_has_save;
        if (save_status == LOK_SAVE_CORRUPT ||
            save_status == LOK_SAVE_INVALID) {
            (void)snprintf(title_message, sizeof title_message,
                           "SAVE UNREADABLE - NEW GAME AVAILABLE");
        }
    }
    if (force_cinematic) {
        bool started = requested_sequence ?
                       lok_cinematic_start(&cinematic, 0u, true) :
                       lok_cinematic_start_id(&cinematic, requested_scene,
                                              false);

        if (!started) {
            char cinematic_error[256];

            (void)snprintf(cinematic_error, sizeof cinematic_error, "%s",
                           lok_cinematic_error(&cinematic));
            lok_cinematic_destroy(&cinematic);
            lok_audio_shutdown(&audio);
            lok_renderer_destroy(&renderer);
            lok_terminal_stop();
            kilix_game_signals_restore(&signals);
            (void)fprintf(stderr, "legend-of-kilix: %s\n",
                          cinematic_error);
            return 1;
        }
    }
    (void)memset(&pending_input, 0, sizeof pending_input);
    kilix_game_clock_options_init(&clock_options);
    clock_options.step_ns = KILIX_GAME_NANOSECONDS_PER_SECOND /
                            LOK_SIMULATION_HZ;
    if (!kilix_game_clock_init(&clock, &clock_options)) {
        lok_cinematic_destroy(&cinematic);
        lok_audio_shutdown(&audio);
        lok_renderer_destroy(&renderer);
        lok_terminal_stop();
        kilix_game_signals_restore(&signals);
        (void)fprintf(stderr, "legend-of-kilix: clock initialization failed\n");
        return 1;
    }

    while (!quit_requested && !kilix_game_signals_requested(&signals)) {
        kilix_game_frame frame;
        uint32_t step;
        int resized_width;
        int resized_height;
        int64_t now;

        if (!lok_terminal_poll(&current_input, &quit_requested)) {
            break;
        }
        if (current_input.mute_pressed) {
            lok_audio_set_muted(
                &audio, !lok_audio_is_muted(&audio));
            current_input.mute_pressed = false;
        }
        if (title_active) {
            bool confirm =
                current_input.cinematic_confirm_pressed ||
                current_input.interact_pressed;
            if (current_input.cinematic_cancel_pressed) {
                quit_requested = true;
            } else if (title_has_save &&
                       (current_input.menu_up_pressed ||
                        current_input.menu_down_pressed)) {
                title_continue_selected =
                    !title_continue_selected;
                lok_audio_play(&audio, LOK_AUDIO_UI_CURSOR);
                first_frame = true;
            } else if (confirm) {
                bool started = false;
                lok_audio_play(&audio, LOK_AUDIO_UI_CONFIRM);
                if (title_continue_selected && title_has_save) {
                    lok_save_status save_status = lok_game_load_slot(
                        &game, 1u, NULL, title_message,
                        sizeof title_message);
                    started = save_status == LOK_SAVE_OK;
                    if (!started) {
                        title_has_save = false;
                        title_continue_selected = false;
                    }
                } else {
                    lok_game_init(&game);
                    started =
                        lok_game_save_slot(
                            &game, 1u, NULL, title_message,
                            sizeof title_message) == LOK_SAVE_OK;
                    if (started &&
                        !lok_cinematic_start_id(
                            &cinematic, "opening-crash", false)) {
                        (void)snprintf(
                            title_message, sizeof title_message,
                            "%s", lok_cinematic_error(&cinematic));
                        started = false;
                    }
                }
                if (started) {
                    title_active = false;
                    game_started = true;
                    title_message[0] = '\0';
                    (void)lok_audio_set_scene(
                        &audio, lok_music_for_game(&game));
                }
                first_frame = true;
            }
            (void)memset(&current_input, 0, sizeof current_input);
        } else if (map_active) {
            if (current_input.map_pressed ||
                current_input.cinematic_cancel_pressed) {
                map_active = false;
                lok_audio_play(&audio, LOK_AUDIO_UI_CANCEL);
                first_frame = true;
            }
            (void)memset(&current_input, 0, sizeof current_input);
        } else if (pause_active) {
            if (current_input.cinematic_confirm_pressed ||
                current_input.interact_pressed) {
                lok_save_status save_status = lok_game_save_slot(
                    &game, 1u, NULL, pause_message,
                    sizeof pause_message);
                if (save_status == LOK_SAVE_OK) {
                    (void)snprintf(
                        game.notice, sizeof game.notice, "GAME SAVED");
                    game.notice_timer = 1.8f;
                    lok_audio_play(&audio, LOK_AUDIO_UI_SAVE);
                    pause_active = false;
                }
                first_frame = true;
            } else if (current_input.pause_pressed ||
                       current_input.cinematic_cancel_pressed) {
                pause_active = false;
                lok_audio_play(&audio, LOK_AUDIO_UI_CANCEL);
                pause_message[0] = '\0';
                first_frame = true;
            }
            (void)memset(&current_input, 0, sizeof current_input);
        } else if (!cinematic.active &&
                   current_input.cinematic_cancel_pressed &&
                   !game.dialogue_active &&
                   !game.shop_active) {
            pause_active = true;
            lok_audio_play(&audio, LOK_AUDIO_UI_CONFIRM);
            current_input.cinematic_cancel_pressed = false;
            first_frame = true;
        } else if (!cinematic.active && current_input.map_pressed) {
            map_active = true;
            lok_audio_play(&audio, LOK_AUDIO_UI_CONFIRM);
            current_input.map_pressed = false;
            first_frame = true;
        } else if (!cinematic.active && current_input.pause_pressed) {
            pause_active = true;
            lok_audio_play(&audio, LOK_AUDIO_UI_CONFIRM);
            current_input.pause_pressed = false;
            pause_message[0] = '\0';
            first_frame = true;
        }
        if (!title_active && !map_active && !pause_active &&
            !cinematic.active &&
            current_input.cinematic_gallery_pressed) {
            if (!lok_cinematic_start(&cinematic, 0u, true)) {
                break;
            }
            current_input.cinematic_gallery_pressed = false;
            first_frame = true;
        }
        lok_merge_pending_input(&pending_input, &current_input);

        now = kilix_game_monotonic_ns();
        frame = kilix_game_clock_advance(&clock, now);
        for (step = 0u; step < frame.steps; ++step) {
            if (title_active || map_active || pause_active) {
                /* Modal screens deliberately freeze campaign simulation. */
            } else if (cinematic.active) {
                lok_cinematic_update(&cinematic, &pending_input,
                                     LOK_TICK_SECONDS);
            } else {
                bool attack_ready = pending_input.attack_pressed &&
                                    game.attack_cooldown <=
                                    LOK_TICK_SECONDS;
                int vitality_before = game.vitality;
                int charge_before = game.rifle_charge;
                int sparks_before = game.sparks;
                int enemy_vitality_before =
                    lok_enemy_vitality_total(&game);
                size_t enemies_alive_before =
                    lok_enemy_alive_count(&game);
                size_t room_before = game.current_room;
                uint64_t flags_before = game.world_flags;
                uint64_t cleared_before =
                    game.cleared_rooms[0];
                bool dialogue_before = game.dialogue_active;
                bool shop_before = game.shop_active;
                bool encounter_cleared_before =
                    game.encounter_cleared;
                char shop_message_before[sizeof game.shop_message];
                (void)snprintf(
                    shop_message_before, sizeof shop_message_before,
                    "%s", game.shop_message);

                lok_game_update(&game, &pending_input, LOK_TICK_SECONDS);
                if (attack_ready &&
                    game.last_attack != LOK_ATTACK_NONE) {
                    lok_audio_play(
                        &audio,
                        game.last_attack == LOK_ATTACK_LASER ?
                        LOK_AUDIO_LASER : LOK_AUDIO_RIFLE_BUTT);
                }
                if (game.vitality < vitality_before)
                    lok_audio_play(&audio, LOK_AUDIO_HURT);
                if (lok_enemy_alive_count(&game) <
                    enemies_alive_before) {
                    lok_audio_play(&audio, LOK_AUDIO_ENEMY_DEFEAT);
                } else if (lok_enemy_vitality_total(&game) <
                           enemy_vitality_before) {
                    lok_audio_play(&audio, LOK_AUDIO_ENEMY_HIT);
                }
                if (!encounter_cleared_before &&
                    game.encounter_cleared) {
                    const lok_world_room *cleared_room =
                        lok_world_room_at(game.current_room);
                    lok_audio_play(
                        &audio,
                        cleared_room != NULL && cleared_room->boss ?
                        LOK_AUDIO_BOSS_DEFEAT :
                        LOK_AUDIO_ENCOUNTER_CLEAR);
                    (void)lok_audio_set_scene(
                        &audio, lok_music_for_game(&game));
                }
                if (game.world_flags != flags_before) {
                    uint64_t gained =
                        game.world_flags & ~flags_before;
                    if ((gained &
                         (uint64_t)LOK_WORLD_FLAG_BEAM_EMITTER) != 0u)
                        lok_audio_play(&audio, LOK_AUDIO_EMITTER);
                    else if ((gained &
                              (uint64_t)LOK_WORLD_FLAG_CIRCUIT_KEY) != 0u)
                        lok_audio_play(&audio, LOK_AUDIO_PICKUP_KEY);
                    else
                        lok_audio_play(&audio, LOK_AUDIO_PICKUP_TOOL);
                }
                if (game.sparks > sparks_before)
                    lok_audio_play(&audio, LOK_AUDIO_PICKUP_SPARK);
                if (game.rifle_charge > charge_before)
                    lok_audio_play(&audio, LOK_AUDIO_REFILL);
                if (!dialogue_before && game.dialogue_active)
                    lok_audio_play(&audio, LOK_AUDIO_UI_DIALOGUE);
                if (!shop_before && game.shop_active)
                    lok_audio_play(&audio, LOK_AUDIO_SHOP_OPEN);
                if (shop_before && game.shop_active &&
                    strcmp(shop_message_before,
                           game.shop_message) != 0) {
                    lok_audio_play(
                        &audio, game.sparks < sparks_before ?
                        LOK_AUDIO_PURCHASE :
                        LOK_AUDIO_PURCHASE_DENIED);
                }
                if (game.current_room != room_before)
                    (void)lok_audio_set_scene(
                        &audio, lok_music_for_game(&game));
                if (game_started &&
                    (game.current_room != room_before ||
                     game.world_flags != flags_before ||
                     game.cleared_rooms[0] != cleared_before)) {
                    (void)lok_game_save_slot(
                        &game, 1u, NULL, NULL, 0u);
                }
            }
            lok_audio_update(&audio, LOK_TICK_SECONDS);
            lok_consume_edge_input(&pending_input);
            runtime_step += 1u;
        }

        if (lok_terminal_check_resize(&resized_width, &resized_height)) {
            if (!lok_renderer_resize(&renderer, resized_width,
                                     resized_height)) {
                break;
            }
            width = resized_width;
            height = resized_height;
            first_frame = true;
        }

        if (first_frame ||
            runtime_step / 2u != last_presented_step / 2u) {
            const uint8_t *pixels;

            if (title_active) {
                lok_render_title(
                    &renderer, title_has_save,
                    title_continue_selected, title_message);
            } else if (map_active) {
                lok_render_map(&renderer, &game);
            } else if (pause_active) {
                lok_render_pause(
                    &renderer, &game, true, pause_message);
            } else if (cinematic.active) {
                lok_render_cinematic(&renderer, &cinematic);
            } else {
                lok_render_frame(&renderer, &game);
            }
            pixels = lok_renderer_pixels(&renderer);
            if (pixels == NULL ||
                !lok_terminal_present(pixels, width, height)) {
                break;
            }
            first_frame = false;
            last_presented_step = runtime_step;
        }

        if (frame.steps == 0u) {
            (void)kilix_game_sleep_until_ns(now + INT64_C(1000000));
        }
    }

    stopped_by_signal = kilix_game_signals_requested(&signals);
    if (game_started)
        (void)lok_game_save_slot(&game, 1u, NULL, NULL, 0u);
    lok_cinematic_destroy(&cinematic);
    lok_audio_shutdown(&audio);
    lok_renderer_destroy(&renderer);
    lok_terminal_stop();
    kilix_game_signals_restore(&signals);
    return quit_requested || stopped_by_signal ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc == 1) {
        return lok_interactive_run(NULL, false, false);
    }
    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        lok_print_usage(stdout, argv[0]);
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--smoke-test") == 0) {
        return lok_headless_run(NULL);
    }
    if (argc == 2 && strcmp(argv[1], "--audio-test") == 0) {
        size_t cues = 0u;
        size_t variants = 0u;
        if (!lok_audio_selftest(&cues, &variants)) return 1;
        (void)printf("PASS: semantic-audio cues=%zu variants=%zu\n",
                     cues, variants);
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--route-test") == 0) {
        return lok_headless_route_test();
    }
    if (argc == 2 && strcmp(argv[1], "--cinematic-test") == 0) {
        return lok_cinematic_headless_test();
    }
    if (argc == 2 && strcmp(argv[1], "--cinematic") == 0) {
        return lok_interactive_run(NULL, true, true);
    }
    if (argc == 3 && strcmp(argv[1], "--snapshot") == 0) {
        return lok_headless_run(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "--title-snapshot") == 0) {
        return lok_ui_snapshot(true, argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "--map-snapshot") == 0) {
        return lok_ui_snapshot(false, argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "--cinematic") == 0) {
        if (strcmp(argv[2], "all") == 0) {
            return lok_interactive_run(NULL, true, true);
        }
        return lok_interactive_run(argv[2], false, true);
    }
    if (argc == 4 &&
        strcmp(argv[1], "--cinematic-snapshot") == 0) {
        return lok_cinematic_snapshot(argv[2], argv[3]);
    }
    lok_print_usage(stderr, argv[0]);
    return 2;
}
