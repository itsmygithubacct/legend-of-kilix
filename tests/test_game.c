#include "legend_of_kilix.h"
#include "world.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;

#define CHECK(condition, message) \
    do { \
        if (!(condition)) { \
            (void)fprintf(stderr, "FAIL:%d: %s\n", __LINE__, (message)); \
            failures += 1; \
        } \
    } while (0)

static void reset_attack(lok_game *game)
{
    game->attack_cooldown = 0.0f;
    game->rifle_butt_timer = 0.0f;
    game->muzzle_flash_timer = 0.0f;
    game->attack_animation_timer = 0.0f;
    game->laser.active = false;
    game->last_attack = LOK_ATTACK_NONE;
}

static void enter_combat_room(lok_game *game)
{
    size_t room_index;
    lok_game_init(game);
    game->world_flags |=
        (uint64_t)LOK_WORLD_FLAG_SALVAGED_RIFLE;
    room_index = lok_world_find_room("embercross-west");
    CHECK(room_index != SIZE_MAX &&
          lok_game_enter_room(game, room_index, 256.0f, 192.0f),
          "combat test room could not be entered");
}

static void test_attack_decision_table(void)
{
    lok_game game;
    int charge;

    lok_game_init(&game);
    game.world_flags |=
        (uint64_t)LOK_WORLD_FLAG_SALVAGED_RIFLE;
    game.beam_emitter_unlocked = false;
    charge = game.rifle_charge;
    CHECK(lok_combat_resolve_primary_attack(&game) ==
              LOK_ATTACK_RIFLE_BUTT &&
          lok_game_try_attack(&game) == LOK_ATTACK_RIFLE_BUTT,
          "locked emitter must resolve to the rifle butt");
    CHECK(game.rifle_charge == charge,
          "rifle-butt fallback must not consume charge");

    reset_attack(&game);
    game.beam_emitter_unlocked = true;
    game.vitality = game.maximum_vitality - 1;
    CHECK(lok_game_try_attack(&game) == LOK_ATTACK_RIFLE_BUTT,
          "damage must replace the beam with a useful butt swing");

    reset_attack(&game);
    game.vitality = game.maximum_vitality;
    game.rifle_charge = 0;
    CHECK(lok_game_try_attack(&game) == LOK_ATTACK_RIFLE_BUTT,
          "zero charge must replace the beam with a useful butt swing");

    reset_attack(&game);
    game.rifle_charge = 3;
    game.facing = LOK_DIRECTION_UP;
    CHECK(lok_game_try_attack(&game) == LOK_ATTACK_LASER,
          "unlocked full-vitality charged attack must fire a laser");
    CHECK(game.rifle_charge == 2,
          "laser attack must consume exactly one charge");
    CHECK(game.laser.active, "laser attack must activate a projectile");
    CHECK(game.laser.velocity_x == 0.0f &&
          game.laser.velocity_y < 0.0f,
          "the laser must follow Kilix's cardinal facing");

    game.attack_cooldown = 0.0f;
    CHECK(lok_game_try_attack(&game) == LOK_ATTACK_LASER,
          "an active prior beam must not turn a valid shot into melee");
    CHECK(game.rifle_charge == 1,
          "each valid attack press must consume exactly one charge");
}

static void test_movement_and_validation(void)
{
    lok_game game;
    lok_input input;
    char error[128];
    int tick;

    enter_combat_room(&game);
    game.beam_emitter_unlocked = false;
    (void)memset(&input, 0, sizeof input);
    input.move_x = -1;
    for (tick = 0; tick < 1000; ++tick) {
        lok_game_update(&game, &input, LOK_TICK_SECONDS);
    }
    CHECK(game.player_x >= 20.0f, "movement must remain inside room bounds");
    CHECK(game.facing == LOK_DIRECTION_LEFT,
          "movement must update the cardinal facing");
    CHECK(lok_game_validate(&game, error, sizeof error),
          "valid game state was rejected");

    game.rifle_charge = game.maximum_rifle_charge + 1;
    CHECK(!lok_game_validate(&game, error, sizeof error),
          "invalid charge capacity was accepted");
    game.rifle_charge = game.maximum_rifle_charge;
    game.player_x = -1.0f;
    CHECK(!lok_game_validate(&game, error, sizeof error),
          "position outside the shared room grid was accepted");
}

static void advance_ticks(lok_game *game, int ticks)
{
    lok_input input;
    int tick;
    (void)memset(&input, 0, sizeof input);
    for (tick = 0; tick < ticks; ++tick)
        lok_game_update(game, &input, LOK_TICK_SECONDS);
}

static void test_player_combat_hits_and_clear(void)
{
    lok_game game;
    int initial_vitality;
    int shots;

    enter_combat_room(&game);
    game.beam_emitter_unlocked = false;
    game.player_x = game.enemies[1].x - 42.0f;
    game.player_y = game.enemies[1].y;
    game.facing = LOK_DIRECTION_RIGHT;
    initial_vitality = game.enemies[1].vitality;
    CHECK(lok_game_try_attack(&game) == LOK_ATTACK_RIFLE_BUTT,
          "melee setup did not produce the scoped fallback");
    CHECK(game.enemies[1].vitality == initial_vitality - 1 &&
          game.enemies[1].hurt_timer > 0.0f &&
          game.camera_shake_timer > 0.0f,
          "rifle-butt contact did not damage, react, and shake");
    CHECK(game.enemies[1].x == 352.0f,
          "hit stop failed to hold the struck enemy initially");
    advance_ticks(&game, 5);
    CHECK(game.enemies[1].x > 352.0f,
          "rifle-butt contact did not knock the enemy backward");

    enter_combat_room(&game);
    game.beam_emitter_unlocked = true;
    game.player_x = 260.0f;
    game.player_y = game.enemies[0].y + 20.0f;
    game.facing = LOK_DIRECTION_LEFT;
    for (shots = 0; shots < 2; ++shots) {
        reset_attack(&game);
        game.movement_lock_timer = 0.0f;
        CHECK(lok_game_try_attack(&game) == LOK_ATTACK_LASER,
              "full-vitality projectile setup did not fire");
        advance_ticks(&game, 24);
    }
    CHECK(!game.enemies[0].alive &&
          game.enemies[0].vitality == 0,
          "two laser hits did not defeat the ranged enemy");

    game.beam_emitter_unlocked = false;
    game.player_x = game.enemies[1].x - 42.0f;
    game.player_y = game.enemies[1].y;
    game.facing = LOK_DIRECTION_RIGHT;
    while (game.enemies[1].alive) {
        reset_attack(&game);
        game.movement_lock_timer = 0.0f;
        (void)lok_game_try_attack(&game);
        advance_ticks(&game, 16);
        game.player_x = game.enemies[1].x - 42.0f;
        game.player_y = game.enemies[1].y;
    }
    CHECK(game.encounter_cleared &&
          !game.enemy_combat_active &&
          game.enemy_attack_actor == -1,
          "defeating every enemy did not clear and quiet the room");
    CHECK(lok_game_validate(&game, NULL, 0u),
          "a cleared encounter left invalid simulation state");
}

static void test_enemy_retaliation(void)
{
    lok_game game;
    lok_input input;
    int tick;
    int vitality;

    enter_combat_room(&game);
    game.beam_emitter_unlocked = false;
    (void)memset(&input, 0, sizeof input);
    CHECK(lok_game_try_attack(&game) == LOK_ATTACK_RIFLE_BUTT,
          "a player attack did not engage the room enemies");
    CHECK(game.enemy_combat_active,
          "the room enemies stayed passive after combat began");
    game.enemy_attack_cooldown = 0.0f;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.enemy_attack_actor >= 0 &&
          game.enemy_attack_timer == LOK_ENEMY_ATTACK_SECONDS,
          "an enemy did not begin its telegraphed attack");
    vitality = game.vitality;
    CHECK(vitality == game.maximum_vitality,
          "the enemy attack dealt damage before its warning window");
    for (tick = 0; tick < 60 && !game.enemy_attack_landed; ++tick)
        lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.enemy_attack_landed && game.enemy_attack_hit,
          "a stationary Kilix was not hit at the telegraphed impact");
    CHECK(game.vitality == vitality - 1 &&
          game.hurt_animation_timer > 0.0f,
          "an enemy hit did not damage Kilix and play the hurt state");

    enter_combat_room(&game);
    game.beam_emitter_unlocked = false;
    CHECK(lok_game_try_attack(&game) == LOK_ATTACK_RIFLE_BUTT,
          "the dodge scenario did not engage combat");
    game.enemy_attack_cooldown = 0.0f;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    vitality = game.vitality;
    input.move_x = 1;
    for (tick = 0; tick < 60 && !game.enemy_attack_landed; ++tick)
        lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.enemy_attack_landed && !game.enemy_attack_hit,
          "moving clear of the captured marker did not dodge the shot");
    CHECK(game.vitality == vitality,
          "a dodged enemy attack still dealt damage");

    enter_combat_room(&game);
    game.beam_emitter_unlocked = false;
    CHECK(lok_game_try_attack(&game) == LOK_ATTACK_RIFLE_BUTT,
          "the knockout scenario did not engage combat");
    game.enemy_attack_cooldown = 0.0f;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    game.vitality = 1;
    input.move_x = 0;
    for (tick = 0; tick < 60 && game.vitality > 0; ++tick)
        lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.vitality == 0 && game.knockout_timer > 0.0f,
          "a fatal enemy hit did not enter knockout recovery");
    input.attack_pressed = true;
    input.move_x = 1;
    vitality = game.rifle_charge;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(!game.player_moving && game.rifle_charge == vitality,
          "Kilix could move or attack while knocked out");
    (void)memset(&input, 0, sizeof input);
    for (tick = 0; tick < 120 && game.knockout_timer > 0.0f; ++tick)
        lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.vitality == game.maximum_vitality &&
          !game.enemy_combat_active &&
          game.enemy_attack_actor == -1,
          "knockout recovery did not reset the encounter cleanly");
}

static void test_vertical_slice_world(void)
{
    uint64_t visited[1] = {0u};
    uint64_t flags = 0u;
    char error[256];
    size_t room_index;
    size_t overworld_count = 0u;
    size_t settlement_count = 0u;
    size_t cave_count = 0u;
    size_t lair_count = 0u;
    size_t boss_count = 0u;
    bool found_shop = false;

    CHECK(lok_world_catalog_validate(error, sizeof error),
          error[0] != '\0' ? error :
          "vertical-slice world catalog was rejected");
    CHECK(lok_world_room_count == 15u,
          "vertical slice must contain its complete 15-room topology");
    CHECK(strcmp(lok_world_rooms[lok_world_start_room].id,
                 "crash-hollow") == 0,
          "vertical slice begins in the wrong room");
    for (room_index = 0u;
         room_index < lok_world_room_count; ++room_index) {
        const lok_world_room *room = &lok_world_rooms[room_index];
        if (room->kind == LOK_WORLD_OVERWORLD) ++overworld_count;
        else if (room->kind == LOK_WORLD_SETTLEMENT)
            ++settlement_count;
        else if (room->kind == LOK_WORLD_CAVE) ++cave_count;
        else if (room->kind == LOK_WORLD_LAIR) ++lair_count;
        if (room->boss) ++boss_count;
        if (room->kind == LOK_WORLD_SETTLEMENT &&
            room->shop && room->npc_count >= 2u)
            found_shop = true;
    }
    CHECK(overworld_count == 6u && settlement_count == 1u &&
          cave_count == 1u && lair_count == 7u,
          "vertical-slice room-kind budget changed");
    CHECK(boss_count == 1u && found_shop,
          "vertical slice lacks its boss or inhabited shop");
    CHECK(lok_world_progression_reachable(
              LOK_WORLD_FLAG_NONE, visited,
              sizeof visited / sizeof visited[0], &flags),
          "vertical-slice progression audit could not run");
    CHECK((visited[0] & ((UINT64_C(1) << 15) - UINT64_C(1))) ==
              ((UINT64_C(1) << 15) - UINT64_C(1)),
          "vertical-slice route cannot reach every authored room");
    CHECK((flags & (LOK_WORLD_FLAG_SALVAGED_RIFLE |
                    LOK_WORLD_FLAG_ECHO_SCANNER |
                    LOK_WORLD_FLAG_CIRCUIT_KEY |
                    LOK_WORLD_FLAG_COLD_SPARK_CLEARED |
                    LOK_WORLD_FLAG_BEAM_EMITTER)) ==
              (LOK_WORLD_FLAG_SALVAGED_RIFLE |
               LOK_WORLD_FLAG_ECHO_SCANNER |
               LOK_WORLD_FLAG_CIRCUIT_KEY |
               LOK_WORLD_FLAG_COLD_SPARK_CLEARED |
               LOK_WORLD_FLAG_BEAM_EMITTER),
          "vertical-slice route cannot acquire every progression flag");
}

static void test_runtime_world_progression(void)
{
    lok_game game;
    lok_input input;
    size_t cave_room = lok_world_find_room("cold-spark-cave");
    size_t entry_room = lok_world_find_room("cold-spark-entry");
    size_t key_room = lok_world_find_room("cold-spark-keyworks");
    size_t sealed_room =
        lok_world_find_room("cold-spark-sealed-gallery");
    size_t boss_room =
        lok_world_find_room("cold-spark-signal-knot");
    size_t emitter_room =
        lok_world_find_room("cold-spark-emitter-cache");

    lok_game_init(&game);
    (void)memset(&input, 0, sizeof input);
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK((game.world_flags &
           (uint64_t)LOK_WORLD_FLAG_SALVAGED_RIFLE) != 0u &&
          lok_game_pickup_collected(&game, 0u) &&
          game.item_raise_timer > 0.0f,
          "starting contact did not recover the Salvaged Rifle");
    advance_ticks(&game, 44);

    game.player_x = 464.0f;
    game.player_y = 176.0f;
    input.move_x = 1;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(strcmp(lok_world_rooms[game.current_room].id,
                 "embercross-west") == 0 &&
          game.enemy_count == 2u &&
          lok_game_room_visited(&game, game.current_room),
          "live east exit did not enter and populate embercross-west");

    CHECK(lok_game_enter_room(
              &game, cave_room, 256.0f, 48.0f),
          "could not enter cave for gate test");
    (void)memset(&input, 0, sizeof input);
    input.move_y = -1;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.current_room == cave_room &&
          strcmp(game.notice, "ROUTE LOCKED") == 0,
          "Echo Scanner gate opened before its pickup");
    game.player_x = 176.0f;
    game.player_y = 160.0f;
    (void)memset(&input, 0, sizeof input);
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK((game.world_flags &
           (uint64_t)LOK_WORLD_FLAG_ECHO_SCANNER) != 0u,
          "Echo Scanner pickup did not grant its route flag");
    advance_ticks(&game, 44);
    game.player_x = 256.0f;
    game.player_y = 48.0f;
    input.move_y = -1;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.current_room == entry_room,
          "Echo Scanner gate remained closed after acquisition");

    CHECK(lok_game_enter_room(
              &game, key_room, 464.0f, 176.0f),
          "could not enter keyworks for gate test");
    (void)memset(&input, 0, sizeof input);
    input.move_x = 1;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.current_room == key_room,
          "Circuit Key gate opened before its pickup");
    game.player_x = 368.0f;
    game.player_y = 224.0f;
    (void)memset(&input, 0, sizeof input);
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.circuit_keys == 1 &&
          (game.world_flags &
           (uint64_t)LOK_WORLD_FLAG_CIRCUIT_KEY) != 0u,
          "Circuit Key pickup did not update inventory");
    advance_ticks(&game, 44);
    game.player_x = 464.0f;
    game.player_y = 176.0f;
    input.move_x = 1;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.current_room == sealed_room,
          "Circuit Key gate remained closed after acquisition");

    CHECK(lok_game_enter_room(
              &game, boss_room, 214.0f, 144.0f),
          "could not enter signal-knot boss room");
    game.beam_emitter_unlocked = false;
    while (game.enemy_count > 0u && game.enemies[0].alive) {
        game.player_x = game.enemies[0].x - 42.0f;
        game.player_y = game.enemies[0].y;
        game.facing = LOK_DIRECTION_RIGHT;
        reset_attack(&game);
        game.movement_lock_timer = 0.0f;
        (void)lok_game_try_attack(&game);
        advance_ticks(&game, 16);
    }
    CHECK(lok_game_room_cleared(&game, boss_room) &&
          (game.world_flags &
           (uint64_t)LOK_WORLD_FLAG_COLD_SPARK_CLEARED) != 0u,
          "boss defeat did not persist and grant the clear flag");
    game.player_x = 48.0f;
    game.player_y = 176.0f;
    (void)memset(&input, 0, sizeof input);
    input.move_x = -1;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.current_room == emitter_room,
          "boss-clear gate did not open the emitter cache");
    game.player_x = 256.0f;
    game.player_y = 176.0f;
    (void)memset(&input, 0, sizeof input);
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.beam_emitter_unlocked &&
          (game.world_flags &
           (uint64_t)LOK_WORLD_FLAG_BEAM_EMITTER) != 0u,
          "Beam Emitter pickup did not enable the scoped laser");
    CHECK(lok_game_validate(&game, NULL, 0u),
          "vertical-slice runtime progression ended invalid");
}

static void test_settlement_dialogue_and_shop(void)
{
    lok_game game;
    lok_input input;
    size_t settlement =
        lok_world_find_room("hearthmarket-forge-row");
    int base_maximum;

    lok_game_init(&game);
    CHECK(lok_game_enter_room(
              &game, settlement, 256.0f, 192.0f),
          "could not enter Hearthmarket shop test room");
    game.sparks = 10;
    base_maximum = game.maximum_vitality;
    (void)memset(&input, 0, sizeof input);
    input.interact_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.shop_active && !game.dialogue_active,
          "Purl did not open the authored shop");

    (void)memset(&input, 0, sizeof input);
    input.interact_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.sparks == 0 &&
          game.maximum_vitality == base_maximum + 2 &&
          game.vitality == game.maximum_vitality &&
          (game.world_flags &
           (uint64_t)LOK_WORLD_FLAG_HEARTHMARKET_CANISTER) != 0u,
          "shop canister purchase did not persist its upgrade");

    game.sparks = 4;
    game.rifle_charge = 1;
    (void)memset(&input, 0, sizeof input);
    input.menu_down_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    (void)memset(&input, 0, sizeof input);
    input.interact_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.sparks == 0 && game.rifle_charge == 4,
          "shop charge-cell purchase did not update inventory");
    (void)memset(&input, 0, sizeof input);
    input.cinematic_cancel_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(!game.shop_active, "shop could not be closed");

    game.player_x = 128.0f;
    game.player_y = 224.0f;
    (void)memset(&input, 0, sizeof input);
    input.interact_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.dialogue_active &&
          strcmp(game.dialogue_speaker, "BRANN") == 0 &&
          strstr(game.dialogue_text, "emitter") != NULL,
          "Brann did not deliver state-aware rifle guidance");
    (void)memset(&input, 0, sizeof input);
    input.interact_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(!game.dialogue_active &&
          lok_game_validate(&game, NULL, 0u),
          "settlement interaction did not close cleanly");
}

static void test_save_round_trip_and_recovery(void)
{
    char directory_template[] = "/tmp/lok-save-test-XXXXXX";
    char save_path[1024];
    char app_directory[512];
    char error[256];
    char *base_directory;
    lok_game game;
    lok_game loaded;
    struct stat status;
    FILE *file;
    int final_byte;

    base_directory = mkdtemp(directory_template);
    CHECK(base_directory != NULL,
          "could not create deterministic save test directory");
    if (base_directory == NULL) return;
    (void)snprintf(app_directory, sizeof app_directory,
                   "%s/legend-of-kilix", base_directory);
    (void)snprintf(save_path, sizeof save_path,
                   "%s/slot-1.sav", app_directory);

    lok_game_init(&game);
    advance_ticks(&game, 45);
    game.sparks = 37;
    game.circuit_keys = 1;
    game.world_flags |=
        (uint64_t)LOK_WORLD_FLAG_CIRCUIT_KEY;
    game.vitality = 4;
    game.rifle_charge = 3;
    CHECK(lok_game_save_slot(
              &game, 1u, base_directory, error, sizeof error) ==
              LOK_SAVE_OK,
          "valid campaign state could not be saved");
    CHECK(stat(save_path, &status) == 0 &&
          (status.st_mode & (S_IRWXG | S_IRWXO)) == 0,
          "save slot was not written with private permissions");

    lok_game_init(&loaded);
    loaded.sparks = 999;
    CHECK(lok_game_load_slot(
              &loaded, 1u, base_directory, error, sizeof error) ==
              LOK_SAVE_OK,
          "saved campaign state could not be loaded");
    CHECK(loaded.current_room == game.current_room &&
          fabsf(loaded.player_x - game.player_x) < 0.01f &&
          fabsf(loaded.player_y - game.player_y) < 0.01f &&
          loaded.vitality == 4 && loaded.rifle_charge == 3 &&
          loaded.sparks == 37 && loaded.circuit_keys == 1 &&
          loaded.world_flags == game.world_flags &&
          loaded.play_time_ticks == game.play_time_ticks,
          "save/load did not preserve campaign progression");

    file = fopen(save_path, "r+b");
    CHECK(file != NULL, "could not open temporary save for corruption test");
    if (file != NULL) {
        CHECK(fseek(file, -1L, SEEK_END) == 0,
              "could not seek temporary save");
        final_byte = fgetc(file);
        CHECK(final_byte != EOF &&
              fseek(file, -1L, SEEK_END) == 0 &&
              fputc(final_byte ^ 0xff, file) != EOF &&
              fclose(file) == 0,
              "could not corrupt temporary save");
        loaded.sparks = 777;
        CHECK(lok_game_load_slot(
                  &loaded, 1u, base_directory,
                  error, sizeof error) == LOK_SAVE_CORRUPT &&
              loaded.sparks == 777,
              "corrupt save was accepted or partially mutated state");
    }
    CHECK(lok_game_delete_slot(
              1u, base_directory, error, sizeof error) == LOK_SAVE_OK,
          "temporary save slot could not be deleted");
    (void)rmdir(app_directory);
    (void)rmdir(base_directory);
}

static void test_render_is_deterministic_and_pure(void)
{
    lok_game game;
    lok_game snapshot;
    lok_renderer renderer;
    uint64_t first_hash;
    uint64_t second_hash;
    uint64_t moving_hash;
    uint64_t opposite_step_hash;
    uint64_t attack_hash;
    uint64_t recoil_hash;
    uint64_t shake_hash;
    uint64_t enemy_attack_hash;
    uint64_t defeat_start_hash;
    uint64_t defeat_hold_hash;
    uint64_t title_new_hash;
    uint64_t title_continue_hash;
    uint64_t map_hash;
    uint64_t dialogue_hash;

    enter_combat_room(&game);
    snapshot = game;
    CHECK(lok_renderer_init(&renderer, 640, 400),
          "renderer initialization failed");
    if (renderer.width == 0) {
        return;
    }
    CHECK(lok_renderer_assets_ready(&renderer),
          "renderer did not load its packaged graphics");
    lok_render_frame(&renderer, &game);
    first_hash = lok_renderer_hash(&renderer);
    CHECK(memcmp(&game, &snapshot, sizeof game) == 0,
          "rendering mutated simulation state");
    lok_render_frame(&renderer, &game);
    second_hash = lok_renderer_hash(&renderer);
    CHECK(first_hash != 0u, "render hash is empty");
    CHECK(first_hash == second_hash,
          "identical state did not produce an identical frame");
    game.last_attack = LOK_ATTACK_LASER;
    game.attack_animation_timer = LOK_RIFLE_FIRE_ANIMATION_SECONDS;
    game.muzzle_flash_timer = 0.0f;
    game.laser.active = false;
    game.laser.velocity_x = 0.0f;
    game.laser.velocity_y = -420.0f;
    lok_render_frame(&renderer, &game);
    recoil_hash = lok_renderer_hash(&renderer);
    CHECK(recoil_hash != first_hash,
          "laser fire did not render a visible recoil kick");
    game.camera_shake_timer = LOK_CAMERA_SHAKE_SECONDS;
    game.simulation_tick = 3u;
    lok_render_frame(&renderer, &game);
    shake_hash = lok_renderer_hash(&renderer);
    CHECK(shake_hash != recoil_hash,
          "combat shake did not offset the world deterministically");
    game.camera_shake_timer = 0.0f;
    game.last_attack = LOK_ATTACK_NONE;
    game.attack_animation_timer = 0.0f;
    game.player_moving = true;
    game.simulation_tick = 8u;
    lok_render_frame(&renderer, &game);
    moving_hash = lok_renderer_hash(&renderer);
    CHECK(moving_hash != first_hash,
          "walk animation did not leave its planted contact frame");
    game.simulation_tick = 22u;
    lok_render_frame(&renderer, &game);
    opposite_step_hash = lok_renderer_hash(&renderer);
    CHECK(opposite_step_hash != first_hash &&
          opposite_step_hash != moving_hash,
          "walk animation did not select the opposite footfall");
    game.player_moving = false;
    game.last_attack = LOK_ATTACK_RIFLE_BUTT;
    game.attack_animation_timer = 0.22f;
    game.rifle_butt_timer = 0.08f;
    lok_render_frame(&renderer, &game);
    attack_hash = lok_renderer_hash(&renderer);
    CHECK(attack_hash != moving_hash &&
          attack_hash != opposite_step_hash &&
          attack_hash != first_hash,
          "rifle-butt animation and effect were not rendered");
    game.last_attack = LOK_ATTACK_NONE;
    game.attack_animation_timer = 0.0f;
    game.rifle_butt_timer = 0.0f;
    game.enemy_combat_active = true;
    game.enemy_attack_actor = 0;
    game.enemy_attack_timer = 0.34f;
    game.enemy_attack_target_x = game.player_x;
    game.enemy_attack_target_y = game.player_y - 17.0f;
    game.enemy_attack_landed = false;
    game.enemy_attack_hit = false;
    lok_render_frame(&renderer, &game);
    enemy_attack_hash = lok_renderer_hash(&renderer);
    CHECK(enemy_attack_hash != first_hash &&
          enemy_attack_hash != attack_hash,
          "enemy windup and projectile warning were not rendered");
    lok_game_init(&game);
    game.vitality = 0;
    game.knockout_timer = LOK_KNOCKOUT_RECOVERY_SECONDS;
    lok_render_frame(&renderer, &game);
    defeat_start_hash = lok_renderer_hash(&renderer);
    game.knockout_timer = LOK_KNOCKOUT_RECOVERY_SECONDS - 0.30f;
    lok_render_frame(&renderer, &game);
    defeat_hold_hash = lok_renderer_hash(&renderer);
    CHECK(defeat_start_hash != first_hash &&
          defeat_hold_hash != first_hash &&
          defeat_start_hash != defeat_hold_hash,
          "knockout did not animate into its held downed pose");
    lok_render_title(&renderer, false, false, "");
    title_new_hash = lok_renderer_hash(&renderer);
    lok_render_title(&renderer, true, true, "");
    title_continue_hash = lok_renderer_hash(&renderer);
    CHECK(title_new_hash != 0u &&
          title_continue_hash != title_new_hash,
          "title save-slot states were not visibly distinct");
    lok_game_init(&game);
    CHECK(lok_game_enter_room(
              &game, lok_world_find_room("hearthmarket-crossroads"),
              256.0f, 176.0f),
          "could not prepare map render state");
    lok_render_map(&renderer, &game);
    map_hash = lok_renderer_hash(&renderer);
    CHECK(map_hash != 0u && map_hash != title_new_hash,
          "visited-room map did not render a distinct frame");
    game.dialogue_active = true;
    game.dialogue_portrait = 3;
    (void)snprintf(game.dialogue_speaker,
                   sizeof game.dialogue_speaker, "ASTER");
    (void)snprintf(
        game.dialogue_text, sizeof game.dialogue_text,
        "Follow Venn's last route north and find the signal.");
    lok_render_frame(&renderer, &game);
    dialogue_hash = lok_renderer_hash(&renderer);
    CHECK(dialogue_hash != map_hash &&
          dialogue_hash != first_hash,
          "portrait dialogue overlay did not render");
    CHECK(lok_renderer_pixel_count(&renderer) == 640u * 400u,
          "renderer pixel count is wrong");
    CHECK(lok_renderer_resize(&renderer, 800, 480),
          "valid renderer resize failed");
    CHECK(lok_renderer_pixel_count(&renderer) == 800u * 480u,
          "resized renderer pixel count is wrong");
    CHECK(lok_renderer_assets_ready(&renderer),
          "renderer resize discarded packaged graphics");
    lok_renderer_destroy(&renderer);
}

static void test_semantic_audio(void)
{
    size_t cues = 0u;
    size_t variants = 0u;
    CHECK(lok_audio_selftest(&cues, &variants),
          "semantic audio bank did not mix");
    CHECK(cues == LOK_AUDIO_CUE_COUNT,
          "semantic audio cue count is incomplete");
    CHECK(variants == 57u,
          "semantic audio variation count is incomplete");
    {
        lok_audio audio;
        CHECK(lok_audio_init(&audio, false),
              "adaptive audio scene test could not initialize");
        CHECK(lok_audio_set_scene(
                  &audio, LOK_MUSIC_SCENE_TITLE) &&
              lok_audio_set_scene(
                  &audio, LOK_MUSIC_SCENE_LAIR),
              "adaptive music scenes could not crossfade");
        lok_audio_set_muted(&audio, true);
        CHECK(lok_audio_is_muted(&audio) &&
              kilix_game_audio_bus_gain(
                  &audio.runtime,
                  KILIX_GAME_AUDIO_BUS_MASTER) == 0.0f,
              "master mute did not silence the runtime");
        lok_audio_set_muted(&audio, false);
        CHECK(!lok_audio_is_muted(&audio),
              "master mute could not be restored");
        lok_audio_shutdown(&audio);
    }
}

static void test_cinematic_catalog_and_transitions(void)
{
    lok_cinematic cinematic;
    lok_input input;
    const lok_cinematic_scene *scene;
    size_t index;

    (void)memset(&cinematic, 0, sizeof cinematic);
    CHECK(lok_cinematic_init(&cinematic, ""),
          "cinematic index did not load");
    if (cinematic.scene_count == 0u) {
        return;
    }
    CHECK(cinematic.scene_count == 11u,
          "cinematic index does not cover all story scenes");
    CHECK(!kilix_asset_image_is_valid(&cinematic.plate),
          "cinematic initialization eagerly decoded a plate");
    for (index = 0u; index < cinematic.scene_count; ++index) {
        CHECK(cinematic.scenes[index].order == (uint32_t)(index + 1u),
              "cinematic order is not contiguous");
        CHECK(cinematic.scenes[index].width == 1280u &&
              cinematic.scenes[index].height == 800u,
              "cinematic dimensions violate the 16:10 contract");
    }
    CHECK(lok_cinematic_start_trigger(&cinematic,
                                      "coldspark.signal.01"),
          "stable story trigger did not start its scene");
    scene = lok_cinematic_current(&cinematic);
    CHECK(scene != NULL &&
          strcmp(scene->id, "cold-spark-vision") == 0,
          "story trigger selected the wrong cinematic");
    CHECK(kilix_asset_image_is_valid(&cinematic.plate) &&
          cinematic.plate.byte_count == 1280u * 800u * 4u,
          "active cinematic plate has the wrong decoded footprint");
    CHECK(lok_cinematic_plate_alpha(&cinematic) == 0.0f,
          "cinematic did not begin at the start of its fade");
    (void)memset(&input, 0, sizeof input);
    lok_cinematic_update(&cinematic, &input,
                         LOK_CINEMATIC_FADE_SECONDS * 0.5f);
    CHECK(fabsf(lok_cinematic_plate_alpha(&cinematic) - 0.5f) < 0.01f,
          "cinematic fade timing is not deterministic");
    input.cinematic_cancel_pressed = true;
    lok_cinematic_update(&cinematic, &input, 0.0f);
    CHECK(cinematic.active && cinematic.transitioning_out,
          "cinematic cancel did not begin a return fade");
    (void)memset(&input, 0, sizeof input);
    lok_cinematic_update(&cinematic, &input,
                         LOK_CINEMATIC_FADE_SECONDS);
    CHECK(!cinematic.active &&
          !kilix_asset_image_is_valid(&cinematic.plate),
          "cinematic cancel retained its active image");
    CHECK(!lok_cinematic_is_completed(&cinematic,
                                      "cold-spark-vision"),
          "cancelling a cinematic incorrectly marked it complete");

    cinematic.reduced_motion = true;
    CHECK(lok_cinematic_start(&cinematic, 0u, true),
          "cinematic sequence did not start");
    (void)memset(&input, 0, sizeof input);
    input.cinematic_confirm_pressed = true;
    lok_cinematic_update(&cinematic, &input, 0.0f);
    scene = lok_cinematic_current(&cinematic);
    CHECK(cinematic.active && scene != NULL &&
          strcmp(scene->id, "cold-spark-vision") == 0,
          "cinematic sequence did not advance immediately in reduced motion");
    CHECK(lok_cinematic_is_completed(&cinematic, "opening-crash"),
          "normal advance did not commit the completed story scene");
    CHECK(cinematic.plate.byte_count == 1280u * 800u * 4u,
          "sequence advance retained more than one decoded plate");

    (void)memset(&input, 0, sizeof input);
    input.cinematic_previous_pressed = true;
    lok_cinematic_update(&cinematic, &input, 0.0f);
    scene = lok_cinematic_current(&cinematic);
    CHECK(scene != NULL && strcmp(scene->id, "opening-crash") == 0,
          "cinematic previous did not return to the prior scene");
    (void)memset(&input, 0, sizeof input);
    input.cinematic_skip_held = true;
    lok_cinematic_update(&cinematic, &input,
                         LOK_CINEMATIC_SKIP_HOLD_SECONDS);
    scene = lok_cinematic_current(&cinematic);
    CHECK(scene != NULL &&
          strcmp(scene->id, "cold-spark-vision") == 0,
          "deliberate hold did not skip to the next scene");
    lok_cinematic_cancel(&cinematic);
    lok_cinematic_destroy(&cinematic);
}

static void test_cinematic_render_and_persistence(void)
{
    lok_cinematic cinematic;
    lok_cinematic snapshot;
    lok_renderer renderer;
    lok_input input;
    const uint8_t *pixels;
    char state_path[256];
    uint64_t first_hash;
    uint64_t second_hash;
    struct stat state_status;

    (void)snprintf(state_path, sizeof state_path,
                   "/tmp/legend-of-kilix-cinematic-test-%ld.state",
                   (long)getpid());
    (void)unlink(state_path);
    (void)memset(&cinematic, 0, sizeof cinematic);
    CHECK(lok_cinematic_init(&cinematic, state_path),
          "persistent cinematic state did not initialize");
    cinematic.reduced_motion = true;
    CHECK(lok_cinematic_start_id(&cinematic, "epilogue-departure",
                                 false),
          "named cinematic did not start");
    CHECK(lok_renderer_init(&renderer, 800, 480),
          "cinematic renderer initialization failed");
    if (renderer.width == 0) {
        lok_cinematic_destroy(&cinematic);
        (void)unlink(state_path);
        return;
    }
    snapshot = cinematic;
    lok_render_cinematic(&renderer, &cinematic);
    first_hash = lok_renderer_hash(&renderer);
    CHECK(memcmp(&cinematic, &snapshot, sizeof cinematic) == 0,
          "cinematic rendering mutated player state");
    lok_render_cinematic(&renderer, &cinematic);
    second_hash = lok_renderer_hash(&renderer);
    CHECK(first_hash != 0u && first_hash == second_hash,
          "cinematic rendering is not deterministic");
    pixels = lok_renderer_pixels(&renderer);
    CHECK(pixels != NULL && pixels[0] == 3u && pixels[1] == 6u &&
          pixels[2] == 9u && pixels[3] == 255u,
          "non-16:10 cinematic output did not retain a letterbox bar");

    (void)memset(&input, 0, sizeof input);
    input.cinematic_confirm_pressed = true;
    lok_cinematic_update(&cinematic, &input, 0.0f);
    CHECK(!cinematic.active &&
          lok_cinematic_is_completed(&cinematic,
                                     "epilogue-departure"),
          "single-scene completion did not return to gameplay");
    CHECK(stat(state_path, &state_status) == 0 &&
          (state_status.st_mode & (S_IRWXG | S_IRWXO)) == 0,
          "cinematic completion state is not private");
    lok_renderer_destroy(&renderer);
    lok_cinematic_destroy(&cinematic);

    (void)memset(&cinematic, 0, sizeof cinematic);
    CHECK(lok_cinematic_init(&cinematic, state_path),
          "cinematic completion state could not be reloaded");
    CHECK(lok_cinematic_is_completed(&cinematic,
                                     "epilogue-departure"),
          "cinematic completion did not survive reload");
    lok_cinematic_destroy(&cinematic);
    (void)unlink(state_path);
}

int main(void)
{
    test_attack_decision_table();
    test_movement_and_validation();
    test_player_combat_hits_and_clear();
    test_enemy_retaliation();
    test_vertical_slice_world();
    test_runtime_world_progression();
    test_settlement_dialogue_and_shop();
    test_save_round_trip_and_recovery();
    test_render_is_deterministic_and_pure();
    test_semantic_audio();
    test_cinematic_catalog_and_transitions();
    test_cinematic_render_and_persistence();

    if (failures != 0) {
        (void)fprintf(stderr, "FAIL: %d Legend of Kilix skeleton test(s)\n",
                      failures);
        return 1;
    }
    (void)printf("PASS: attack matrix, movement bounds, state validation, "
                 "melee/projectile hits, enemy defeat and room clear, "
                 "enemy retaliation and dodging, runtime graphics, "
                 "vertical-slice topology, gates, pickups and progression, "
                 "NPC dialogue and shop economy, private atomic save/load "
                 "recovery, atlas animation, "
                 "render purity, "
                 "deterministic frame, resize, semantic audio, cinematic "
                 "index, lazy plates, transitions, triggers, letterbox, "
                 "reduced motion, skip, and persistence\n");
    return 0;
}
