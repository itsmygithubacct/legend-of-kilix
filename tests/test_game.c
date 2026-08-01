#include "legend_of_kilix.h"
#include "world.h"

#include "kilix_state.h"
#include "kilix_state_codec.h"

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

static void test_boundary_collision_and_fallbacks(void)
{
    lok_game game;
    lok_input input;
    size_t settlement;
    float movement_step = 128.0f * LOK_TICK_SECONDS;
    float previous_x;

    lok_game_init(&game);
    settlement = lok_world_find_room("hearthmarket-forge-row");
    CHECK(settlement != SIZE_MAX && lok_game_enter_room(
              &game, settlement, 256.0f, 176.0f),
          "feet-bottom spawn touching the market counter was rejected");
    CHECK(!lok_game_enter_room(
              &game, settlement, 256.0f, 180.0f),
          "room entry accepted a feet box inside a solid prop");

    game.player_x = 214.9f;
    game.player_y = 180.0f;
    (void)memset(&input, 0, sizeof input);
    input.move_x = 1;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(fabsf(game.player_x - (214.9f + movement_step * 0.5f)) <
              0.001f && game.player_y == 180.0f,
          "blocked full movement did not accept its clear half-step");

    game.player_x = 215.0f;
    game.player_y = 178.0f;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.player_x == 215.0f &&
          fabsf(game.player_y - (178.0f - movement_step)) < 0.001f,
          "single-axis movement did not nudge around a blocked corner");

    game.player_x = 215.0f;
    game.player_y = 180.0f;
    input.move_y = -1;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.player_x == 215.0f &&
          fabsf(game.player_y - (180.0f - movement_step)) < 0.001f,
          "diagonal movement did not slide along a blocked axis");

    game.player_x = 300.0f;
    game.player_y = 240.0f;
    input.move_y = 1;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.player_x > 300.0f && game.player_y > 240.0f,
          "clear diagonal input did not resolve both axes");

    game.player_x = 164.0f;
    game.player_y = 180.0f;
    game.world_flags |= LOK_WORLD_FLAG_ARCSTEP_SOLES;
    game.selected_tool = LOK_TOOL_ARCSTEP_SOLES;
    game.tool_cooldown = 0.0f;
    game.facing = LOK_DIRECTION_RIGHT;
    CHECK(lok_game_use_selected_tool(&game) &&
          game.player_x == 164.0f &&
          strcmp(game.notice, "NO LANDING") == 0,
          "Arcstep landed inside a solid prop feet box");

    game.player_x = 215.0f;
    game.player_y = 180.0f;
    game.hurt_animation_timer = LOK_HURT_ANIMATION_SECONDS;
    game.player_knockback_x = 128.0f;
    game.player_knockback_y = 0.0f;
    (void)memset(&input, 0, sizeof input);
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.player_x == 215.0f &&
          game.player_knockback_x == 0.0f,
          "player knockback entered a solid prop feet box");

    game.player_x = 231.0f;
    game.player_y = 144.0f;
    game.hurt_animation_timer = 0.0f;
    game.movement_lock_timer = 0.0f;
    input.move_y = 0;
    input.move_x = 1;
    previous_x = game.player_x;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.player_x == previous_x,
          "player movement entered an NPC feet box");

    enter_combat_room(&game);
    game.player_x = game.enemies[0].x - 25.0f;
    game.player_y = game.enemies[0].y;
    previous_x = game.player_x;
    (void)memset(&input, 0, sizeof input);
    input.move_x = 1;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.player_x == previous_x,
          "player movement entered a live enemy feet box");
    game.enemies[0].vitality = 0;
    game.enemies[0].alive = false;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.player_x > previous_x,
          "a defeated enemy incorrectly remained solid");

    game.player_x = 100.0f;
    game.player_y = 250.0f;
    game.enemies[0].vitality = game.enemies[0].maximum_vitality;
    game.enemies[0].alive = true;
    game.enemies[0].x = 200.0f;
    game.enemies[0].y = 200.0f;
    game.enemies[0].knockback_x = 128.0f;
    game.enemies[1].x = 225.0f;
    game.enemies[1].y = 200.0f;
    (void)memset(&input, 0, sizeof input);
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.enemies[0].x == 200.0f &&
          game.enemies[0].knockback_x == 0.0f,
          "enemy knockback entered another enemy feet box");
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
    game.beam_emitter_unlocked = false;
    game.world_flags |=
        (uint64_t)LOK_WORLD_FLAG_FOCUSING_COIL_1 |
        (uint64_t)LOK_WORLD_FLAG_FOCUSING_COIL_2;
    game.player_x = game.enemies[1].x - 42.0f;
    game.player_y = game.enemies[1].y;
    game.facing = LOK_DIRECTION_RIGHT;
    initial_vitality = game.enemies[1].vitality;
    CHECK(lok_game_try_attack(&game) == LOK_ATTACK_RIFLE_BUTT &&
          game.enemies[1].vitality ==
          (initial_vitality > 3 ? initial_vitality - 3 : 0),
          "Focusing Coil tiers did not improve rifle damage");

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

    lok_game_init(&game);
    CHECK(lok_game_enter_room(
              &game, lok_world_find_room("rootglass-foundry-boss"),
              256.0f, 208.0f),
          "armor test could not enter a boss room");
    game.world_flags |=
        (uint64_t)LOK_WORLD_FLAG_EMBERGUARD_1 |
        (uint64_t)LOK_WORLD_FLAG_EMBERGUARD_2;
    game.enemies[0].boss_phase = 3;
    game.enemy_combat_active = true;
    game.enemy_attack_cooldown = 0.0f;
    vitality = game.vitality;
    (void)memset(&input, 0, sizeof input);
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    for (tick = 0; tick < 60 && !game.enemy_attack_landed; ++tick)
        lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.enemy_attack_landed && game.enemy_attack_hit &&
          game.vitality == vitality - 1,
          "Emberguard Plate tiers did not mitigate boss damage");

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

static void test_campaign_world(void)
{
    uint64_t visited[LOK_WORLD_ROOM_WORDS] = {0u};
    uint64_t flags = 0u;
    const uint64_t required_flags =
        LOK_WORLD_FLAG_SALVAGED_RIFLE |
        LOK_WORLD_FLAG_ECHO_SCANNER |
        LOK_WORLD_FLAG_CIRCUIT_KEY |
        LOK_WORLD_FLAG_COLD_SPARK_CLEARED |
        LOK_WORLD_FLAG_BEAM_EMITTER |
        LOK_WORLD_FLAG_CINDER_CHARGES |
        LOK_WORLD_FLAG_FORGE_PAWS |
        LOK_WORLD_FLAG_MAGLINE |
        LOK_WORLD_FLAG_LEAF_SIGIL |
        LOK_WORLD_FLAG_WAVE_SIGIL |
        LOK_WORLD_FLAG_PEAK_SIGIL |
        LOK_WORLD_FLAG_ECHO_STABILIZER |
        LOK_WORLD_FLAG_PHASE_DIAL |
        LOK_WORLD_FLAG_TUNER_WHISTLE |
        LOK_WORLD_FLAG_HEARTH_PRISM |
        LOK_WORLD_FLAG_ARCSTEP_SOLES |
        LOK_WORLD_FLAG_CURRENT_PROOF |
        LOK_WORLD_FLAG_RAIL_CORE |
        LOK_WORLD_FLAG_CROWN_CORE |
        LOK_WORLD_FLAG_SOVEREIGN_DEFEATED |
        LOK_WORLD_FLAG_COMMON_HEARTH_LIT;
    const uint64_t optional_service_flags =
        LOK_WORLD_FLAG_HEARTHMARKET_CANISTER |
        LOK_WORLD_FLAG_RANGE_MEDAL |
        LOK_WORLD_FLAG_CIRCUIT_MEDAL |
        LOK_WORLD_FLAG_RELAY_MEDAL;
    char error[256];
    size_t room_index;
    size_t prefix_counts[4] = {0u, 0u, 0u, 0u};
    size_t hearthside_surface_count = 0u;
    size_t echo_surface_count = 0u;
    size_t settlement_count = 0u;
    size_t cave_count = 0u;
    size_t boss_count = 0u;
    size_t campaign_boss_count = 0u;
    size_t shop_count = 0u;
    size_t phase_gate_count = 0u;
    int world_spark_income = 0;
    bool enemy_atlas[24] = {false};
    bool lair_sites[LOK_LAIR_SITE_COUNT] = {false};
    bool minigames[3] = {false, false, false};

    CHECK(lok_world_catalog_validate(error, sizeof error),
          error[0] != '\0' ? error :
          "full campaign world catalog was rejected");
    CHECK(lok_world_room_count == 212u,
          "full campaign must contain its 212-room authored topology");
    CHECK(strcmp(lok_world_rooms[lok_world_start_room].id,
                 "crash-hollow") == 0,
          "campaign begins in the wrong room");
    CHECK(strcmp(lok_world_rooms[14].id,
                 "cold-spark-emitter-cache") == 0,
          "Cold Spark save-compatible room prefix changed");
    for (room_index = 0u;
         room_index < lok_world_room_count; ++room_index) {
        const lok_world_room *room = &lok_world_rooms[room_index];
        size_t enemy_index;
        if (room_index < 15u)
            prefix_counts[room->kind] += 1u;
        if (room->kind == LOK_WORLD_SETTLEMENT)
            ++settlement_count;
        if (room->kind == LOK_WORLD_CAVE) ++cave_count;
        if (room->kind == LOK_WORLD_OVERWORLD ||
            room->kind == LOK_WORLD_SETTLEMENT) {
            if (strcmp(room->layer, "echo") == 0)
                ++echo_surface_count;
            else
                ++hearthside_surface_count;
        }
        if (room->boss) ++boss_count;
        for (enemy_index = 0u;
             enemy_index < room->enemy_count; ++enemy_index) {
            const lok_world_enemy_spawn *enemy =
                &room->enemies[enemy_index];
            if (enemy->boss_atlas_index >= 0)
                ++campaign_boss_count;
            if (!enemy->boss && enemy->atlas_index >= 0 &&
                enemy->atlas_index < 24)
                enemy_atlas[enemy->atlas_index] = true;
        }
        if (room->kind == LOK_WORLD_SETTLEMENT &&
            room->shop && room->npc_count >= 2u)
            ++shop_count;
        if (room->site_index >= 0)
            lair_sites[room->site_index] = true;
        if (room->phase_gate) ++phase_gate_count;
        for (enemy_index = 0u;
             enemy_index < room->pickup_count; ++enemy_index)
            if (room->pickups[enemy_index].kind ==
                LOK_PICKUP_SPARKS)
                world_spark_income += 10;
        if (room->minigame != NULL) {
            if (strcmp(room->minigame, "ember-range") == 0)
                minigames[0] = true;
            else if (strcmp(room->minigame,
                            "circuit-weave") == 0)
                minigames[1] = true;
            else if (strcmp(room->minigame, "relay-run") == 0)
                minigames[2] = true;
        }
    }
    CHECK(prefix_counts[LOK_WORLD_OVERWORLD] == 6u &&
          prefix_counts[LOK_WORLD_SETTLEMENT] == 1u &&
          prefix_counts[LOK_WORLD_CAVE] == 1u &&
          prefix_counts[LOK_WORLD_LAIR] == 7u,
          "Cold Spark vertical-slice prefix changed");
    CHECK(hearthside_surface_count == 88u &&
          echo_surface_count == 48u &&
          settlement_count == 4u && cave_count == 20u,
          "full campaign room-kind budget changed");
    CHECK(boss_count == 7u && campaign_boss_count == 6u &&
          shop_count == 4u && phase_gate_count >= 14u,
          "campaign boss, settlement, or phase-gate coverage changed");
    for (room_index = 0u; room_index < 24u; ++room_index)
        CHECK(enemy_atlas[room_index],
              "campaign enemy/elite atlas coverage changed");
    for (room_index = 0u;
         room_index < LOK_LAIR_SITE_COUNT; ++room_index)
        CHECK(lair_sites[room_index],
              "campaign lair-site coverage changed");
    CHECK(minigames[0] && minigames[1] && minigames[2],
          "campaign minigame placement changed");
    CHECK(lok_world_progression_reachable(
              LOK_WORLD_FLAG_NONE, visited,
              sizeof visited / sizeof visited[0], &flags),
          "campaign progression audit could not run");
    for (room_index = 0u;
         room_index < lok_world_room_count; ++room_index)
        CHECK((visited[room_index / 64u] &
               (UINT64_C(1) << (room_index % 64u))) != 0u,
              "campaign route cannot reach every authored room");
    CHECK((flags & required_flags) == required_flags,
          "zero-purchase campaign route cannot acquire every mandatory flag");
    CHECK((flags & optional_service_flags) == 0u &&
          world_spark_income >= 42,
          "no-grind route depends on shops/minigame medals or lacks "
          "conservative exploration income");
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

    lok_game_init(&game);
    CHECK(lok_game_enter_room(
              &game, settlement, 256.0f, 200.0f),
          "could not enter Hearthmarket shop test room");
    game.sparks = 10;
    (void)memset(&input, 0, sizeof input);
    input.interact_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.shop_active && !game.dialogue_active,
          "Purl did not open the authored shop");

    (void)memset(&input, 0, sizeof input);
    input.interact_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.sparks == 0 &&
          game.canister_slots == 1u &&
          game.canister_contents[0] ==
          (uint8_t)LOK_CANISTER_EMBER_GEL &&
          (game.world_flags &
           (uint64_t)LOK_WORLD_FLAG_HEARTHMARKET_CANISTER) != 0u,
          "shop did not fill and persist the first Field Canister");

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
    game.vitality = 1;
    CHECK(lok_game_use_canister(&game, 0u) &&
          game.vitality == 5 &&
          game.canister_contents[0] ==
          (uint8_t)LOK_CANISTER_EMPTY,
          "Field Canister did not apply and consume its stored effect");
    game.item_raise_timer = 0.0f;
    game.movement_lock_timer = 0.0f;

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

static void test_campaign_tools_phase_and_local_keys(void)
{
    const uint64_t tool_flags =
        LOK_WORLD_FLAG_ECHO_SCANNER |
        LOK_WORLD_FLAG_CINDER_CHARGES |
        LOK_WORLD_FLAG_FORGE_PAWS |
        LOK_WORLD_FLAG_MAGLINE |
        LOK_WORLD_FLAG_HEARTH_PRISM |
        LOK_WORLD_FLAG_ARCSTEP_SOLES;
    lok_game game;
    lok_input input;
    const lok_world_exit *door;
    size_t room_index;
    size_t echo_index;
    int vitality_total;
    int after_total;
    float player_x;
    size_t enemy_index;

    lok_game_init(&game);
    game.world_flags |= tool_flags;
    for (room_index = 0u;
         room_index < (size_t)LOK_TOOL_COUNT; ++room_index)
        CHECK(lok_game_tool_unlocked(
                  &game, (lok_tool)room_index),
              "campaign tool did not unlock from its progression flag");
    room_index = lok_world_find_room("embercross-west");
    CHECK(lok_game_enter_room(
              &game, room_index, 256.0f, 192.0f),
          "could not enter tool combat test room");
    vitality_total = 0;
    for (enemy_index = 0u;
         enemy_index < game.enemy_count; ++enemy_index)
        vitality_total += game.enemies[enemy_index].vitality;
    game.selected_tool = LOK_TOOL_CINDER_CHARGES;
    CHECK(lok_game_use_selected_tool(&game),
          "Cinder Charges could not be used");
    after_total = 0;
    for (enemy_index = 0u;
         enemy_index < game.enemy_count; ++enemy_index)
        after_total += game.enemies[enemy_index].vitality;
    CHECK(after_total < vitality_total,
          "Cinder Charges did not affect their combat radius");

    lok_game_init(&game);
    game.world_flags |= tool_flags;
    CHECK(lok_game_enter_room(
              &game, room_index, 256.0f, 192.0f),
          "could not reset Forge Paws combat test room");
    game.player_x = game.enemies[0].x - 42.0f;
    game.player_y = game.enemies[0].y;
    game.facing = LOK_DIRECTION_RIGHT;
    vitality_total = game.enemies[0].vitality;
    game.selected_tool = LOK_TOOL_FORGE_PAWS;
    CHECK(lok_game_use_selected_tool(&game) &&
          game.enemies[0].vitality < vitality_total &&
          game.enemies[0].knockback_x > 0.0f,
          "Forge Paws did not strike and push a nearby enemy");

    lok_game_init(&game);
    game.world_flags |= tool_flags;
    CHECK(lok_game_enter_room(
              &game, room_index, 256.0f, 192.0f),
          "could not reset Magline combat test room");
    game.player_x = game.enemies[0].x - 160.0f;
    game.player_y = game.enemies[0].y;
    vitality_total = game.enemies[0].vitality;
    game.selected_tool = LOK_TOOL_MAGLINE;
    CHECK(lok_game_use_selected_tool(&game) &&
          game.enemies[0].vitality < vitality_total &&
          game.enemies[0].knockback_x < 0.0f,
          "Magline did not latch and pull its nearest enemy");

    game.tool_cooldown = 0.0f;
    game.selected_tool = LOK_TOOL_ECHO_SCANNER;
    CHECK(lok_game_use_selected_tool(&game) &&
          game.scanner_timer > 0.0f,
          "Echo Scanner did not reveal authored routes");
    game.tool_cooldown = 0.0f;
    game.selected_tool = LOK_TOOL_ARCSTEP_SOLES;
    game.facing = LOK_DIRECTION_RIGHT;
    player_x = game.player_x;
    CHECK(lok_game_use_selected_tool(&game) &&
          game.player_x > player_x &&
          game.player_invulnerability_timer > 0.0f,
          "Arcstep Soles did not cross a safe gap-length");
    game.tool_cooldown = 0.0f;
    game.selected_tool = LOK_TOOL_HEARTH_PRISM;
    game.vitality = game.maximum_vitality - 1;
    CHECK(lok_game_use_selected_tool(&game) &&
          game.vitality == game.maximum_vitality,
          "Hearth Prism did not restore Kilix's flame");

    game.hit_stop_timer = 0.0f;
    game.selected_tool = LOK_TOOL_ECHO_SCANNER;
    (void)memset(&input, 0, sizeof input);
    input.inventory_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.inventory_active,
          "inventory input did not open the field kit");
    (void)memset(&input, 0, sizeof input);
    input.menu_down_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.selected_tool == LOK_TOOL_CINDER_CHARGES,
          "field kit did not cycle through unlocked tools");
    (void)memset(&input, 0, sizeof input);
    input.inventory_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(!game.inventory_active,
          "inventory input did not close the field kit");

    room_index = lok_world_find_room(
        "rootglass-foundry-tool-vault");
    CHECK(lok_game_enter_room(
              &game, room_index, 464.0f, 176.0f),
          "could not enter local-key test room");
    door = lok_world_find_exit(
        &lok_world_rooms[room_index], LOK_WORLD_EAST);
    CHECK(door != NULL && door->circuit_lock,
          "main lair has no authored local circuit door");
    game.world_flags |= LOK_WORLD_FLAG_CIRCUIT_KEY;
    (void)memset(&input, 0, sizeof input);
    input.move_x = 1;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.current_room == room_index,
          "global key flag incorrectly opened a local lair door");
    CHECK(door != NULL &&
          (game.inspected_exits[door->state_index / 64u] &
           (UINT64_C(1) << (door->state_index % 64u))) != 0u,
          "inspected blocker was not recorded for the map");
    game.lair_keys[1] = 1u;
    game.circuit_keys = 1;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(strcmp(
              lok_world_rooms[game.current_room].id,
              "rootglass-foundry-sealed-crossing") == 0 &&
          game.lair_keys[1] == 0u &&
          game.circuit_keys == 0,
          "local circuit key was not consumed by its lair door");
    CHECK(door != NULL &&
          (game.opened_exits[door->state_index / 64u] &
           (UINT64_C(1) << (door->state_index % 64u))) != 0u,
          "opened lair door was not persisted");
    CHECK(lok_game_enter_room(
              &game, room_index, 464.0f, 176.0f),
          "could not re-enter local-key test room");
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(strcmp(
              lok_world_rooms[game.current_room].id,
              "rootglass-foundry-sealed-crossing") == 0,
          "persistently opened lair door asked for another key");

    room_index = lok_world_find_room("parallax-gate");
    echo_index = lok_world_find_corresponding(room_index, "echo");
    CHECK(echo_index != SIZE_MAX &&
          lok_game_enter_room(
              &game, room_index, 256.0f, 176.0f),
          "paired-layer phase test could not enter its gate");
    game.world_flags |=
        LOK_WORLD_FLAG_PHASE_DIAL |
        LOK_WORLD_FLAG_ECHO_STABILIZER |
        LOK_WORLD_FLAG_TUNER_WHISTLE;
    (void)memset(&input, 0, sizeof input);
    input.interact_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.current_room == echo_index &&
          strcmp(lok_world_rooms[game.current_room].layer,
                 "echo") == 0,
          "Phase Dial did not enter the corresponding Echo room");
    room_index = lok_world_find_room("echo-crash-hollow");
    CHECK(lok_game_enter_room(
              &game, room_index, 256.0f, 176.0f),
          "could not enter Return Ping test room");
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(strcmp(lok_world_rooms[game.current_room].layer,
                 "hearthside") == 0,
          "Tuner Whistle did not return from an Echo coordinate");
    CHECK(lok_game_validate(&game, NULL, 0u),
          "tool, phase, and local-key state ended invalid");
}

static void begin_minigame_play(lok_game *game)
{
    lok_input input;
    (void)memset(&input, 0, sizeof input);
    lok_game_update(game, &input, LOK_TICK_SECONDS);
    (void)memset(&input, 0, sizeof input);
    input.interact_pressed = true;
    lok_game_update(game, &input, LOK_TICK_SECONDS);
}

static void exit_minigame_result(lok_game *game)
{
    lok_input input;
    (void)memset(&input, 0, sizeof input);
    input.cinematic_cancel_pressed = true;
    lok_game_update(game, &input, LOK_TICK_SECONDS);
    (void)memset(&input, 0, sizeof input);
    lok_game_update(game, &input, LOK_TICK_SECONDS);
}

static void test_beacon_transit(void)
{
    lok_game game;
    lok_input input;
    size_t origin;
    size_t destination;
    size_t stop;

    lok_game_init(&game);
    origin = lok_game_transit_stop_room(0u);
    destination = lok_game_transit_stop_room(1u);
    CHECK(origin != SIZE_MAX && destination != SIZE_MAX &&
          origin != destination,
          "six-stop beacon transit catalog is incomplete");
    for (stop = 0u; stop < LOK_TRANSIT_STOP_COUNT; ++stop) {
        size_t room_index = lok_game_transit_stop_room(stop);
        CHECK(room_index < lok_world_room_count &&
              lok_world_rooms[room_index].phase_gate &&
              strcmp(lok_world_rooms[room_index].layer,
                     "hearthside") == 0 &&
              lok_game_transit_stop_name(stop)[0] != '\0',
              "beacon transit stop is not a named Hearthside gate");
    }
    CHECK(lok_game_enter_room(
              &game, destination, 256.0f, 176.0f) &&
          lok_game_enter_room(
              &game, origin, 256.0f, 176.0f),
          "beacon transit fixture could not visit its two stops");
    game.world_flags |=
        LOK_WORLD_FLAG_LEAF_SIGIL |
        LOK_WORLD_FLAG_WAVE_SIGIL;
    CHECK(lok_game_transit_unlocked(&game),
          "two Relay Sigils did not unlock beacon transit");
    (void)memset(&input, 0, sizeof input);
    input.interact_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.transit_active && game.transit_selection == 0,
          "Hearthside beacon did not open transit selection");
    (void)memset(&input, 0, sizeof input);
    input.menu_down_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.transit_selection == 2,
          "beacon transit selection did not reach Mosswire");
    (void)memset(&input, 0, sizeof input);
    input.interact_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(!game.transit_active &&
          game.current_room == destination &&
          strcmp(game.notice, "BEACON TRANSIT COMPLETE") == 0,
          "beacon transit did not arrive at a visited stop");
    CHECK(lok_game_validate(&game, NULL, 0u),
          "beacon transit left invalid campaign state");
}

static void test_campaign_minigames(void)
{
    lok_game game;
    lok_input input;
    size_t room_index;
    int step;

    lok_game_init(&game);
    room_index = lok_world_find_room("ember-range-yard");
    CHECK(lok_game_enter_room(
              &game, room_index, 256.0f, 176.0f),
          "could not enter Ember Range");
    (void)memset(&input, 0, sizeof input);
    input.interact_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.minigame_kind == LOK_MINIGAME_EMBER_RANGE,
          "Ember Range did not start");
    begin_minigame_play(&game);
    CHECK(game.minigame_phase == LOK_MINIGAME_PHASE_PLAY,
          "Ember Range briefing did not enter play");
    for (step = 0; step < 8; ++step) {
        game.minigame_cursor = game.minigame_target;
        (void)memset(&input, 0, sizeof input);
        input.attack_pressed = true;
        lok_game_update(&game, &input, LOK_TICK_SECONDS);
    }
    CHECK(game.minigame_phase == LOK_MINIGAME_PHASE_RESULT &&
          game.minigame_result_medal &&
          game.minigame_records[0] == 8u &&
          (game.world_flags & LOK_WORLD_FLAG_RANGE_MEDAL) != 0u,
          "Ember Range score or medal did not persist");
    {
        int sparks_after_medal = game.sparks;
        (void)memset(&input, 0, sizeof input);
        input.interact_pressed = true;
        lok_game_update(&game, &input, LOK_TICK_SECONDS);
        (void)memset(&input, 0, sizeof input);
        lok_game_update(&game, &input, LOK_TICK_SECONDS);
        CHECK(game.minigame_phase == LOK_MINIGAME_PHASE_PLAY,
              "minigame result could not enter a retry");
        input.cinematic_cancel_pressed = true;
        lok_game_update(&game, &input, LOK_TICK_SECONDS);
        CHECK(game.minigame_phase == LOK_MINIGAME_PHASE_RESULT &&
              !game.minigame_result_medal &&
              game.sparks == sparks_after_medal,
              "failed retry changed a one-time medal reward");
    }
    exit_minigame_result(&game);
    CHECK(game.minigame_kind == LOK_MINIGAME_NONE,
          "Ember Range result could not return to town");

    room_index = lok_world_find_room("coilport-switchhouse");
    CHECK(lok_game_enter_room(
              &game, room_index, 128.0f, 176.0f),
          "could not enter Circuit Weave");
    (void)memset(&input, 0, sizeof input);
    input.interact_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.minigame_kind == LOK_MINIGAME_CIRCUIT_WEAVE,
          "Circuit Weave did not start");
    begin_minigame_play(&game);
    (void)memset(&input, 0, sizeof input);
    input.inventory_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    {
        float practice_timer = game.minigame_timer;
        advance_ticks(&game, 120);
        CHECK(game.minigame_practice &&
              game.minigame_timer == practice_timer,
              "untimed minigame practice still consumed its clock");
    }
    (void)memset(&input, 0, sizeof input);
    input.cinematic_cancel_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.minigame_phase == LOK_MINIGAME_PHASE_RESULT &&
          !game.minigame_result_medal,
          "practice incorrectly awarded a medal");
    (void)memset(&input, 0, sizeof input);
    input.interact_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    (void)memset(&input, 0, sizeof input);
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    for (step = 0; step < 6; ++step) {
        game.minigame_cursor = game.minigame_target;
        (void)memset(&input, 0, sizeof input);
        input.interact_pressed = true;
        lok_game_update(&game, &input, LOK_TICK_SECONDS);
    }
    CHECK(game.minigame_phase == LOK_MINIGAME_PHASE_RESULT &&
          game.minigame_records[1] == 6u &&
          (game.world_flags & LOK_WORLD_FLAG_CIRCUIT_MEDAL) != 0u,
          "Circuit Weave score or medal did not persist");
    exit_minigame_result(&game);

    room_index = lok_world_find_room("relay-run-platform");
    CHECK(lok_game_enter_room(
              &game, room_index, 256.0f, 176.0f),
          "could not enter Relay Run");
    (void)memset(&input, 0, sizeof input);
    input.interact_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.minigame_kind == LOK_MINIGAME_RELAY_RUN,
          "Relay Run did not start");
    begin_minigame_play(&game);
    for (step = 0; step < 4000 &&
         game.minigame_phase == LOK_MINIGAME_PHASE_PLAY; ++step) {
        (void)memset(&input, 0, sizeof input);
        input.move_x = 1;
        lok_game_update(&game, &input, LOK_TICK_SECONDS);
    }
    CHECK(game.minigame_phase == LOK_MINIGAME_PHASE_RESULT &&
          game.minigame_records[2] >= 12u &&
          (game.world_flags & LOK_WORLD_FLAG_RELAY_MEDAL) != 0u,
          "Relay Run score or medal did not persist");
    exit_minigame_result(&game);
    CHECK(game.minigame_kind == LOK_MINIGAME_NONE,
          "Relay Run result could not return to town");
    CHECK(lok_game_validate(&game, NULL, 0u),
          "minigame progression ended invalid");
}

static void test_campaign_story_and_bosses(void)
{
    lok_game game;
    const char *scene;
    bool sequence;
    uint64_t previous_flags;
    size_t previous_room;
    size_t boss_room;

    lok_game_init(&game);
    game.world_flags = LOK_WORLD_FLAG_SALVAGED_RIFLE;
    CHECK(strstr(lok_game_objective(&game), "COLD SPARK") != NULL,
          "objective did not direct the prologue");
    game.world_flags |= LOK_WORLD_FLAG_COLD_SPARK_CLEARED;
    CHECK(strstr(lok_game_objective(&game), "BEAM EMITTER") != NULL,
          "objective did not direct the emitter recovery");
    game.world_flags |= LOK_WORLD_FLAG_BEAM_EMITTER;
    CHECK(strstr(lok_game_objective(&game), "LEAF") != NULL,
          "objective did not direct the three relay routes");
    game.world_flags |=
        LOK_WORLD_FLAG_LEAF_SIGIL |
        LOK_WORLD_FLAG_WAVE_SIGIL |
        LOK_WORLD_FLAG_PEAK_SIGIL;
    CHECK(strstr(lok_game_objective(&game), "VENN") != NULL,
          "objective did not direct the midpoint");
    game.world_flags |= LOK_WORLD_FLAG_PHASE_DIAL;
    CHECK(strstr(lok_game_objective(&game), "TWO BEACON") != NULL,
          "objective did not direct the two Core routes");
    game.world_flags |=
        LOK_WORLD_FLAG_RAIL_CORE |
        LOK_WORLD_FLAG_CROWN_CORE;
    CHECK(strstr(lok_game_objective(&game), "NULL HEARTH") != NULL,
          "objective did not direct the finale");
    game.world_flags |= LOK_WORLD_FLAG_SOVEREIGN_DEFEATED;
    CHECK(strstr(lok_game_objective(&game), "SHARE FIRE") != NULL,
          "objective did not direct the Common Hearth");
    game.world_flags |= LOK_WORLD_FLAG_COMMON_HEARTH_LIT;
    CHECK(strstr(lok_game_objective(&game), "COMMON ROADS") != NULL,
          "postgame objective did not acknowledge completion");

    lok_game_init(&game);
    previous_flags = game.world_flags;
    game.world_flags |= LOK_WORLD_FLAG_ECHO_SCANNER;
    previous_room = game.current_room;
    CHECK(lok_game_enter_room(
              &game,
              lok_world_find_room("cold-spark-sealed-gallery"),
              256.0f, 176.0f),
          "story test could not enter the Cold Spark vision room");
    scene = lok_game_claim_cinematic(
        &game, previous_room, previous_flags, &sequence);
    CHECK(scene != NULL &&
          strcmp(scene, "cold-spark-vision") == 0 && !sequence,
          "Echo Scanner did not claim the Cold Spark story scene");
    CHECK(lok_game_claim_cinematic(
              &game, previous_room, previous_flags,
              &sequence) == NULL,
          "a claimed story scene repeated");

    previous_flags = game.world_flags;
    game.world_flags |= LOK_WORLD_FLAG_LEAF_SIGIL;
    scene = lok_game_claim_cinematic(
        &game, game.current_room, previous_flags, &sequence);
    CHECK(scene != NULL &&
          strcmp(scene, "sootbloom-restored") == 0,
          "Leaf Sigil did not claim its restored-region scene");
    previous_flags = game.world_flags;
    game.world_flags |= LOK_WORLD_FLAG_PHASE_DIAL;
    scene = lok_game_claim_cinematic(
        &game, game.current_room, previous_flags, &sequence);
    CHECK(scene != NULL && strcmp(scene, "venn-rescue") == 0,
          "Phase Dial did not claim Venn's rescue scene");

    previous_room = game.current_room;
    boss_room = lok_world_find_room("null-sovereign-chamber");
    CHECK(lok_game_enter_room(
              &game, boss_room, 256.0f, 240.0f),
          "could not enter final story trigger room");
    scene = lok_game_claim_cinematic(
        &game, previous_room, game.world_flags, &sequence);
    CHECK(scene != NULL &&
          strcmp(scene, "null-hearth-confrontation") == 0,
          "final chamber did not claim the Sovereign confrontation");
    previous_flags = game.world_flags;
    game.world_flags |= LOK_WORLD_FLAG_COMMON_HEARTH_LIT;
    scene = lok_game_claim_cinematic(
        &game, game.current_room, previous_flags, &sequence);
    CHECK(scene != NULL &&
          strcmp(scene, "common-hearth-ignition") == 0 &&
          sequence &&
          (game.story_events & LOK_STORY_EPILOGUE) != 0u,
          "Common Hearth did not claim the two-scene ending");

    boss_room = lok_world_find_room("rootglass-foundry-boss");
    CHECK(lok_game_enter_room(
              &game, boss_room, 256.0f, 240.0f) &&
          game.enemy_count == 1u &&
          game.enemies[0].boss &&
          game.enemies[0].boss_atlas_index == 0,
          "regional boss did not load its authored large atlas");
    game.world_flags |= LOK_WORLD_FLAG_CINDER_CHARGES;
    game.selected_tool = LOK_TOOL_CINDER_CHARGES;
    game.enemies[0].vitality = 13;
    game.enemies[0].invulnerability_timer = 0.0f;
    game.tool_cooldown = 0.0f;
    CHECK(lok_game_use_selected_tool(&game) &&
          game.enemies[0].boss_phase == 2,
          "regional boss did not enter its second behavior phase");
    game.enemies[0].vitality = 7;
    game.enemies[0].invulnerability_timer = 0.0f;
    game.tool_cooldown = 0.0f;
    CHECK(lok_game_use_selected_tool(&game) &&
          game.enemies[0].boss_phase == 3,
          "regional boss did not enter its final behavior phase");
}

static bool write_v1_save(const char *base_directory)
{
    kilixstate_options options;
    kilixstate_store store;
    kilixstate_writer writer;
    uint8_t payload[512];
    uint64_t visited[2] = {0u, 0u};
    size_t index;
    bool encoded;

    if (lok_world_start_room >= 128u) return false;
    visited[lok_world_start_room / 64u] |=
        UINT64_C(1) << (lok_world_start_room % 64u);
    kilixstate_writer_init(&writer, payload, sizeof payload);
    encoded =
        kilixstate_write_u32(&writer, UINT32_C(1)) &&
        kilixstate_write_u32(
            &writer, (uint32_t)lok_world_start_room) &&
        kilixstate_write_i32(
            &writer, (int32_t)lroundf(
                         lok_world_start_x * 256.0f)) &&
        kilixstate_write_i32(
            &writer, (int32_t)lroundf(
                         lok_world_start_y * 256.0f)) &&
        kilixstate_write_i32(&writer, INT32_C(5)) &&
        kilixstate_write_i32(&writer, INT32_C(6)) &&
        kilixstate_write_i32(&writer, INT32_C(7)) &&
        kilixstate_write_i32(&writer, INT32_C(8)) &&
        kilixstate_write_u8(
            &writer, (uint8_t)LOK_DIRECTION_RIGHT) &&
        kilixstate_write_i32(&writer, INT32_C(19)) &&
        kilixstate_write_i32(&writer, INT32_C(1)) &&
        kilixstate_write_u64(
            &writer,
            LOK_WORLD_FLAG_SALVAGED_RIFLE |
            LOK_WORLD_FLAG_CIRCUIT_KEY |
            LOK_WORLD_FLAG_HEARTHMARKET_CANISTER) &&
        kilixstate_write_u64(&writer, UINT64_C(1234));
    for (index = 0u; encoded && index < 2u; ++index)
        encoded = kilixstate_write_u64(&writer, visited[index]);
    for (index = 0u; encoded && index < 2u; ++index)
        encoded = kilixstate_write_u64(&writer, UINT64_C(0));
    for (index = 0u; encoded && index < 8u; ++index)
        encoded = kilixstate_write_u64(&writer, UINT64_C(0));
    if (!encoded ||
        kilixstate_writer_result(&writer) != KILIXSTATE_CODEC_OK)
        return false;

    kilixstate_options_init(&options);
    options.app_id = "legend-of-kilix";
    options.filename = "slot-1.sav";
    options.base_directory = base_directory;
    options.max_payload = 4096u;
    options.format = KILIXSTATE_FORMAT_CRC32;
    (void)memset(&store, 0, sizeof store);
    if (kilixstate_store_init(&store, &options) != KILIXSTATE_OK)
        return false;
    if (kilixstate_save(
            &store, payload,
            kilixstate_writer_size(&writer)) != KILIXSTATE_OK) {
        kilixstate_store_close(&store);
        return false;
    }
    kilixstate_store_close(&store);
    return true;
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
    game.circuit_keys = 3;
    game.world_flags |=
        (uint64_t)LOK_WORLD_FLAG_CIRCUIT_KEY;
    game.vitality = 4;
    game.rifle_charge = 3;
    game.visited_rooms[3] |= UINT64_C(1) << 2;
    game.cleared_rooms[2] |= UINT64_C(1) << 4;
    game.opened_exits[6] |= UINT64_C(1) << 7;
    game.inspected_exits[5] |= UINT64_C(1) << 11;
    game.lair_keys[4] = 2u;
    game.site_schematics = UINT8_C(0x12);
    game.pulse_locators = UINT8_C(0x21);
    game.story_events =
        (uint16_t)(LOK_STORY_OPENING |
                   LOK_STORY_COLD_SPARK_VISION);
    game.selected_tool = LOK_TOOL_HEARTH_PRISM;
    game.world_flags |= LOK_WORLD_FLAG_HEARTH_PRISM;
    game.minigame_records[0] = 7u;
    game.minigame_records[1] = 6u;
    game.minigame_records[2] = 12u;
    game.canister_slots = 3u;
    game.canister_contents[0] =
        (uint8_t)LOK_CANISTER_EMBER_GEL;
    game.canister_contents[1] =
        (uint8_t)LOK_CANISTER_CHARGE_COOLANT;
    game.canister_contents[2] =
        (uint8_t)LOK_CANISTER_UTILITY_MOTE;
    game.world_flags |=
        (uint64_t)LOK_WORLD_FLAG_HEARTHMARKET_CANISTER;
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
          loaded.sparks == 37 && loaded.circuit_keys == 3 &&
          loaded.world_flags == game.world_flags &&
          loaded.play_time_ticks == game.play_time_ticks &&
          memcmp(loaded.visited_rooms, game.visited_rooms,
                 sizeof game.visited_rooms) == 0 &&
          memcmp(loaded.cleared_rooms, game.cleared_rooms,
                 sizeof game.cleared_rooms) == 0 &&
          memcmp(loaded.opened_exits, game.opened_exits,
                 sizeof game.opened_exits) == 0 &&
          memcmp(loaded.inspected_exits, game.inspected_exits,
                 sizeof game.inspected_exits) == 0 &&
          memcmp(loaded.lair_keys, game.lair_keys,
                 sizeof game.lair_keys) == 0 &&
          loaded.site_schematics == game.site_schematics &&
          loaded.pulse_locators == game.pulse_locators &&
          loaded.story_events == game.story_events &&
          loaded.selected_tool == game.selected_tool &&
          loaded.canister_slots == game.canister_slots &&
          memcmp(loaded.canister_contents, game.canister_contents,
                 sizeof game.canister_contents) == 0 &&
          memcmp(loaded.minigame_records, game.minigame_records,
                 sizeof game.minigame_records) == 0,
          "save/load did not preserve campaign progression");

    game.sparks = 82;
    CHECK(lok_game_save_slot(
              &game, 2u, base_directory, error, sizeof error) ==
              LOK_SAVE_OK,
          "second save slot could not be written");
    game.sparks = 143;
    CHECK(lok_game_save_slot(
              &game, 3u, base_directory, error, sizeof error) ==
              LOK_SAVE_OK,
          "third save slot could not be written");
    lok_game_init(&loaded);
    CHECK(lok_game_load_slot(
              &loaded, 2u, base_directory, error, sizeof error) ==
              LOK_SAVE_OK &&
          loaded.sparks == 82,
          "second save slot was not isolated");
    CHECK(lok_game_load_slot(
              &loaded, 3u, base_directory, error, sizeof error) ==
              LOK_SAVE_OK &&
          loaded.sparks == 143,
          "third save slot was not isolated");
    CHECK(lok_game_save_slot(
              &game, 0u, base_directory, error, sizeof error) ==
              LOK_SAVE_INVALID,
          "out-of-range save slot was accepted");

    file = fopen(save_path, "ab");
    CHECK(file != NULL, "could not open save for trailing-data test");
    if (file != NULL) {
        bool appended = fputc(0x5a, file) != EOF;
        bool closed = fclose(file) == 0;
        file = NULL;
        CHECK(appended && closed, "could not append trailing save data");
        loaded.sparks = 701;
        CHECK(lok_game_load_slot(
                  &loaded, 1u, base_directory,
                  error, sizeof error) == LOK_SAVE_CORRUPT &&
              loaded.sparks == 701,
              "save with trailing data was accepted or mutated state");
    }
    CHECK(lok_game_save_slot(
              &game, 1u, base_directory, error, sizeof error) ==
              LOK_SAVE_OK &&
          stat(save_path, &status) == 0 &&
          status.st_size > 1,
          "could not restore save before truncation test");
    CHECK(truncate(save_path, status.st_size - 1) == 0,
          "could not truncate temporary save");
    loaded.sparks = 702;
    CHECK(lok_game_load_slot(
              &loaded, 1u, base_directory,
              error, sizeof error) == LOK_SAVE_CORRUPT &&
          loaded.sparks == 702,
          "truncated save was accepted or mutated state");
    CHECK(lok_game_save_slot(
              &game, 1u, base_directory, error, sizeof error) ==
              LOK_SAVE_OK,
          "could not restore save before checksum test");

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
    CHECK(write_v1_save(base_directory),
          "could not create a private v1 migration fixture");
    lok_game_init(&loaded);
    CHECK(lok_game_load_slot(
              &loaded, 1u, base_directory,
              error, sizeof error) == LOK_SAVE_OK &&
          loaded.vitality == 5 &&
          loaded.maximum_vitality == 6 &&
          loaded.rifle_charge == 7 &&
          loaded.sparks == 19 &&
          loaded.circuit_keys == 1 &&
          loaded.lair_keys[0] == 1u &&
          loaded.canister_slots == 1u &&
          loaded.canister_contents[0] ==
              (uint8_t)LOK_CANISTER_EMBER_GEL &&
          loaded.play_time_ticks == UINT64_C(1234),
          "v1 save did not migrate into the current campaign schema");
    CHECK(lok_game_delete_slot(
              1u, base_directory, error, sizeof error) == LOK_SAVE_OK,
          "migrated temporary save could not be deleted");
    CHECK(lok_game_delete_slot(
              2u, base_directory, error, sizeof error) == LOK_SAVE_OK &&
          lok_game_delete_slot(
              3u, base_directory, error, sizeof error) == LOK_SAVE_OK,
          "temporary secondary slots could not be deleted");
    (void)rmdir(app_directory);
    (void)rmdir(base_directory);
}

static void test_render_is_deterministic_and_pure(void)
{
    lok_game game;
    lok_game snapshot;
    lok_game tie_game;
    lok_enemy swapped_enemy;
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
    uint64_t equal_tie_hash;
    uint64_t reordered_tie_hash;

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
    tie_game = game;
    tie_game.simulation_tick = 0u;
    tie_game.player_x = 320.0f;
    tie_game.player_y = 280.0f;
    tie_game.enemies[0].x = 250.0f;
    tie_game.enemies[0].y = 200.0f;
    tie_game.enemies[1].x = 260.0f;
    tie_game.enemies[1].y = 200.0f;
    lok_render_frame(&renderer, &tie_game);
    equal_tie_hash = lok_renderer_hash(&renderer);
    swapped_enemy = tie_game.enemies[0];
    tie_game.enemies[0] = tie_game.enemies[1];
    tie_game.enemies[1] = swapped_enemy;
    lok_render_frame(&renderer, &tie_game);
    reordered_tie_hash = lok_renderer_hash(&renderer);
    CHECK(equal_tie_hash != 0u && equal_tie_hash == reordered_tie_hash,
          "equal-Y draw order depended on enemy storage order");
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
    {
        const bool empty_slots[3] = {false, false, false};
        lok_render_title(&renderer, empty_slots, 1u, "");
    }
    title_new_hash = lok_renderer_hash(&renderer);
    {
        const bool occupied_slots[3] = {true, false, true};
        lok_render_title(&renderer, occupied_slots, 3u, "");
    }
    title_continue_hash = lok_renderer_hash(&renderer);
    CHECK(title_new_hash != 0u &&
          title_continue_hash != title_new_hash,
          "title save-slot states were not visibly distinct");
    lok_game_init(&game);
    CHECK(lok_game_enter_room(
              &game, lok_world_find_room("hearthmarket-crossroads"),
              256.0f, 176.0f),
          "could not prepare map render state");
    lok_render_map(&renderer, &game, false);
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

static void record_campaign_frame(lok_renderer *renderer, lok_game *game,
                                  uint64_t *aggregate, size_t *frame_count)
{
    lok_game snapshot = *game;
    uint64_t hash;
    lok_render_frame(renderer, game);
    hash = lok_renderer_hash(renderer);
    CHECK(hash != 0u, "render corpus produced an empty frame");
    CHECK(memcmp(game, &snapshot, sizeof *game) == 0,
          "render corpus mutated campaign state");
    *aggregate ^= hash;
    *aggregate *= UINT64_C(1099511628211);
    *frame_count += 1u;
}

static void test_full_render_corpus(void)
{
    static const char *representative_rooms[] = {
        "crash-hollow",
        "hearthmarket-forge-row",
        "cold-spark-cave",
        "rootglass-foundry-entry",
        "echo-crash-hollow",
        "common-hearth",
    };
    lok_renderer renderer;
    lok_game game;
    lok_game snapshot;
    uint64_t aggregate = UINT64_C(1469598103934665603);
    size_t frame_count = 0u;
    size_t index;
    int direction;
    int clip;

    CHECK(lok_renderer_init(&renderer, 1280, 800),
          "golden render-corpus renderer initialization failed");
    if (renderer.width == 0) return;

    for (direction = (int)LOK_DIRECTION_DOWN;
         direction <= (int)LOK_DIRECTION_UP; ++direction) {
        for (clip = 0; clip < 7; ++clip) {
            lok_game_init(&game);
            game.world_flags |=
                LOK_WORLD_FLAG_SALVAGED_RIFLE |
                LOK_WORLD_FLAG_BEAM_EMITTER;
            game.beam_emitter_unlocked = true;
            game.facing = (lok_direction)direction;
            game.simulation_tick =
                UINT64_C(8) + (uint64_t)(unsigned int)direction;
            if (clip == 1) {
                game.player_moving = true;
            } else if (clip == 2) {
                game.last_attack = LOK_ATTACK_RIFLE_BUTT;
                game.attack_animation_timer = 0.22f;
                game.rifle_butt_timer = 0.08f;
            } else if (clip == 3) {
                game.last_attack = LOK_ATTACK_LASER;
                game.attack_animation_timer = 0.20f;
                game.laser.velocity_x =
                    direction == (int)LOK_DIRECTION_LEFT ? -420.0f :
                    direction == (int)LOK_DIRECTION_RIGHT ? 420.0f : 0.0f;
                game.laser.velocity_y =
                    direction == (int)LOK_DIRECTION_UP ? -420.0f :
                    direction == (int)LOK_DIRECTION_DOWN ? 420.0f : 0.0f;
            } else if (clip == 4) {
                game.hurt_animation_timer = 0.16f;
            } else if (clip == 5) {
                game.item_raise_timer = 0.50f;
                game.item_raise_kind = LOK_PICKUP_LEAF_SIGIL;
            } else if (clip == 6) {
                game.vitality = 0;
                game.knockout_timer = 1.10f;
            }
            record_campaign_frame(
                &renderer, &game, &aggregate, &frame_count);
        }
    }

    for (index = 0u;
         index < sizeof representative_rooms /
                 sizeof representative_rooms[0]; ++index) {
        size_t room_index =
            lok_world_find_room(representative_rooms[index]);
        lok_game_init(&game);
        CHECK(room_index != SIZE_MAX &&
              lok_game_enter_room(
                  &game, room_index, 256.0f, 176.0f),
              "representative terrain room could not be rendered");
        record_campaign_frame(
            &renderer, &game, &aggregate, &frame_count);
    }

    for (index = 0u; index < lok_world_room_count; ++index) {
        if (!lok_world_rooms[index].boss) continue;
        lok_game_init(&game);
        CHECK(lok_game_enter_room(
                  &game, index, 256.0f, 240.0f) &&
              game.enemy_count > 0u &&
              game.enemies[0].boss,
              "boss corpus room could not be entered");
        record_campaign_frame(
            &renderer, &game, &aggregate, &frame_count);
    }

    lok_game_init(&game);
    game.world_flags |=
        LOK_WORLD_FLAG_ECHO_SCANNER |
        LOK_WORLD_FLAG_CINDER_CHARGES |
        LOK_WORLD_FLAG_FORGE_PAWS |
        LOK_WORLD_FLAG_MAGLINE |
        LOK_WORLD_FLAG_HEARTH_PRISM |
        LOK_WORLD_FLAG_ARCSTEP_SOLES |
        LOK_WORLD_FLAG_HEARTHMARKET_CANISTER |
        LOK_WORLD_FLAG_LEAF_SIGIL |
        LOK_WORLD_FLAG_WAVE_SIGIL |
        LOK_WORLD_FLAG_PEAK_SIGIL |
        LOK_WORLD_FLAG_RAIL_CORE |
        LOK_WORLD_FLAG_CROWN_CORE;
    game.canister_slots = LOK_MAX_CANISTERS;
    game.canister_contents[0] = (uint8_t)LOK_CANISTER_EMBER_GEL;
    game.canister_contents[1] =
        (uint8_t)LOK_CANISTER_CHARGE_COOLANT;
    game.canister_contents[2] =
        (uint8_t)LOK_CANISTER_UTILITY_MOTE;
    game.inventory_active = true;
    record_campaign_frame(
        &renderer, &game, &aggregate, &frame_count);

    CHECK(lok_game_enter_room(
              &game,
              lok_world_find_room("hearthmarket-forge-row"),
              256.0f, 176.0f),
          "shop corpus room could not be entered");
    game.inventory_active = false;
    game.shop_active = true;
    record_campaign_frame(
        &renderer, &game, &aggregate, &frame_count);

    for (index = 0u; index < lok_world_room_count; ++index)
        game.visited_rooms[index / 64u] |=
            UINT64_C(1) << (index % 64u);
    for (index = 0u; index < LOK_WORLD_EXIT_WORDS; ++index)
        game.opened_exits[index] = UINT64_MAX;
    game.site_schematics = UINT8_C(0x7f);
    game.pulse_locators = UINT8_C(0x7f);
    game.shop_active = false;
    snapshot = game;
    lok_render_map(&renderer, &game, false);
    CHECK(lok_renderer_hash(&renderer) != 0u &&
          memcmp(&game, &snapshot, sizeof game) == 0,
          "Hearthside map corpus frame was impure");
    aggregate ^= lok_renderer_hash(&renderer);
    aggregate *= UINT64_C(1099511628211);
    frame_count += 1u;
    lok_render_map(&renderer, &game, true);
    CHECK(lok_renderer_hash(&renderer) != 0u &&
          memcmp(&game, &snapshot, sizeof game) == 0,
          "Echo map corpus frame was impure");
    aggregate ^= lok_renderer_hash(&renderer);
    aggregate *= UINT64_C(1099511628211);
    frame_count += 1u;

    CHECK(lok_game_enter_room(
              &game,
              lok_world_find_room("rootglass-foundry-entry"),
              256.0f, 176.0f),
          "lair schematic corpus room could not be entered");
    snapshot = game;
    lok_render_map(&renderer, &game, false);
    CHECK(lok_renderer_hash(&renderer) != 0u &&
          memcmp(&game, &snapshot, sizeof game) == 0,
          "lair schematic map corpus frame was impure");
    aggregate ^= lok_renderer_hash(&renderer);
    aggregate *= UINT64_C(1099511628211);
    frame_count += 1u;

    snapshot = game;
    lok_render_help(&renderer, &game);
    CHECK(lok_renderer_hash(&renderer) != 0u &&
          memcmp(&game, &snapshot, sizeof game) == 0,
          "help corpus frame was impure");
    aggregate ^= lok_renderer_hash(&renderer);
    aggregate *= UINT64_C(1099511628211);
    frame_count += 1u;

    game.transit_active = true;
    game.transit_selection = 3;
    game.world_flags |=
        LOK_WORLD_FLAG_LEAF_SIGIL |
        LOK_WORLD_FLAG_WAVE_SIGIL;
    snapshot = game;
    lok_render_frame(&renderer, &game);
    CHECK(lok_renderer_hash(&renderer) != 0u &&
          memcmp(&game, &snapshot, sizeof game) == 0,
          "beacon transit corpus frame was impure");
    aggregate ^= lok_renderer_hash(&renderer);
    aggregate *= UINT64_C(1099511628211);
    frame_count += 1u;
    game.transit_active = false;

    for (index = (size_t)LOK_MINIGAME_EMBER_RANGE;
         index < (size_t)LOK_MINIGAME_COUNT; ++index) {
        static const lok_minigame_phase phases[] = {
            LOK_MINIGAME_PHASE_BRIEFING,
            LOK_MINIGAME_PHASE_PLAY,
            LOK_MINIGAME_PHASE_RESULT,
        };
        size_t phase_index;
        for (phase_index = 0u;
             phase_index < sizeof phases / sizeof phases[0];
             ++phase_index) {
            lok_game_init(&game);
            game.minigame_kind = (lok_minigame_kind)index;
            game.minigame_phase = phases[phase_index];
            game.minigame_timer = 31.0f;
            game.minigame_score =
                phases[phase_index] == LOK_MINIGAME_PHASE_RESULT ?
                12 : 3;
            game.minigame_result_medal =
                phases[phase_index] == LOK_MINIGAME_PHASE_RESULT;
            record_campaign_frame(
                &renderer, &game, &aggregate, &frame_count);
        }
    }

    {
        const bool slots[3] = {true, false, true};
        lok_render_title(&renderer, slots, 3u, "SLOT 3 READY");
        CHECK(lok_renderer_hash(&renderer) != 0u,
              "three-slot title corpus frame was empty");
        aggregate ^= lok_renderer_hash(&renderer);
        aggregate *= UINT64_C(1099511628211);
        frame_count += 1u;
    }

    lok_game_init(&game);
    game.world_flags |=
        LOK_WORLD_FLAG_SOVEREIGN_DEFEATED |
        LOK_WORLD_FLAG_COMMON_HEARTH_LIT;
    CHECK(lok_game_enter_room(
              &game, lok_world_find_room("common-hearth"),
              256.0f, 176.0f),
          "victory corpus room could not be entered");
    record_campaign_frame(
        &renderer, &game, &aggregate, &frame_count);

    {
        int width = renderer.width;
        int height = renderer.height;
        size_t pixels = lok_renderer_pixel_count(&renderer);
        CHECK(!lok_renderer_resize(&renderer, 0, height) &&
              renderer.width == width &&
              renderer.height == height &&
              lok_renderer_pixel_count(&renderer) == pixels &&
              lok_renderer_assets_ready(&renderer),
              "failed resize was not transactional");
    }
    CHECK(frame_count >= 56u && aggregate != 0u,
          "full render corpus did not cover every required scene class");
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
    CHECK(variants == 108u,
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
    test_boundary_collision_and_fallbacks();
    test_player_combat_hits_and_clear();
    test_enemy_retaliation();
    test_campaign_world();
    test_runtime_world_progression();
    test_settlement_dialogue_and_shop();
    test_campaign_tools_phase_and_local_keys();
    test_beacon_transit();
    test_campaign_minigames();
    test_campaign_story_and_bosses();
    test_save_round_trip_and_recovery();
    test_render_is_deterministic_and_pure();
    test_full_render_corpus();
    test_semantic_audio();
    test_cinematic_catalog_and_transitions();
    test_cinematic_render_and_persistence();

    if (failures != 0) {
        (void)fprintf(stderr, "FAIL: %d Legend of Kilix skeleton test(s)\n",
                      failures);
        return 1;
    }
    (void)printf(
        "PASS: attack matrix, movement bounds, state validation, "
        "melee/projectile hits, enemy defeat and room clear, "
        "enemy retaliation and dodging, 212-room campaign topology, "
        "six tools, local-key lairs, phase travel, six-stop transit, "
        "three minigames, "
        "seven bosses, story objectives and automatic cinematics, "
        "NPC dialogue and shop economy, private atomic save migration, "
        "runtime graphics, full 1280x800 render corpus, atlas animation, "
        "render purity, "
        "deterministic frame, resize, 108-variant semantic audio, "
        "cinematic index, lazy plates, transitions, triggers, letterbox, "
        "reduced motion, skip, and persistence\n");
    return 0;
}
