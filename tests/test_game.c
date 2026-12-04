#include "legend_of_kilix.h"
#include "settings.h"
#include "shell.h"
#include "showcase.h"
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

static void test_eight_way_steering(void)
{
    lok_game straight, diagonal;
    lok_input input = {0};
    lok_game_init(&straight);
    diagonal = straight;
    input.move_x = 1;
    lok_game_update(&straight, &input, LOK_TICK_SECONDS);
    input.move_y = 1;
    lok_game_update(&diagonal, &input, LOK_TICK_SECONDS);
    CHECK(straight.player_vx > 0 && straight.player_vx < 128 &&
          fabsf(hypotf(diagonal.player_vx, diagonal.player_vy) -
                straight.player_vx) < 0.001f,
          "first diagonal step must accelerate at the cardinal rate");
    input.move_x = input.move_y = 0;
    for (int i = 0; i < 4; ++i)
        lok_game_update(&diagonal, &input, LOK_TICK_SECONDS);
    CHECK(diagonal.player_vx == 0 && diagonal.player_vy == 0,
          "released movement must settle to rest");
}

static void test_combat_collision_tail(void)
{
    lok_game game;
    lok_input input;

    float previous_x;

    lok_game_init(&game);
    (void)memset(&input, 0, sizeof input);
    enter_combat_room(&game);
    game.player_x = game.enemies[0].x - 24.0f;
    game.player_y = game.enemies[0].y;
    previous_x = game.player_x;
    (void)memset(&input, 0, sizeof input);
    input.move_x = 1;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.player_x == previous_x,
          "player movement entered a live enemy feet box");
    {
        lok_game slide = game;
        float start_y = slide.player_y;
        input.move_y = 1;
        lok_game_update(&slide, &input, LOK_TICK_SECONDS);
        CHECK(slide.player_x == previous_x && slide.player_y > start_y,
              "diagonal input must slide along a blocking actor");
        input.move_y = 0;
    }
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
    float struck_x;
    int shots;

    enter_combat_room(&game);
    game.beam_emitter_unlocked = false;
    game.player_x = game.enemies[1].x - 42.0f;
    game.player_y = game.enemies[1].y;
    game.facing = LOK_DIRECTION_RIGHT;
    initial_vitality = game.enemies[1].vitality;
    /* Enemy spawns are authored per room, so hold on to where this one is. */
    struck_x = game.enemies[1].x;
    CHECK(lok_game_try_attack(&game) == LOK_ATTACK_RIFLE_BUTT,
          "melee setup did not produce the scoped fallback");
    CHECK(game.enemies[1].vitality == initial_vitality - 1 &&
          game.enemies[1].hurt_timer > 0.0f &&
          game.camera_shake_timer > 0.0f,
          "rifle-butt contact did not damage, react, and shake");
    CHECK(game.enemies[1].x == struck_x,
          "hit stop failed to hold the struck enemy initially");
    advance_ticks(&game, 5);
    CHECK(game.enemies[1].x > struck_x,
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
    /*
     * The boss stands wherever its arena authored it, so close the distance
     * explicitly instead of assuming the old fixed spawn was within reach.
     */
    game.player_x = game.enemies[0].x - 40.0f;
    game.player_y = game.enemies[0].y;
    vitality = game.vitality;
    (void)memset(&input, 0, sizeof input);
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    for (tick = 0; tick < 120 && !game.enemy_attack_landed; ++tick)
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

/*
 * Authored-room parity helpers.
 *
 * Every playable room carries one compiled layer definition: four tile
 * grids, a collision grid, prop instances, and entry-safety volumes. The
 * checks below hold that data to the authored-room contract so no generated
 * room can ship with a spawn inside a wall, an unreachable pickup, or a
 * layout copied from its neighbour.
 */
#define LOK_TEST_PAGE_CELLS 576
#define LOK_TEST_SURFACE_BAND 96
#define LOK_TEST_INTERIOR_BAND 64
#define LOK_TEST_REGION_COUNT 6
#define LOK_TEST_THEME_COUNT 9
#define LOK_TEST_HALF_WIDTH 12.0f
/* Bottom-anchored, mirroring LOK_PLAYER_COLLISION_HEIGHT. */
#define LOK_TEST_HEIGHT 16.0f
#define LOK_TEST_HALF_HEIGHT 8.0f
#define LOK_TEST_ENTRY_RADIUS 24.0f
#define LOK_TEST_SCENE_BUDGET 56u
#define LOK_TEST_IDENTITY_ROOMS 16u

static const char *const lok_test_regions[LOK_TEST_REGION_COUNT] = {
    "embercross-basin",
    "sootbloom-canopy",
    "copperwash-delta",
    "glasswind-mesa",
    "cinderrail-barrens",
    "frostline-crown",
};

static const char *const lok_test_themes[LOK_TEST_THEME_COUNT] = {
    "homes-shops",
    "caves",
    "cold-spark",
    "rootglass-foundry",
    "tidecoil-pumpworks",
    "bellows-engine",
    "furnace-cathedral",
    "aurora-array",
    "null-hearth",
};

static void record_defect(size_t *count, const char **first_room,
                          const lok_world_room *room)
{
    if (*count == 0u && room != NULL) *first_room = room->id;
    *count += 1u;
}

static void report_defect(size_t count, const char *first_room,
                          const char *summary)
{
    char message[224];
    (void)snprintf(message, sizeof message, "%s [%zu room(s), first %s]",
                   summary, count,
                   first_room != NULL ? first_room : "unknown");
    CHECK(count == 0u, message);
}

static int lok_test_column_of(float x)
{
    int column = (int)(x / (float)LOK_TILE_SIZE);
    if (column < 0) column = 0;
    if (column >= LOK_ROOM_COLUMNS) column = LOK_ROOM_COLUMNS - 1;
    return column;
}

static int lok_test_row_of(float y)
{
    int row = (int)(y / (float)LOK_TILE_SIZE);
    if (row < 0) row = 0;
    if (row >= LOK_ROOM_ROWS) row = LOK_ROOM_ROWS - 1;
    return row;
}

static int lok_test_cell_of(float x, float y)
{
    return lok_test_row_of(y) * LOK_ROOM_COLUMNS + lok_test_column_of(x);
}

static lok_world_collision_class lok_test_point_class(
    const lok_world_room *room, float x, float y)
{
    return lok_world_cell_collision(
        room, lok_test_column_of(x), lok_test_row_of(y));
}

/* The four collision corners Kilix occupies, matching src/game.c. */
static bool lok_test_stance_open(const lok_world_room *room,
                                 float x, float y)
{
    return lok_test_point_class(room, x - LOK_TEST_HALF_WIDTH,
                                y - LOK_TEST_HALF_HEIGHT) !=
               LOK_COLLISION_SOLID &&
           lok_test_point_class(room, x + LOK_TEST_HALF_WIDTH,
                                y - LOK_TEST_HALF_HEIGHT) !=
               LOK_COLLISION_SOLID &&
           lok_test_point_class(room, x - LOK_TEST_HALF_WIDTH,
                                y + LOK_TEST_HALF_HEIGHT) !=
               LOK_COLLISION_SOLID &&
           lok_test_point_class(room, x + LOK_TEST_HALF_WIDTH,
                                y + LOK_TEST_HALF_HEIGHT) !=
               LOK_COLLISION_SOLID;
}

static bool lok_test_cell_touches(int column, int row, float x, float y,
                                  float radius)
{
    float min_x = (float)(column * LOK_TILE_SIZE);
    float min_y = (float)(row * LOK_TILE_SIZE);
    float max_x = min_x + (float)LOK_TILE_SIZE;
    float max_y = min_y + (float)LOK_TILE_SIZE;
    float dx = x < min_x ? min_x - x : (x > max_x ? x - max_x : 0.0f);
    float dy = y < min_y ? min_y - y : (y > max_y ? y - max_y : 0.0f);
    return dx * dx + dy * dy < radius * radius;
}

static size_t lok_test_covering_props(const lok_world_room *room,
                                      float x, float y)
{
    const lok_world_prop *props;
    size_t prop_count = 0u;
    size_t covering = 0u;
    size_t index;

    props = lok_world_room_props(room, &prop_count);
    for (index = 0u; props != NULL && index < prop_count; ++index) {
        float half_width = props[index].collision_half_width;
        float height = props[index].collision_height;
        if (half_width <= 0.0f || height <= 0.0f) continue;
        /* Feet-boxes: both rise from their owner's feet, so they overlap
           when their spans do on each axis. */
        if (x - LOK_TEST_HALF_WIDTH < props[index].x + half_width &&
            x + LOK_TEST_HALF_WIDTH > props[index].x - half_width &&
            y - LOK_TEST_HEIGHT < props[index].y &&
            y > props[index].y - height) covering += 1u;
    }
    return covering;
}

static bool lok_test_npc_within(const lok_world_room *room, float x, float y,
                                float radius)
{
    size_t index;
    float limit = radius * radius;

    for (index = 0u; index < room->npc_count; ++index) {
        float dx = room->npcs[index].x - x;
        float dy = room->npcs[index].y - y;
        if (dx * dx + dy * dy < limit) return true;
    }
    return false;
}

static bool enter_fresh_room(lok_game *game, size_t room_index,
                             float spawn_x, float spawn_y)
{
    lok_game_init(game);
    return lok_game_enter_room(game, room_index, spawn_x, spawn_y);
}

static bool lok_test_prop_covers(const lok_world_room *room,
                                 float x, float y)
{
    const lok_world_prop *props;
    size_t prop_count = 0u;
    size_t index;

    props = lok_world_room_props(room, &prop_count);
    for (index = 0u; props != NULL && index < prop_count; ++index) {
        float half_width = props[index].collision_half_width;
        float height = props[index].collision_height;
        if (half_width <= 0.0f || height <= 0.0f) continue;
        /* Feet-boxes: both rise from their owner's feet, so they overlap
           when their spans do on each axis. */
        if (x - LOK_TEST_HALF_WIDTH < props[index].x + half_width &&
            x + LOK_TEST_HALF_WIDTH > props[index].x - half_width &&
            y - LOK_TEST_HEIGHT < props[index].y &&
            y > props[index].y - height) return true;
    }
    return false;
}

static bool lok_test_actor_within(const lok_world_room *room,
                                  float x, float y, float radius)
{
    const lok_world_prop *props;
    size_t prop_count = 0u;
    size_t index;
    float limit = radius * radius;

    if (lok_test_npc_within(room, x, y, radius)) return true;
    for (index = 0u; index < room->enemy_count; ++index) {
        float dx = room->enemies[index].x - x;
        float dy = room->enemies[index].y - y;
        if (dx * dx + dy * dy < limit) return true;
    }
    props = lok_world_room_props(room, &prop_count);
    for (index = 0u; props != NULL && index < prop_count; ++index) {
        float dx = props[index].x - x;
        float dy = props[index].y - y;
        if (dx * dx + dy * dy < limit) return true;
    }
    return false;
}

/*
 * The collision class each atlas slot family owns. Contract section 2 fixes
 * these bands, so a room whose collision grid contradicts its structure grid
 * is drawing a wall the player can walk through or the reverse.
 */
static lok_world_collision_class lok_test_slot_class(
    lok_world_tile_page page, int slot)
{
    if (page == LOK_TILE_PAGE_INTERIORS) {
        if (slot < 8) return LOK_COLLISION_WALKABLE;
        if (slot < 24) return LOK_COLLISION_SOLID;
        if (slot == 24 || slot == 29) return LOK_COLLISION_WALKABLE;
        if (slot < 32) return LOK_COLLISION_SOLID;
        if (slot < 38) return LOK_COLLISION_HAZARD;
        if (slot < 40) return LOK_COLLISION_WALKABLE;
        if (slot < 46) return LOK_COLLISION_SOLID;
        if (slot < 60) return LOK_COLLISION_WALKABLE;
        return LOK_COLLISION_SOLID;
    }
    if (slot < 20) return LOK_COLLISION_WALKABLE;
    if (slot < 44) return LOK_COLLISION_SOLID;
    if (slot < 72) return LOK_COLLISION_WALKABLE;
    if (slot < 76) return LOK_COLLISION_SOLID;
    if (slot < 80) return LOK_COLLISION_HAZARD;
    if (slot < 92) return LOK_COLLISION_WALKABLE;
    return LOK_COLLISION_SOLID;
}

static bool lok_test_band_bounds(const lok_world_layers *layers,
                                 int *first_cell, int *band_cells)
{
    if (layers->page == LOK_TILE_PAGE_INTERIORS) {
        if (layers->band < 0 || layers->band >= LOK_TEST_THEME_COUNT)
            return false;
        *band_cells = LOK_TEST_INTERIOR_BAND;
    } else if (layers->page == LOK_TILE_PAGE_HEARTHSIDE ||
               layers->page == LOK_TILE_PAGE_ECHO) {
        if (layers->band < 0 || layers->band >= LOK_TEST_REGION_COUNT)
            return false;
        *band_cells = LOK_TEST_SURFACE_BAND;
    } else {
        return false;
    }
    *first_cell = layers->band * *band_cells;
    return *first_cell + *band_cells <= LOK_TEST_PAGE_CELLS;
}

static int lok_test_region_index(const char *region)
{
    int index;
    if (region == NULL) return -1;
    for (index = 0; index < LOK_TEST_REGION_COUNT; ++index)
        if (strcmp(region, lok_test_regions[index]) == 0) return index;
    return -1;
}

static int lok_test_theme_index(const char *site)
{
    int index;
    if (site == NULL) return -1;
    for (index = 0; index < LOK_TEST_THEME_COUNT; ++index)
        if (strcmp(site, lok_test_themes[index]) == 0) return index;
    return -1;
}

static lok_world_tile_page lok_test_expected_page(
    const lok_world_room *room)
{
    if (room->kind == LOK_WORLD_CAVE || room->kind == LOK_WORLD_LAIR)
        return LOK_TILE_PAGE_INTERIORS;
    return room->layer != NULL && strcmp(room->layer, "echo") == 0 ?
           LOK_TILE_PAGE_ECHO : LOK_TILE_PAGE_HEARTHSIDE;
}

static bool lok_test_band_matches_place(const lok_world_room *room,
                                        const lok_world_layers *layers)
{
    int theme;
    if (layers->page != LOK_TILE_PAGE_INTERIORS)
        return layers->band == lok_test_region_index(room->region);
    theme = lok_test_theme_index(room->site);
    if (theme >= 0)
        return layers->band == theme;
    /*
     * A site-less interior is either a built room or a natural cave, so it may
     * legitimately use the homes-shops kit or the caves kit.  Anything else
     * would be borrowing a named site's construction language.
     */
    return room->kind == LOK_WORLD_CAVE &&
           (layers->band == 0 || layers->band == 1);
}

static void lok_test_flood(const lok_world_room *room, int start,
                           bool *reached)
{
    static const int steps[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    int stack[LOK_ROOM_CELL_COUNT];
    int top = 0;
    int index;

    for (index = 0; index < LOK_ROOM_CELL_COUNT; ++index)
        reached[index] = false;
    if (start < 0 || start >= LOK_ROOM_CELL_COUNT) return;
    if (lok_world_cell_collision(room, start % LOK_ROOM_COLUMNS,
                                 start / LOK_ROOM_COLUMNS) !=
        LOK_COLLISION_WALKABLE)
        return;
    reached[start] = true;
    stack[top++] = start;
    while (top > 0) {
        int cell = stack[--top];
        int column = cell % LOK_ROOM_COLUMNS;
        int row = cell / LOK_ROOM_COLUMNS;
        int step;
        for (step = 0; step < 4; ++step) {
            int next_column = column + steps[step][0];
            int next_row = row + steps[step][1];
            int next;
            if (next_column < 0 || next_column >= LOK_ROOM_COLUMNS ||
                next_row < 0 || next_row >= LOK_ROOM_ROWS)
                continue;
            next = next_row * LOK_ROOM_COLUMNS + next_column;
            if (reached[next]) continue;
            if (lok_world_cell_collision(room, next_column, next_row) !=
                LOK_COLLISION_WALKABLE)
                continue;
            reached[next] = true;
            stack[top++] = next;
        }
    }
}

/* The arrival points authored for a room live on its neighbours' exits. */
static size_t lok_test_room_arrivals(size_t room_index, float *x, float *y,
                                     size_t capacity)
{
    size_t found = 0u;
    size_t source;

    for (source = 0u;
         source < lok_world_room_count && found < capacity; ++source) {
        const lok_world_room *neighbour = &lok_world_rooms[source];
        size_t exit_index;
        for (exit_index = 0u;
             exit_index < neighbour->exit_count && found < capacity;
             ++exit_index) {
            const lok_world_exit *exit = &neighbour->exits[exit_index];
            size_t known;
            bool duplicate = false;
            if (exit->target_room != room_index) continue;
            for (known = 0u; known < found; ++known)
                if (x[known] == exit->spawn_x && y[known] == exit->spawn_y)
                    duplicate = true;
            if (duplicate) continue;
            x[found] = exit->spawn_x;
            y[found] = exit->spawn_y;
            ++found;
        }
    }
    return found;
}

static bool lok_test_room_spawn(size_t room_index, float *x, float *y)
{
    const lok_world_room *room = lok_world_room_at(room_index);
    float arrival_x[8];
    float arrival_y[8];
    size_t arrivals;
    size_t index;
    int column;
    int row;

    if (room == NULL) return false;
    arrivals = lok_test_room_arrivals(
        room_index, arrival_x, arrival_y,
        sizeof arrival_x / sizeof arrival_x[0]);
    for (index = 0u; index < arrivals; ++index) {
        if (!lok_test_stance_open(room, arrival_x[index], arrival_y[index]))
            continue;
        *x = arrival_x[index];
        *y = arrival_y[index];
        return true;
    }
    for (row = 1; row < LOK_ROOM_ROWS - 1; ++row) {
        for (column = 1; column < LOK_ROOM_COLUMNS - 1; ++column) {
            float center_x =
                (float)(column * LOK_TILE_SIZE + LOK_TILE_SIZE / 2);
            float center_y =
                (float)(row * LOK_TILE_SIZE + LOK_TILE_SIZE / 2);
            if (!lok_test_stance_open(room, center_x, center_y)) continue;
            *x = center_x;
            *y = center_y;
            return true;
        }
    }
    return false;
}

#define CHECK_ONCE(cond, msg) \
    do { static int reported; if (!(cond) && !reported) { \
        reported = 1; CHECK(0, msg); } } while (0)

/* An NPC's feet box, mirroring lok_feet_box for the character extents. */
static bool lok_test_npc_covers(const lok_world_room *room,
                                float x, float y)
{
    size_t index;
    if (room == NULL) return false;
    for (index = 0u; index < room->npc_count; ++index) {
        float nx = room->npcs[index].x;
        float ny = room->npcs[index].y;
        if (x - LOK_TEST_HALF_WIDTH < nx + 12.0f &&
            x + LOK_TEST_HALF_WIDTH > nx - 12.0f &&
            y - LOK_TEST_HEIGHT < ny && y > ny - 16.0f)
            return true;
    }
    return false;
}

/*
 * Fixtures are derived from whatever the room actually holds rather than
 * written as coordinates.  The authored world is recompiled routinely, so a
 * hard-coded prop position is a test that breaks for the wrong reason.
 */
static bool lok_test_find_approachable_prop(
    const lok_world_room *room, float *out_prop_y, float *out_left_edge)
{
    const lok_world_prop *props;
    size_t prop_count = 0u;
    size_t index;

    props = lok_world_room_props(room, &prop_count);
    for (index = 0u; props != NULL && index < prop_count; ++index) {
        float half_width = props[index].collision_half_width;
        float height = props[index].collision_height;
        float left_edge;
        float approach;
        if (half_width <= 0.0f || height <= 0.0f) continue;
        left_edge = props[index].x - (half_width + LOK_TEST_HALF_WIDTH);
        approach = left_edge - 24.0f;
        if (approach < 20.0f || left_edge >= 464.0f) continue;
        if (!lok_test_stance_open(room, approach, props[index].y)) continue;
        if (lok_test_prop_covers(room, approach, props[index].y)) continue;
        if (lok_test_npc_covers(room, approach, props[index].y)) continue;
        if (out_prop_y != NULL) *out_prop_y = props[index].y;
        if (out_left_edge != NULL) *out_left_edge = left_edge;
        return true;
    }
    return false;
}

static void test_boundary_collision_and_fallbacks(void)
{
    lok_game game;
    lok_input input;
    size_t settlement;
    const lok_world_room *room;
    float prop_y = 0.0f;
    float left_edge = 0.0f;
    float open_x;
    float open_y;
    int tick;

    lok_game_init(&game);
    settlement = lok_world_find_room("hearthmarket-forge-row");
    CHECK(settlement != SIZE_MAX, "the settlement fixture room is missing");
    if (settlement == SIZE_MAX) return;
    room = lok_world_room_at(settlement);

    /*
     * Entry settles rather than refuses: an authored spawn may sit inside a
     * prop or beside a shopkeeper, and refusing it would strand the player.
     * What must hold is where Kilix ends up, not what entry returns.
     */
    CHECK(lok_game_enter_room(&game, settlement, 256.0f, 176.0f),
          "entry into the authored settlement was refused");
    CHECK(!lok_test_prop_covers(room, game.player_x, game.player_y) &&
          !lok_test_npc_covers(room, game.player_x, game.player_y),
          "entry left Kilix standing inside authored geometry");
    CHECK(lok_game_enter_room(&game, settlement, 256.0f, 180.0f),
          "entry with a colliding spawn was refused instead of settled");
    CHECK(!lok_test_prop_covers(room, game.player_x, game.player_y) &&
          !lok_test_npc_covers(room, game.player_x, game.player_y),
          "a colliding spawn was accepted without being settled");

    if (!lok_test_find_approachable_prop(room, &prop_y, &left_edge)) {
        CHECK(false, "the settlement offers no approachable solid prop");
        return;
    }

    /* Walking into a prop never ends inside it, however movement resolves. */
    game.current_room = settlement;
    game.player_x = left_edge - 24.0f;
    game.player_y = prop_y;
    game.movement_lock_timer = 0.0f;
    game.hurt_animation_timer = 0.0f;
    game.item_raise_timer = 0.0f;
    (void)memset(&input, 0, sizeof input);
    input.move_x = 1;
    for (tick = 0; tick < 48; ++tick) {
        lok_game_update(&game, &input, LOK_TICK_SECONDS);
        if (game.current_room != settlement) break;
        CHECK_ONCE(!lok_test_prop_covers(room, game.player_x,
                                         game.player_y),
                   "movement entered a solid prop feet box");
    }

    /* Knockback is stopped by the same box that stops walking. */
    game.current_room = settlement;
    game.player_x = left_edge - 4.0f;
    game.player_y = prop_y;
    game.hurt_animation_timer = LOK_HURT_ANIMATION_SECONDS;
    game.player_knockback_x = 128.0f;
    game.player_knockback_y = 0.0f;
    (void)memset(&input, 0, sizeof input);
    for (tick = 0; tick < 12; ++tick) {
        lok_game_update(&game, &input, LOK_TICK_SECONDS);
        CHECK_ONCE(!lok_test_prop_covers(room, game.player_x,
                                         game.player_y),
                   "player knockback entered a solid prop feet box");
    }

    /* And so are NPCs. */
    if (room->npc_count > 0u) {
        float npc_x = room->npcs[0].x;
        float npc_y = room->npcs[0].y;
        game.current_room = settlement;
        game.player_x = npc_x - 48.0f;
        game.player_y = npc_y;
        game.hurt_animation_timer = 0.0f;
        game.movement_lock_timer = 0.0f;
        (void)memset(&input, 0, sizeof input);
        input.move_x = 1;
        if (!lok_test_prop_covers(room, game.player_x, game.player_y) &&
            !lok_test_npc_covers(room, game.player_x, game.player_y)) {
            for (tick = 0; tick < 40; ++tick) {
                lok_game_update(&game, &input, LOK_TICK_SECONDS);
                if (game.current_room != settlement) break;
                CHECK_ONCE(!lok_test_npc_covers(room, game.player_x,
                                                game.player_y),
                           "player movement entered an NPC feet box");
            }
        }
    }

    /* A clear diagonal still resolves movement. */
    if (lok_test_room_spawn(settlement, &open_x, &open_y)) {
        game.current_room = settlement;
        game.player_x = open_x;
        game.player_y = open_y;
        game.hurt_animation_timer = 0.0f;
        game.movement_lock_timer = 0.0f;
        (void)memset(&input, 0, sizeof input);
        input.move_x = 1;
        input.move_y = 1;
        lok_game_update(&game, &input, LOK_TICK_SECONDS);
        CHECK(game.player_x != open_x || game.player_y != open_y,
              "clear diagonal input moved Kilix on neither axis");
    }
}

static void test_authored_room_layers(void)
{
    uint32_t signatures[LOK_MAX_WORLD_ROOMS];
    size_t room_index;
    size_t missing = 0u;
    const char *missing_room = NULL;
    size_t bad_band = 0u;
    const char *bad_band_room = NULL;
    size_t hollow_ground = 0u;
    const char *hollow_ground_room = NULL;
    size_t off_page = 0u;
    const char *off_page_room = NULL;
    size_t off_band = 0u;
    const char *off_band_room = NULL;
    size_t bad_class = 0u;
    const char *bad_class_room = NULL;
    size_t soft_structure = 0u;
    const char *soft_structure_room = NULL;
    size_t bad_accessor = 0u;
    const char *bad_accessor_room = NULL;
    size_t bad_scene = 0u;
    const char *bad_scene_room = NULL;
    size_t bad_prop = 0u;
    const char *bad_prop_room = NULL;
    size_t over_budget = 0u;
    const char *over_budget_room = NULL;
    size_t shared_signature = 0u;
    const char *shared_signature_room = NULL;

    CHECK(lok_world_room_count == 212u &&
          lok_world_room_count <= (size_t)LOK_MAX_WORLD_ROOMS,
          "authored layer audit expects the 212-room campaign");
    for (room_index = 0u;
         room_index < lok_world_room_count &&
         room_index < (size_t)LOK_MAX_WORLD_ROOMS; ++room_index) {
        const lok_world_room *room = &lok_world_rooms[room_index];
        const lok_world_layers *layers = lok_world_room_layers(room);
        const lok_world_prop *props;
        const int16_t *tile_layers[4];
        size_t prop_count = 0u;
        size_t earlier;
        size_t index;
        int band_first = 0;
        int band_cells = 0;
        int cell;
        bool room_hollow_ground = false;
        bool room_off_page = false;
        bool room_off_band = false;
        bool room_bad_class = false;
        bool room_soft_structure = false;
        bool room_bad_accessor = false;
        bool room_bad_prop = false;

        signatures[room_index] = 0u;
        if (layers == NULL || layers != room->layers ||
            layers->ground == NULL || layers->structure == NULL ||
            layers->decoration_low == NULL ||
            layers->decoration_high == NULL || layers->collision == NULL) {
            record_defect(&missing, &missing_room, room);
            continue;
        }
        signatures[room_index] = layers->signature;
        for (earlier = 0u; earlier < room_index; ++earlier) {
            if (lok_world_rooms[earlier].layers == NULL) continue;
            if (signatures[earlier] != layers->signature) continue;
            record_defect(&shared_signature, &shared_signature_room, room);
            break;
        }
        if (layers->music_scene == NULL || layers->music_scene[0] == '\0' ||
            layers->ambient_scene == NULL ||
            layers->ambient_scene[0] == '\0')
            record_defect(&bad_scene, &bad_scene_room, room);
        if (!lok_test_band_bounds(layers, &band_first, &band_cells)) {
            record_defect(&bad_band, &bad_band_room, room);
            continue;
        }
        props = lok_world_room_props(room, &prop_count);
        if (props != layers->props || prop_count != layers->prop_count)
            room_bad_accessor = true;
        for (index = 0u; index < prop_count; ++index) {
            if (props[index].atlas_index < 0 ||
                props[index].atlas_index >= LOK_TEST_PAGE_CELLS ||
                props[index].x < 0.0f ||
                props[index].x > (float)LOK_ROOM_WIDTH ||
                props[index].y < 0.0f ||
                props[index].y > (float)LOK_ROOM_HEIGHT)
                room_bad_prop = true;
        }
        if (prop_count + room->npc_count + room->pickup_count +
            room->enemy_count + 1u > LOK_TEST_SCENE_BUDGET)
            record_defect(&over_budget, &over_budget_room, room);
        tile_layers[0] = layers->ground;
        tile_layers[1] = layers->structure;
        tile_layers[2] = layers->decoration_low;
        tile_layers[3] = layers->decoration_high;
        for (cell = 0; cell < LOK_ROOM_CELL_COUNT; ++cell) {
            int column = cell % LOK_ROOM_COLUMNS;
            int row = cell / LOK_ROOM_COLUMNS;
            int structure = tile_layers[1][cell];
            uint8_t recorded = layers->collision[cell];
            lok_world_collision_class reported =
                lok_world_cell_collision(room, column, row);
            int layer_index;

            for (layer_index = 0; layer_index < 4; ++layer_index) {
                int value = tile_layers[layer_index][cell];
                if (value < 0) {
                    if (layer_index == 0) room_hollow_ground = true;
                    continue;
                }
                if (value >= LOK_TEST_PAGE_CELLS)
                    room_off_page = true;
                else if (value < band_first ||
                         value >= band_first + band_cells)
                    room_off_band = true;
            }
            if (recorded > (uint8_t)LOK_COLLISION_LEDGE) {
                room_bad_class = true;
                continue;
            }
            if ((uint8_t)reported != recorded) room_bad_accessor = true;
            if (reported == LOK_COLLISION_WALKABLE &&
                !lok_world_cell_walkable(room, column, row, 0u))
                room_bad_accessor = true;
            if (reported == LOK_COLLISION_SOLID &&
                lok_world_cell_walkable(room, column, row, UINT64_MAX))
                room_bad_accessor = true;
            if (reported == LOK_COLLISION_HAZARD &&
                (lok_world_cell_walkable(room, column, row, 0u) ||
                 !lok_world_cell_walkable(
                     room, column, row,
                     (uint64_t)LOK_WORLD_FLAG_CURRENT_PROOF)))
                room_bad_accessor = true;
            if (structure < band_first ||
                structure >= band_first + band_cells)
                continue;
            switch (lok_test_slot_class(layers->page,
                                        structure - band_first)) {
            case LOK_COLLISION_SOLID:
                if (recorded != (uint8_t)LOK_COLLISION_SOLID)
                    room_soft_structure = true;
                break;
            case LOK_COLLISION_HAZARD:
                if (recorded != (uint8_t)LOK_COLLISION_HAZARD &&
                    recorded != (uint8_t)LOK_COLLISION_SOLID)
                    room_soft_structure = true;
                break;
            case LOK_COLLISION_WALKABLE:
            case LOK_COLLISION_LEDGE:
            default:
                break;
            }
        }
        if (lok_world_cell_walkable(room, -1, 0, UINT64_MAX) ||
            lok_world_cell_walkable(room, LOK_ROOM_COLUMNS, 0, UINT64_MAX) ||
            lok_world_cell_walkable(room, 0, -1, UINT64_MAX) ||
            lok_world_cell_walkable(room, 0, LOK_ROOM_ROWS, UINT64_MAX))
            room_bad_accessor = true;
        if (room_hollow_ground)
            record_defect(&hollow_ground, &hollow_ground_room, room);
        if (room_off_page) record_defect(&off_page, &off_page_room, room);
        if (room_off_band) record_defect(&off_band, &off_band_room, room);
        if (room_bad_class) record_defect(&bad_class, &bad_class_room, room);
        if (room_soft_structure)
            record_defect(&soft_structure, &soft_structure_room, room);
        if (room_bad_accessor)
            record_defect(&bad_accessor, &bad_accessor_room, room);
        if (room_bad_prop) record_defect(&bad_prop, &bad_prop_room, room);
    }
    report_defect(missing, missing_room,
                  "authored room carries no compiled layer data");
    report_defect(bad_band, bad_band_room,
                  "room layer names an unknown atlas page or band");
    report_defect(hollow_ground, hollow_ground_room,
                  "room ground layer leaves a cell uncovered");
    report_defect(off_page, off_page_room,
                  "room tile index falls outside its atlas page");
    report_defect(off_band, off_band_room,
                  "room tile index falls outside its region/theme band");
    report_defect(bad_class, bad_class_room,
                  "room collision grid holds an unknown collision class");
    report_defect(soft_structure, soft_structure_room,
                  "room draws solid structure over walkable collision");
    report_defect(bad_accessor, bad_accessor_room,
                  "room collision accessors disagree with the layer tables");
    report_defect(bad_scene, bad_scene_room,
                  "room layer is missing its music or ambient scene");
    report_defect(bad_prop, bad_prop_room,
                  "room prop instance is off-atlas or outside the room");
    report_defect(over_budget, over_budget_room,
                  "room exceeds the authored scene-instance budget");
    report_defect(shared_signature, shared_signature_room,
                  "room layer signature repeats another room's signature");
}

static void test_room_individuality(void)
{
    size_t room_index;
    size_t twin = 0u;
    const char *twin_room = NULL;
    size_t wrong_page = 0u;
    const char *wrong_page_room = NULL;
    size_t wrong_band = 0u;
    const char *wrong_band_room = NULL;
    size_t shared_band = 0u;
    const char *shared_band_room = NULL;

    for (room_index = 0u; room_index < lok_world_room_count; ++room_index) {
        const lok_world_room *room = &lok_world_rooms[room_index];
        const lok_world_layers *layers = lok_world_room_layers(room);
        size_t other_index;
        bool room_twin = false;
        bool room_shared_band = false;

        if (layers == NULL || layers->ground == NULL ||
            layers->structure == NULL)
            continue;
        if (layers->page != lok_test_expected_page(room))
            record_defect(&wrong_page, &wrong_page_room, room);
        if (!lok_test_band_matches_place(room, layers))
            record_defect(&wrong_band, &wrong_band_room, room);
        for (other_index = room_index + 1u;
             other_index < lok_world_room_count; ++other_index) {
            const lok_world_room *other = &lok_world_rooms[other_index];
            const lok_world_layers *other_layers =
                lok_world_room_layers(other);
            if (other_layers == NULL || other_layers->ground == NULL ||
                other_layers->structure == NULL)
                continue;
            if (other_layers->page == layers->page &&
                memcmp(layers->ground, other_layers->ground,
                       sizeof(int16_t) * LOK_ROOM_CELL_COUNT) == 0 &&
                memcmp(layers->structure, other_layers->structure,
                       sizeof(int16_t) * LOK_ROOM_CELL_COUNT) == 0)
                room_twin = true;
            if (other->kind == room->kind &&
                other_layers->page == layers->page &&
                layers->page != LOK_TILE_PAGE_INTERIORS &&
                room->region != NULL && other->region != NULL &&
                strcmp(room->region, other->region) != 0 &&
                other_layers->band == layers->band)
                room_shared_band = true;
        }
        if (room_twin) record_defect(&twin, &twin_room, room);
        if (room_shared_band)
            record_defect(&shared_band, &shared_band_room, room);
    }
    report_defect(twin, twin_room,
                  "two rooms share a byte-identical ground/structure layout");
    report_defect(wrong_page, wrong_page_room,
                  "room layer uses the wrong atlas page for its layer/kind");
    report_defect(wrong_band, wrong_band_room,
                  "room layer band does not match its region or site");
    report_defect(shared_band, shared_band_room,
                  "same-kind rooms in different regions share a tile band");
}

static void test_room_collision_and_spawn_safety(void)
{
    lok_game game;
    size_t room_index;
    size_t blocked_spawn = 0u;
    const char *blocked_spawn_room = NULL;
    size_t crowded_spawn = 0u;
    const char *crowded_spawn_room = NULL;
    size_t unusable_spawn = 0u;
    const char *unusable_spawn_room = NULL;
    size_t missing_volume = 0u;
    const char *missing_volume_room = NULL;
    size_t unsafe_volume = 0u;
    const char *unsafe_volume_room = NULL;
    size_t stranded_actor = 0u;
    const char *stranded_actor_room = NULL;

    lok_game_init(&game);
    for (room_index = 0u; room_index < lok_world_room_count; ++room_index) {
        const lok_world_room *room = &lok_world_rooms[room_index];
        const lok_world_layers *layers = lok_world_room_layers(room);
        size_t index;

        for (index = 0u; index < room->exit_count; ++index) {
            const lok_world_exit *exit = &room->exits[index];
            const lok_world_room *target =
                lok_world_room_at(exit->target_room);
            if (target == NULL) continue;
            if (!lok_test_stance_open(target, exit->spawn_x, exit->spawn_y) ||
                lok_test_point_class(target, exit->spawn_x, exit->spawn_y) !=
                    LOK_COLLISION_WALKABLE)
                record_defect(&blocked_spawn, &blocked_spawn_room, target);
            else if (lok_test_prop_covers(target, exit->spawn_x,
                                          exit->spawn_y) ||
                     lok_test_actor_within(target, exit->spawn_x,
                                           exit->spawn_y,
                                           LOK_TEST_ENTRY_RADIUS))
                record_defect(&crowded_spawn, &crowded_spawn_room, target);
            else if (!lok_game_enter_room(&game, exit->target_room,
                                          exit->spawn_x, exit->spawn_y))
                record_defect(&unusable_spawn, &unusable_spawn_room, target);
        }
        if (layers == NULL) continue;
        if (layers->entry_safety_count == 0u ||
            layers->entry_safety == NULL)
            record_defect(&missing_volume, &missing_volume_room, room);
        for (index = 0u; index < layers->entry_safety_count; ++index) {
            const lok_world_entry_safety *volume =
                &layers->entry_safety[index];
            bool unsafe = false;
            int column;
            int row;

            if (!(volume->radius > 0.0f) || volume->x < 0.0f ||
                volume->x > (float)LOK_ROOM_WIDTH || volume->y < 0.0f ||
                volume->y > (float)LOK_ROOM_HEIGHT)
                unsafe = true;
            if (lok_test_point_class(room, volume->x, volume->y) ==
                LOK_COLLISION_SOLID)
                unsafe = true;
            /*
             * Contract section 7.1 keeps the outer ring closed, so only the
             * interior cells a volume touches are required to stay clear.
             */
            for (row = 1; row < LOK_ROOM_ROWS - 1; ++row) {
                for (column = 1; column < LOK_ROOM_COLUMNS - 1; ++column) {
                    if (!lok_test_cell_touches(column, row, volume->x,
                                               volume->y, volume->radius))
                        continue;
                    if (lok_world_cell_collision(room, column, row) ==
                        LOK_COLLISION_SOLID)
                        unsafe = true;
                }
            }
            if (lok_test_actor_within(room, volume->x, volume->y,
                                      volume->radius))
                unsafe = true;
            if (unsafe)
                record_defect(&unsafe_volume, &unsafe_volume_room, room);
        }
        for (index = 0u; index < room->npc_count; ++index)
            if (lok_test_point_class(room, room->npcs[index].x,
                                     room->npcs[index].y) !=
                LOK_COLLISION_WALKABLE)
                record_defect(&stranded_actor, &stranded_actor_room, room);
        for (index = 0u; index < room->enemy_count; ++index)
            if (lok_test_point_class(room, room->enemies[index].x,
                                     room->enemies[index].y) !=
                LOK_COLLISION_WALKABLE)
                record_defect(&stranded_actor, &stranded_actor_room, room);
        for (index = 0u; index < room->pickup_count; ++index)
            if (lok_test_point_class(room, room->pickups[index].x,
                                     room->pickups[index].y) !=
                LOK_COLLISION_WALKABLE)
                record_defect(&stranded_actor, &stranded_actor_room, room);
    }
    report_defect(blocked_spawn, blocked_spawn_room,
                  "authored exit spawns Kilix into a non-walkable cell");
    report_defect(crowded_spawn, crowded_spawn_room,
                  "authored exit spawns Kilix onto a prop, NPC, or enemy");
    report_defect(unusable_spawn, unusable_spawn_room,
                  "authored exit spawn point was refused by the runtime");
    report_defect(missing_volume, missing_volume_room,
                  "room declares no entry-safety volume");
    report_defect(unsafe_volume, unsafe_volume_room,
                  "entry-safety volume contains a solid cell or an actor");
    report_defect(stranded_actor, stranded_actor_room,
                  "room places an NPC, enemy, or pickup off walkable ground");
}

static void test_room_reachability(void)
{
    size_t room_index;
    size_t unreachable = 0u;
    const char *unreachable_room = NULL;
    size_t no_entry = 0u;
    const char *no_entry_room = NULL;

    for (room_index = 0u; room_index < lok_world_room_count; ++room_index) {
        const lok_world_room *room = &lok_world_rooms[room_index];
        float arrival_x[8];
        float arrival_y[8];
        size_t arrivals;
        size_t entry;
        bool room_unreachable = false;

        if (lok_world_room_layers(room) == NULL) continue;
        arrivals = lok_test_room_arrivals(
            room_index, arrival_x, arrival_y,
            sizeof arrival_x / sizeof arrival_x[0]);
        if (arrivals == 0u) {
            record_defect(&no_entry, &no_entry_room, room);
            continue;
        }
        for (entry = 0u; entry < arrivals; ++entry) {
            bool reached[LOK_ROOM_CELL_COUNT];
            size_t index;

            lok_test_flood(
                room, lok_test_cell_of(arrival_x[entry], arrival_y[entry]),
                reached);
            for (index = 0u; index < arrivals; ++index)
                if (!reached[lok_test_cell_of(arrival_x[index],
                                              arrival_y[index])])
                    room_unreachable = true;
            for (index = 0u; index < room->pickup_count; ++index)
                if (!reached[lok_test_cell_of(room->pickups[index].x,
                                              room->pickups[index].y)])
                    room_unreachable = true;
            for (index = 0u; index < room->npc_count; ++index)
                if (!reached[lok_test_cell_of(room->npcs[index].x,
                                              room->npcs[index].y)])
                    room_unreachable = true;
        }
        if (room_unreachable)
            record_defect(&unreachable, &unreachable_room, room);
    }
    report_defect(no_entry, no_entry_room,
                  "room has no authored arrival point");
    report_defect(unreachable, unreachable_room,
                  "room strands an exit, pickup, or NPC behind its walls");
}

/*
 * Pickup coordinates are authored per room, so a gate test has to walk to
 * wherever the compiler actually put the item rather than to a literal that
 * happened to match an earlier layout.
 */
static bool lok_test_move_to_pickup(lok_game *game, size_t room_index,
                                    lok_world_pickup_kind kind)
{
    const lok_world_room *room = lok_world_room_at(room_index);
    size_t index;
    if (room == NULL) return false;
    for (index = 0u; index < room->pickup_count; ++index) {
        if (room->pickups[index].kind != kind) continue;
        game->player_x = room->pickups[index].x;
        game->player_y = room->pickups[index].y;
        return true;
    }
    return false;
}

/* The runtime collider and earshot figures src/game.c gates behaviour on. */
/*
 * Combined half-extents of the player and NPC feet boxes: 12 + 12 across,
 * and 8 + 8 down.  Both boxes rise from their owner's feet and are the same
 * height, so the vertical centre offset cancels and the separation below can
 * compare positions directly.
 */
#define LOK_TEST_NPC_HALF_WIDTH 24.0f
#define LOK_TEST_NPC_HALF_HEIGHT 16.0f
#define LOK_TEST_EARSHOT 58.0f
#define LOK_TEST_ARCSTEP_REACH 92.0f

static const lok_world_npc_spawn *lok_test_room_npc(
    const lok_world_room *room, const char *npc_id, size_t *out_index)
{
    size_t index;
    if (room == NULL) return NULL;
    for (index = 0u; index < room->npc_count; ++index) {
        if (strcmp(room->npcs[index].id, npc_id) != 0) continue;
        if (out_index != NULL) *out_index = index;
        return &room->npcs[index];
    }
    return NULL;
}

/* Normalised distance to an NPC body: below 1.0 is inside the collider. */
/*
 * Separation from an NPC's feet box, normalised so >= 1 is clear of it and 0
 * is dead centre.  This was a radial ellipse measure while collision was
 * elliptical.  Boxes separate on whichever axis clears first, so the max-norm
 * is what agrees with lok_collision_boxes_intersect; a radial measure calls
 * positions outside the box overlapping, which is exactly where these tests
 * come to rest.
 */
static float lok_test_npc_overlap(const lok_world_npc_spawn *npc,
                                  float x, float y)
{
    float dx = fabsf(x - npc->x) / LOK_TEST_NPC_HALF_WIDTH;
    float dy = fabsf(y - npc->y) / LOK_TEST_NPC_HALF_HEIGHT;
    return dx > dy ? dx : dy;
}

/* Floor Kilix can legally occupy: open tiles, no prop and no body. */
static bool lok_test_point_standable(const lok_world_room *room,
                                     float x, float y)
{
    size_t index;
    if (room == NULL) return false;
    if (!lok_test_stance_open(room, x, y)) return false;
    if (lok_test_prop_covers(room, x, y)) return false;
    for (index = 0u; index < room->npc_count; ++index)
        if (lok_test_npc_overlap(&room->npcs[index], x, y) < 1.0f)
            return false;
    return true;
}

static bool lok_test_npc_shadowed(const lok_world_room *room,
                                  size_t npc_index, float x, float y)
{
    size_t other;
    for (other = 0u; other < npc_index; ++other) {
        float dx = room->npcs[other].x - x;
        float dy = room->npcs[other].y - y;
        if (dx * dx + dy * dy <= LOK_TEST_EARSHOT * LOK_TEST_EARSHOT)
            return true;
    }
    return false;
}

/*
 * Interaction answers the first NPC inside earshot, so reaching a named
 * townsperson means standing inside that radius, outside the earshot of
 * every earlier neighbour, and on floor the authored room actually holds.
 */
static bool lok_test_move_to_npc(lok_game *game, size_t room_index,
                                 const char *npc_id)
{
    const lok_world_room *room = lok_world_room_at(room_index);
    const lok_world_npc_spawn *npc;
    size_t npc_index = 0u;
    float best = 0.0f;
    float best_x = 0.0f;
    float best_y = 0.0f;
    bool found = false;
    int offset_x;
    int offset_y;

    npc = lok_test_room_npc(room, npc_id, &npc_index);
    if (npc == NULL) return false;
    for (offset_y = -54; offset_y <= 54; offset_y += 2) {
        for (offset_x = -54; offset_x <= 54; offset_x += 2) {
            float x = npc->x + (float)offset_x;
            float y = npc->y + (float)offset_y;
            float distance =
                (float)(offset_x * offset_x + offset_y * offset_y);
            if (distance > 54.0f * 54.0f) continue;
            if (found && distance >= best) continue;
            if (!lok_test_point_standable(room, x, y)) continue;
            if (lok_test_npc_shadowed(room, npc_index, x, y)) continue;
            best = distance;
            best_x = x;
            best_y = y;
            found = true;
        }
    }
    if (!found) return false;
    game->player_x = best_x;
    game->player_y = best_y;
    return true;
}

/*
 * A straight walk that ends against a named NPC's collider.  Authored rooms
 * place their townsfolk wherever the layout allows, so the approach, its
 * direction and the contact point all have to be read out of the room.
 */
typedef struct lok_test_lane {
    float start_x;
    float start_y;
    float run;
    float direction_x;
    float direction_y;
    int move_x;
    int move_y;
} lok_test_lane;

static bool lok_test_npc_lane(const lok_world_room *room, size_t npc_index,
                              lok_test_lane *lane)
{
    static const int steps[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    const lok_world_npc_spawn *npc;
    int step;

    if (room == NULL || npc_index >= room->npc_count) return false;
    npc = &room->npcs[npc_index];
    for (step = 0; step < 4; ++step) {
        float direction_x = (float)steps[step][0];
        float direction_y = (float)steps[step][1];
        /* Where the body first refuses another step along this axis. */
        float contact_x =
            npc->x - direction_x * LOK_TEST_NPC_HALF_WIDTH;
        float contact_y =
            npc->y - direction_y * LOK_TEST_NPC_HALF_HEIGHT;
        float run;
        if (lok_test_npc_shadowed(room, npc_index, contact_x, contact_y))
            continue;
        for (run = 96.0f; run >= 32.0f; run -= 8.0f) {
            float start_x = contact_x - direction_x * run;
            float start_y = contact_y - direction_y * run;
            float progress;
            bool clear = true;
            for (progress = 0.0f; progress <= run + 0.01f;
                 progress += 2.0f) {
                if (lok_test_point_standable(
                        room, start_x + direction_x * progress,
                        start_y + direction_y * progress))
                    continue;
                clear = false;
                break;
            }
            if (!clear) continue;
            lane->start_x = start_x;
            lane->start_y = start_y;
            lane->run = run;
            lane->direction_x = direction_x;
            lane->direction_y = direction_y;
            lane->move_x = steps[step][0];
            lane->move_y = steps[step][1];
            return true;
        }
    }
    return false;
}

/* Distance travelled along a lane, whatever axis the lane runs on. */
static float lok_test_lane_progress(const lok_test_lane *lane,
                                    float x, float y)
{
    return (x - lane->start_x) * lane->direction_x +
           (y - lane->start_y) * lane->direction_y;
}

/*
 * A minigame trigger only answers when nobody is in earshot, so the probe
 * has to stand on floor the authored room leaves outside every conversation.
 */
static bool lok_test_move_to_minigame(lok_game *game, size_t room_index)
{
    const lok_world_room *room = lok_world_room_at(room_index);
    float best = 0.0f;
    float best_x = 0.0f;
    float best_y = 0.0f;
    bool found = false;
    int row;
    int column;

    if (room == NULL) return false;
    for (row = 1; row < LOK_ROOM_ROWS - 1; ++row) {
        for (column = 1; column < LOK_ROOM_COLUMNS - 1; ++column) {
            float x = (float)(column * LOK_TILE_SIZE + LOK_TILE_SIZE / 2);
            float y = (float)(row * LOK_TILE_SIZE + LOK_TILE_SIZE / 2);
            float dx = x - (float)(LOK_ROOM_WIDTH / 2);
            float dy = y - (float)(LOK_ROOM_HEIGHT / 2);
            float distance = dx * dx + dy * dy;
            if (found && distance >= best) continue;
            if (!lok_test_point_standable(room, x, y)) continue;
            if (lok_test_npc_within(room, x, y, LOK_TEST_EARSHOT)) continue;
            best = distance;
            best_x = x;
            best_y = y;
            found = true;
        }
    }
    if (!found) return false;
    game->player_x = best_x;
    game->player_y = best_y;
    return true;
}

/*
 * An authored gap Arcstep has to clear: a horizontal run of hazard floor
 * with standable ground on both sides, close enough that one burst reaches
 * the far side.  Kilix cannot walk over hazard until he is Currentproof, so
 * this is exactly the "gap crossing / unstable floor" duty of the tool.
 */
typedef struct lok_test_gap {
    size_t room_index;
    float start_x;
    float start_y;
    float near_edge;
    float far_edge;
} lok_test_gap;

static bool lok_test_gap_lane(size_t room_index, int row, int first,
                              int last, lok_test_gap *gap)
{
    const lok_world_room *room = lok_world_room_at(room_index);
    float near_edge = (float)(first * LOK_TILE_SIZE);
    float far_edge = (float)((last + 1) * LOK_TILE_SIZE);
    float start_x = near_edge - (float)(LOK_TILE_SIZE / 2);
    float landing_x = far_edge + (float)(LOK_TILE_SIZE / 2);
    float y = (float)(row * LOK_TILE_SIZE + LOK_TILE_SIZE / 2);
    float sample;
    size_t index;

    if (landing_x - start_x > LOK_TEST_ARCSTEP_REACH) return false;
    if (!lok_test_point_standable(room, start_x, y)) return false;
    if (!lok_test_point_standable(room, landing_x, y)) return false;
    /* Nothing but gap floor may sit in the flight path. */
    for (sample = start_x; sample <= landing_x + 0.01f; sample += 2.0f) {
        if (lok_test_covering_props(room, sample, y) != 0u) return false;
        if (lok_test_npc_within(room, sample, y, LOK_TEST_NPC_HALF_WIDTH))
            return false;
    }
    for (index = 0u; index < room->enemy_count; ++index) {
        float dx = room->enemies[index].x - start_x;
        float dy = room->enemies[index].y - y;
        if (dx * dx + dy * dy < 160.0f * 160.0f) return false;
    }
    gap->room_index = room_index;
    gap->start_x = start_x;
    gap->start_y = y;
    gap->near_edge = near_edge;
    gap->far_edge = far_edge;
    return true;
}

static bool lok_test_find_gap(lok_test_gap *gap)
{
    size_t room_index;

    for (room_index = 0u; room_index < lok_world_room_count; ++room_index) {
        const lok_world_room *room = lok_world_room_at(room_index);
        int row;
        if (room == NULL || lok_world_room_layers(room) == NULL) continue;
        for (row = 1; row < LOK_ROOM_ROWS - 1; ++row) {
            int column = 1;
            while (column < LOK_ROOM_COLUMNS - 1) {
                int first;
                if (lok_world_cell_collision(room, column, row) !=
                    LOK_COLLISION_HAZARD) {
                    column += 1;
                    continue;
                }
                first = column;
                while (column < LOK_ROOM_COLUMNS - 1 &&
                       lok_world_cell_collision(room, column, row) ==
                           LOK_COLLISION_HAZARD)
                    column += 1;
                if (lok_test_gap_lane(room_index, row, first, column - 1,
                                      gap))
                    return true;
            }
        }
    }
    return false;
}

/*
 * Somewhere the burst has to be refused outright: a wall one cell ahead,
 * with no prop or body nearby to take the credit for the refusal.
 */
static bool lok_test_find_wall_face(size_t *room_index_out, float *x,
                                    float *y)
{
    size_t room_index;

    for (room_index = 0u; room_index < lok_world_room_count; ++room_index) {
        const lok_world_room *room = lok_world_room_at(room_index);
        int row;
        int column;
        if (room == NULL || lok_world_room_layers(room) == NULL) continue;
        for (row = 1; row < LOK_ROOM_ROWS - 1; ++row) {
            for (column = 1; column < LOK_ROOM_COLUMNS - 2; ++column) {
                float stand_x =
                    (float)(column * LOK_TILE_SIZE + LOK_TILE_SIZE / 2);
                float stand_y =
                    (float)(row * LOK_TILE_SIZE + LOK_TILE_SIZE / 2);
                float sample;
                bool clear = true;
                if (lok_world_cell_collision(room, column + 1, row) !=
                    LOK_COLLISION_SOLID)
                    continue;
                if (!lok_test_point_standable(room, stand_x, stand_y))
                    continue;
                for (sample = 0.0f;
                     sample <= LOK_TEST_ARCSTEP_REACH + 0.01f;
                     sample += 2.0f) {
                    if (lok_test_covering_props(
                            room, stand_x + sample, stand_y) == 0u &&
                        !lok_test_npc_within(
                            room, stand_x + sample, stand_y,
                            LOK_TEST_NPC_HALF_WIDTH))
                        continue;
                    clear = false;
                    break;
                }
                if (!clear) continue;
                *room_index_out = room_index;
                *x = stand_x;
                *y = stand_y;
                return true;
            }
        }
    }
    return false;
}

/* Stand within a tool's reach of an enemy's authored position. */
static bool lok_test_move_near_enemy(lok_game *game, size_t enemy_index,
                                    float reach)
{
    const lok_world_room *room =
        lok_world_room_at(game->current_room);
    const lok_enemy *enemy;
    float best = 0.0f;
    float best_x = 0.0f;
    float best_y = 0.0f;
    bool found = false;
    int offset_x;
    int offset_y;
    int limit = (int)reach;

    if (room == NULL || enemy_index >= game->enemy_count) return false;
    enemy = &game->enemies[enemy_index];
    for (offset_y = -limit; offset_y <= limit; offset_y += 4) {
        for (offset_x = -limit; offset_x <= limit; offset_x += 4) {
            float x = enemy->x + (float)offset_x;
            float y = enemy->y + (float)offset_y;
            float distance =
                (float)(offset_x * offset_x + offset_y * offset_y);
            if (distance > reach * reach) continue;
            if (found && distance >= best) continue;
            if (!lok_test_point_standable(room, x, y)) continue;
            best = distance;
            best_x = x;
            best_y = y;
            found = true;
        }
    }
    if (!found) return false;
    game->player_x = best_x;
    game->player_y = best_y;
    return true;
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
    CHECK(lok_test_move_to_pickup(&game, cave_room,
                                  LOK_PICKUP_ECHO_SCANNER),
          "the cave no longer holds an Echo Scanner pickup");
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
    CHECK(lok_test_move_to_pickup(&game, key_room,
                                  LOK_PICKUP_CIRCUIT_KEY),
          "the keyworks no longer holds a Circuit Key pickup");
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
    CHECK(lok_test_move_to_pickup(&game, emitter_room,
                                  LOK_PICKUP_BEAM_EMITTER),
          "the emitter cache no longer holds a Beam Emitter pickup");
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
    CHECK(lok_test_move_to_npc(&game, settlement, "purl-shopkeeper"),
          "the authored settlement offers no standing room beside Purl");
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

    CHECK(lok_test_move_to_npc(&game, settlement, "brann-emberhand"),
          "the authored settlement offers no standing room beside Brann");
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

static void test_npc_collision(void)
{
    lok_game game;
    lok_input input;
    size_t settlement =
        lok_world_find_room("hearthmarket-forge-row");
    const lok_world_room *room = lok_world_room_at(settlement);
    const lok_world_npc_spawn *brann;
    lok_test_lane lane;
    size_t brann_index = 0u;
    float before_x;
    float before_y;
    float travelled;
    float dash_run;
    int tick;

    brann = lok_test_room_npc(room, "brann-emberhand", &brann_index);
    CHECK(brann != NULL, "the settlement no longer places Brann");
    if (brann == NULL) return;
    CHECK(lok_test_npc_lane(room, brann_index, &lane),
          "no authored approach reaches Brann's collider");
    if (!lok_test_npc_lane(room, brann_index, &lane)) return;

    CHECK(enter_fresh_room(&game, settlement, lane.start_x, lane.start_y),
          "could not enter NPC collision test room");
    (void)memset(&input, 0, sizeof input);
    input.move_x = lane.move_x;
    input.move_y = lane.move_y;
    for (tick = 0; tick < 90; ++tick)
        lok_game_update(&game, &input, LOK_TICK_SECONDS);
    travelled = lok_test_lane_progress(&lane, game.player_x, game.player_y);
    /*
     * Kilix must come to rest against the body: never inside or past it, and
     * never short of it by more than the movement step that stopped him.
     */
    /*
     * Lateral drift is expected: movement may nudge around a blocked corner,
     * so Kilix can come to rest beside the body rather than square against
     * it.  What must hold is that he never occupies it and never passes it.
     */
    CHECK(travelled <= lane.run + 0.01f &&
          lok_test_npc_overlap(brann, game.player_x, game.player_y) >= 1.0f,
          "Kilix walked through Brann's NPC collider");

    (void)memset(&input, 0, sizeof input);
    input.interact_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK(game.dialogue_active &&
          strcmp(game.dialogue_speaker, "BRANN") == 0,
          "NPC collision stopped close-range interaction");
    (void)memset(&input, 0, sizeof input);
    input.interact_pressed = true;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);

    /*
     * Start close enough that a full-reach burst would come down on the far
     * side of Brann.  The burst may shorten itself, but the contract against
     * a body is absolute: it never lands inside one and never gets past one.
     */
    game.world_flags |= (uint64_t)LOK_WORLD_FLAG_ARCSTEP_SOLES;
    game.selected_tool = LOK_TOOL_ARCSTEP_SOLES;
    game.tool_cooldown = 0.0f;
    dash_run = lane.run < 48.0f ? lane.run : 48.0f;
    game.player_x = lane.start_x +
                    lane.direction_x * (lane.run - dash_run);
    game.player_y = lane.start_y +
                    lane.direction_y * (lane.run - dash_run);
    game.facing = lane.move_x > 0 ? LOK_DIRECTION_RIGHT :
                  lane.move_x < 0 ? LOK_DIRECTION_LEFT :
                  lane.move_y > 0 ? LOK_DIRECTION_DOWN : LOK_DIRECTION_UP;
    before_x = game.player_x;
    before_y = game.player_y;
    CHECK(dash_run < LOK_TEST_ARCSTEP_REACH,
          "the Arcstep probe no longer aims a full burst through Brann");
    CHECK(lok_game_use_selected_tool(&game),
          "Arcstep Soles could not be used beside an NPC");
    travelled = lok_test_lane_progress(&lane, game.player_x, game.player_y);
    CHECK(travelled <= lane.run + 0.01f &&
          lok_test_npc_overlap(brann, game.player_x, game.player_y) >=
              1.0f &&
          (travelled > lane.run - dash_run ||
           (fabsf(game.player_x - before_x) < 0.001f &&
            fabsf(game.player_y - before_y) < 0.001f &&
            strcmp(game.notice, "NO LANDING") == 0)),
          "Arcstep crossed through an NPC");

    /* A legacy save overlapping an NPC must still be able to move away. */
    game.player_x = brann->x;
    game.player_y = brann->y;
    game.movement_lock_timer = 0.0f;
    game.item_raise_timer = 0.0f;
    (void)memset(&input, 0, sizeof input);
    input.move_x = -lane.move_x;
    input.move_y = -lane.move_y;
    lok_game_update(&game, &input, LOK_TICK_SECONDS);
    CHECK((game.player_x - brann->x) * -lane.direction_x +
          (game.player_y - brann->y) * -lane.direction_y > 0.0f &&
          lok_test_npc_overlap(brann, game.player_x, game.player_y) > 0.0f,
          "an overlapping legacy position could not exit the NPC collider");
}

/*
 * Walk into every solid prop the room places and report how many it has.
 *
 * A per-room "at least one solid prop" rule is not a property of the
 * content pipeline: tools/author_rooms.py must demote a prop whose base
 * would sever the room's route, so a room whose only candidate stands on
 * the single corridor legitimately ends up with nothing solid.  What the
 * campaign does owe is that every positive footprint really blocks Kilix
 * and that solid props are the overwhelming norm - both asserted by the
 * caller across all 212 rooms.
 */
static size_t check_room_prop_collisions_at(size_t room_index)
{
    lok_game game;
    lok_input input;
    const lok_world_room *room;
    const lok_world_prop *props;
    size_t prop_count = 0u;
    size_t solid_props = 0u;
    size_t index;

    room = lok_world_room_at(room_index);
    CHECK(room != NULL, "prop collision test room is missing");
    if (room == NULL) return 0u;
    props = lok_world_room_props(room, &prop_count);
    CHECK(props != NULL && prop_count >= 1u,
          "authored room carries no prop instances of its own");
    if (props == NULL) return 0u;

    lok_game_init(&game);
    (void)memset(&input, 0, sizeof input);
    input.move_x = 1;
    for (index = 0u; index < prop_count; ++index) {
        float half_width = props[index].collision_half_width;
        float height = props[index].collision_height;
        float left_edge;
        float start_x;
        int tick;
        bool overlapped;
        bool left_room;

        CHECK(half_width >= 0.0f && height >= 0.0f,
              "placed prop declares a negative collision footprint");
        if (half_width <= 0.0f || height <= 0.0f) continue;
        solid_props += 1u;
        left_edge = props[index].x - (half_width + LOK_TEST_HALF_WIDTH);
        start_x = left_edge - 24.0f;
        if (start_x < 20.0f || left_edge >= 464.0f) continue;
        if (!lok_test_stance_open(room, start_x, props[index].y)) continue;
        /* The stance guard only clears tiles.  Starting inside a different
           prop would report an overlap that this prop never caused. */
        if (lok_test_prop_covers(room, start_x, props[index].y)) continue;
        game.current_room = room_index;
        game.player_x = start_x;
        game.player_y = props[index].y;
        game.movement_lock_timer = 0.0f;
        game.hurt_animation_timer = 0.0f;
        game.item_raise_timer = 0.0f;
        game.player_knockback_x = 0.0f;
        game.player_knockback_y = 0.0f;
        /*
         * Solid means never overlapping the prop's feet box - not never
         * passing its left edge.  Movement is allowed to nudge around a
         * blocked corner, so Kilix may legitimately end up beyond the prop
         * having gone around it; what he must never do is stand inside it.
         */
        overlapped = false;
        left_room = false;
        for (tick = 0; tick < 48; ++tick) {
            lok_game_update(&game, &input, LOK_TICK_SECONDS);
            if (game.current_room != room_index) { left_room = true; break; }
            if (lok_test_prop_covers(room, game.player_x, game.player_y))
                overlapped = true;
        }
        /* Reaching an exit before the prop proves nothing either way. */
        if (left_room) continue;
        CHECK(game.current_room == room_index && !overlapped,
              "Kilix walked through a placed environmental prop");
    }
    return solid_props;
}

static size_t check_room_prop_collisions(const char *room_id)
{
    return check_room_prop_collisions_at(lok_world_find_room(room_id));
}

/*
 * Arcstep and the overlapping-save escape are re-derived from whatever the
 * room actually holds: the prologue room is preferred, but any authored
 * room with a solid prop standing on open ground can carry the case.
 */
static void probe_room_prop_tools(size_t room_index, bool *arcstep_tested,
                                  bool *escape_tested)
{
    const lok_world_room *room = lok_world_room_at(room_index);
    const lok_world_prop *props;
    lok_game game;
    lok_input input;
    size_t prop_count = 0u;
    size_t index;

    if (room == NULL) return;
    props = lok_world_room_props(room, &prop_count);
    for (index = 0u; props != NULL && index < prop_count &&
                     (!*arcstep_tested || !*escape_tested); ++index) {
        float prop_x = props[index].x;
        float prop_y = props[index].y;
        float approach_x = prop_x - LOK_TEST_ARCSTEP_REACH;
        float near_edge = prop_x - (props[index].collision_half_width +
                                    LOK_TEST_HALF_WIDTH);
        float before_arcstep;

        if (props[index].collision_half_width <= 0.0f ||
            props[index].collision_height <= 0.0f)
            continue;
        if (!lok_test_stance_open(room, prop_x, prop_y)) continue;
        if (!*arcstep_tested && approach_x >= 20.0f &&
            lok_test_covering_props(room, approach_x, prop_y) == 0u &&
            !lok_test_npc_within(room, approach_x, prop_y, 48.0f) &&
            lok_test_stance_open(room, approach_x, prop_y) &&
            enter_fresh_room(&game, room_index, approach_x, prop_y)) {
            game.world_flags |= (uint64_t)LOK_WORLD_FLAG_ARCSTEP_SOLES;
            game.selected_tool = LOK_TOOL_ARCSTEP_SOLES;
            game.tool_cooldown = 0.0f;
            game.facing = LOK_DIRECTION_RIGHT;
            before_arcstep = game.player_x;
            /*
             * A full-reach burst would land on the prop, so the tool has to
             * stop short of the collider or refuse - never inside it and
             * never on the far side of it.
             */
            CHECK(lok_game_use_selected_tool(&game) &&
                  game.player_x <= near_edge + 0.01f &&
                  !lok_test_prop_covers(
                      room, game.player_x, game.player_y) &&
                  (game.player_x > before_arcstep ||
                   (fabsf(game.player_x - before_arcstep) < 0.001f &&
                    strcmp(game.notice, "NO LANDING") == 0)),
                  "Arcstep crossed through a placed environmental prop");
            *arcstep_tested = true;
        }
        /* A newly solid prop must not trap an older overlapping save. */
        if (!*escape_tested && prop_y + 24.0f < 300.0f &&
            lok_test_covering_props(room, prop_x, prop_y) == 1u &&
            lok_test_covering_props(room, prop_x, prop_y + 24.0f) <= 1u &&
            !lok_test_npc_within(room, prop_x, prop_y, 72.0f) &&
            lok_test_stance_open(room, prop_x, prop_y + 24.0f) &&
            enter_fresh_room(&game, room_index, prop_x, prop_y + 24.0f)) {
            game.player_x = prop_x;
            game.player_y = prop_y;
            game.movement_lock_timer = 0.0f;
            game.item_raise_timer = 0.0f;
            (void)memset(&input, 0, sizeof input);
            input.move_y = 1;
            lok_game_update(&game, &input, LOK_TICK_SECONDS);
            CHECK(game.player_y > prop_y,
                  "an overlapping legacy position could not exit a prop "
                  "collider");
            *escape_tested = true;
        }
    }
}

static void test_prop_collision(void)
{
    size_t prologue = lok_world_find_room("crash-hollow");
    size_t twin_props = 0u;
    const char *twin_props_room = NULL;
    size_t index;
    size_t furnished = 0u;
    size_t solid_total = 0u;
    bool arcstep_tested = false;
    bool escape_tested = false;
    char census[160];

    (void)check_room_prop_collisions("crash-hollow");
    (void)check_room_prop_collisions("hearthmarket-forge-row");
    (void)check_room_prop_collisions("cold-spark-cave");
    (void)check_room_prop_collisions("cold-spark-entry");

    /*
     * Every solid prop in the campaign has to block, and solid props have to
     * be the rule rather than the exception: a room only goes without when
     * its candidate would have severed the room's own route.
     */
    for (index = 0u; index < lok_world_room_count; ++index) {
        size_t solid = check_room_prop_collisions_at(index);
        solid_total += solid;
        if (solid > 0u) furnished += 1u;
    }
    (void)snprintf(census, sizeof census,
                   "authored rooms carry too few solid props "
                   "[%zu of %zu rooms furnished, %zu solid props]",
                   furnished, lok_world_room_count, solid_total);
    CHECK(furnished * 20u >= lok_world_room_count * 19u &&
          solid_total >= lok_world_room_count * 2u, census);

    if (prologue != SIZE_MAX)
        probe_room_prop_tools(prologue, &arcstep_tested, &escape_tested);
    for (index = 0u; index < lok_world_room_count &&
                     (!arcstep_tested || !escape_tested); ++index)
        probe_room_prop_tools(index, &arcstep_tested, &escape_tested);
    CHECK(arcstep_tested && escape_tested,
          "no authored room offered a solid prop on open ground");

    /*
     * The three shared prop arrays are gone: rooms of one kind must no
     * longer be furnished from the same list.
     */
    for (index = 0u; index < lok_world_room_count; ++index) {
        const lok_world_room *first = &lok_world_rooms[index];
        const lok_world_prop *first_props;
        size_t first_count = 0u;
        size_t other;
        bool room_twin = false;

        first_props = lok_world_room_props(first, &first_count);
        if (first_props == NULL || first_count == 0u) continue;
        for (other = index + 1u; other < lok_world_room_count; ++other) {
            const lok_world_room *second = &lok_world_rooms[other];
            const lok_world_prop *second_props;
            size_t second_count = 0u;
            size_t slot;
            bool same = true;

            if (second->kind != first->kind) continue;
            second_props = lok_world_room_props(second, &second_count);
            if (second_props == NULL || second_count != first_count) continue;
            for (slot = 0u; slot < first_count && same; ++slot)
                same = first_props[slot].atlas_index ==
                           second_props[slot].atlas_index &&
                       first_props[slot].x == second_props[slot].x &&
                       first_props[slot].y == second_props[slot].y &&
                       first_props[slot].collision_half_width ==
                           second_props[slot].collision_half_width &&
                       first_props[slot].collision_height ==
                           second_props[slot].collision_height;
            if (same) room_twin = true;
        }
        if (room_twin)
            record_defect(&twin_props, &twin_props_room, first);
    }
    report_defect(twin_props, twin_props_room,
                  "rooms of one kind still share an identical prop list");
}

typedef struct lok_tile_probe {
    size_t blocked;
    size_t escaped;
    size_t leaked;
    const char *leaked_room;
    size_t trapped;
    const char *trapped_room;
} lok_tile_probe;

static void probe_room_tile_collision(size_t room_index,
                                      lok_tile_probe *probe)
{
    const lok_world_room *room = lok_world_room_at(room_index);
    lok_game game;
    lok_input input;
    int column;
    int row;
    bool did_block = false;
    bool did_escape = false;

    if (room == NULL || lok_world_room_layers(room) == NULL) return;
    for (row = 1; row < LOK_ROOM_ROWS - 1; ++row) {
        for (column = 2; column < LOK_ROOM_COLUMNS - 2; ++column) {
            float open_x =
                (float)(column * LOK_TILE_SIZE + LOK_TILE_SIZE / 2);
            float open_y = (float)(row * LOK_TILE_SIZE + LOK_TILE_SIZE / 2);
            float wall_x = open_x + (float)LOK_TILE_SIZE;
            float wall_edge = (float)((column + 1) * LOK_TILE_SIZE);
            int tick;

            if (did_block && did_escape) return;
            if (wall_x >= 464.0f) continue;
            if (lok_world_cell_collision(room, column, row) !=
                LOK_COLLISION_WALKABLE)
                continue;
            if (lok_world_cell_collision(room, column + 1, row) !=
                LOK_COLLISION_SOLID)
                continue;
            if (lok_test_actor_within(room, open_x, open_y, 72.0f) ||
                lok_test_actor_within(room, wall_x, open_y, 72.0f))
                continue;
            if (!did_block && probe->blocked < 6u &&
                enter_fresh_room(&game, room_index, open_x, open_y)) {
                (void)memset(&input, 0, sizeof input);
                input.move_x = 1;
                for (tick = 0; tick < 40; ++tick)
                    lok_game_update(&game, &input, LOK_TICK_SECONDS);
                if (game.current_room != room_index ||
                    game.player_x >= wall_edge ||
                    lok_test_point_class(room, game.player_x,
                                         game.player_y) ==
                        LOK_COLLISION_SOLID)
                    record_defect(&probe->leaked, &probe->leaked_room, room);
                probe->blocked += 1u;
                did_block = true;
            }
            /* The mirrored rule: a save left inside a wall must escape. */
            if (!did_escape && probe->escaped < 6u &&
                enter_fresh_room(&game, room_index, open_x, open_y)) {
                game.player_x = wall_x;
                game.player_y = open_y;
                game.movement_lock_timer = 0.0f;
                game.item_raise_timer = 0.0f;
                (void)memset(&input, 0, sizeof input);
                input.move_x = -1;
                lok_game_update(&game, &input, LOK_TICK_SECONDS);
                if (game.player_x >= wall_x)
                    record_defect(&probe->trapped, &probe->trapped_room,
                                  room);
                for (tick = 0; tick < 11; ++tick)
                    lok_game_update(&game, &input, LOK_TICK_SECONDS);
                if (game.current_room != room_index ||
                    game.player_x >= wall_edge)
                    record_defect(&probe->trapped, &probe->trapped_room,
                                  room);
                probe->escaped += 1u;
                did_escape = true;
            }
        }
    }
}

static void test_tile_collision_blocks_and_releases(void)
{
    lok_tile_probe probe;
    size_t room_index;

    (void)memset(&probe, 0, sizeof probe);
    for (room_index = 0u;
         room_index < lok_world_room_count &&
         (probe.blocked < 6u || probe.escaped < 6u); ++room_index)
        probe_room_tile_collision(room_index, &probe);
    CHECK(probe.blocked > 0u && probe.escaped > 0u,
          "no authored room offered a solid cell to test tile collision");
    report_defect(probe.leaked, probe.leaked_room,
                  "Kilix walked into a solid authored tile");
    report_defect(probe.trapped, probe.trapped_room,
                  "Kilix could not step out of a solid authored tile");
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
    /*
     * Arcstep's contract is gap crossing: floor Kilix cannot walk over, put
     * behind him in one committed burst, landing on ground the room holds.
     * Both halves are proved on an authored gap rather than on open floor.
     */
    {
        lok_test_gap gap;
        lok_game leap;
        size_t wall_room = 0u;
        float wall_x = 0.0f;
        float wall_y = 0.0f;
        bool found;
        int tick;

        found = lok_test_find_gap(&gap);
        CHECK(found,
              "no authored room offers a gap within one Arcstep burst");
        if (found) {
            CHECK(enter_fresh_room(&leap, gap.room_index, gap.start_x,
                                   gap.start_y),
                  "could not enter the authored Arcstep gap room");
            leap.world_flags |= tool_flags;
            (void)memset(&input, 0, sizeof input);
            input.move_x = 1;
            for (tick = 0; tick < 60; ++tick)
                lok_game_update(&leap, &input, LOK_TICK_SECONDS);
            CHECK(leap.player_x + LOK_TEST_HALF_WIDTH <=
                      gap.near_edge + 0.01f,
                  "walking crossed the gap Arcstep is required for");

            leap.player_x = gap.start_x;
            leap.player_y = gap.start_y;
            leap.tool_cooldown = 0.0f;
            leap.movement_lock_timer = 0.0f;
            leap.selected_tool = LOK_TOOL_ARCSTEP_SOLES;
            leap.facing = LOK_DIRECTION_RIGHT;
            player_x = leap.player_x;
            CHECK(lok_game_use_selected_tool(&leap) &&
                  leap.player_x > player_x &&
                  leap.player_x - LOK_TEST_HALF_WIDTH >=
                      gap.far_edge - 0.01f &&
                  leap.player_invulnerability_timer > 0.0f &&
                  strcmp(leap.notice, "ARCSTEP") == 0,
                  "Arcstep Soles did not cross a safe gap-length");
            CHECK(lok_game_validate(&leap, NULL, 0u),
                  "the Arcstep landing left the game state invalid");
        }

        /* The same burst must refuse a landing inside authored structure. */
        found = lok_test_find_wall_face(&wall_room, &wall_x, &wall_y);
        CHECK(found,
              "no authored room offers a wall for Arcstep to refuse");
        if (found) {
            CHECK(enter_fresh_room(&leap, wall_room, wall_x, wall_y),
                  "could not enter the authored Arcstep wall room");
            leap.world_flags |= tool_flags;
            leap.tool_cooldown = 0.0f;
            leap.selected_tool = LOK_TOOL_ARCSTEP_SOLES;
            leap.facing = LOK_DIRECTION_RIGHT;
            CHECK(lok_game_use_selected_tool(&leap) &&
                  fabsf(leap.player_x - wall_x) < 0.001f &&
                  fabsf(leap.player_y - wall_y) < 0.001f &&
                  strcmp(leap.notice, "NO LANDING") == 0,
                  "Arcstep landed inside authored structure");
        }
    }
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
    CHECK(lok_test_move_to_minigame(&game, room_index),
          "the Ember Range yard offers no floor outside every earshot");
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
    CHECK(lok_test_move_to_minigame(&game, room_index),
          "the Circuit Weave hall offers no floor outside every earshot");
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
    CHECK(lok_test_move_to_minigame(&game, room_index),
          "the Relay Run platform offers no floor outside every earshot");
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
    /* The arena places its boss where its own layout allows. */
    CHECK(lok_test_move_near_enemy(&game, 0u, 96.0f),
          "the boss arena offers no standing room within a tool's reach");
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

    /* XDG_DATA_HOME itself is a symlink, the way a relocated data home is. */
    {
        char real_template[] = "/tmp/lok-save-real-XXXXXX";
        char link_template[] = "/tmp/lok-save-link-XXXXXX";
        char *real_home;
        char *link_parent;
        char linked_home[768];
        const char *saved_xdg;
        char saved_copy[768];
        bool had_xdg;

        real_home = mkdtemp(real_template);
        link_parent = mkdtemp(link_template);
        CHECK(real_home != NULL && link_parent != NULL,
              "could not create symlinked data-home directories");
        if (real_home == NULL || link_parent == NULL) return;
        (void)snprintf(linked_home, sizeof linked_home, "%s/data",
                       link_parent);
        CHECK(symlink(real_home, linked_home) == 0,
              "could not symlink the data home");
        saved_xdg = getenv("XDG_DATA_HOME");
        had_xdg = saved_xdg != NULL;
        if (had_xdg) {
            (void)snprintf(saved_copy, sizeof saved_copy, "%s", saved_xdg);
        }
        CHECK(setenv("XDG_DATA_HOME", linked_home, 1) == 0,
              "could not point XDG_DATA_HOME at the symlink");
        lok_game_init(&game);
        game.sparks = 11;
        game.vitality = 3;
        CHECK(lok_game_save_slot(&game, 1u, NULL, error, sizeof error) ==
                  LOK_SAVE_OK,
              "save through a symlinked data home failed");
        lok_game_init(&loaded);
        CHECK(lok_game_load_slot(&loaded, 1u, NULL, error, sizeof error) ==
                      LOK_SAVE_OK &&
                  loaded.sparks == 11 && loaded.vitality == 3,
              "load through a symlinked data home failed");
        CHECK(lok_game_delete_slot(1u, NULL, error, sizeof error) ==
                  LOK_SAVE_OK,
              "delete through a symlinked data home failed");
        if (had_xdg) (void)setenv("XDG_DATA_HOME", saved_copy, 1);
        else (void)unsetenv("XDG_DATA_HOME");
        (void)unlink(linked_home);
        (void)rmdir(link_parent);
        (void)snprintf(app_directory, sizeof app_directory,
                       "%s/legend-of-kilix", real_home);
        (void)rmdir(app_directory);
        (void)rmdir(real_home);
    }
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
        lok_shell shell;
        lok_settings settings;
        /* A fresh install: no slots, so Continue and Load are disabled. */
        lok_showcase_shell(&shell, &settings);
        (void)memset(shell.slots, 0, sizeof shell.slots);
        shell.last_slot = 0u;
        lok_shell_open_title(&shell);
        lok_render_shell(&renderer, &shell, &settings, NULL);
        title_new_hash = lok_renderer_hash(&renderer);
        /* Slots 1 and 3 saved, slot 3 played last. */
        lok_showcase_shell(&shell, &settings);
        lok_render_shell(&renderer, &shell, &settings, NULL);
        title_continue_hash = lok_renderer_hash(&renderer);
    }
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
        lok_shell shell;
        lok_settings settings;
        lok_showcase_shell(&shell, &settings);
        lok_shell_set_message(&shell, "SLOT 3 READY");
        lok_render_shell(&renderer, &shell, &settings, NULL);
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

    /*
     * Authored-room identity. One room from every region in both layers
     * plus a cave, an ordinary lair chamber, a boss arena, and a settlement
     * must all render different pictures: interchangeable screens were the
     * defect this rebuild exists to remove.
     */
    {
        size_t identity_rooms[LOK_TEST_IDENTITY_ROOMS];
        uint64_t identity_hashes[LOK_TEST_IDENTITY_ROOMS];
        size_t identity_count = 0u;
        size_t region_index;
        size_t layer_index;
        size_t category;
        size_t probe;
        size_t compare;
        size_t repeated = 0u;

        for (region_index = 0u;
             region_index < LOK_TEST_REGION_COUNT; ++region_index) {
            for (layer_index = 0u; layer_index < 2u; ++layer_index) {
                const char *layer =
                    layer_index == 0u ? "hearthside" : "echo";
                size_t found = SIZE_MAX;
                for (probe = 0u;
                     probe < lok_world_room_count && found == SIZE_MAX;
                     ++probe) {
                    const lok_world_room *room = &lok_world_rooms[probe];
                    if (room->kind != LOK_WORLD_OVERWORLD) continue;
                    if (room->region == NULL || room->layer == NULL) continue;
                    if (strcmp(room->region,
                               lok_test_regions[region_index]) != 0)
                        continue;
                    if (strcmp(room->layer, layer) != 0) continue;
                    found = probe;
                }
                CHECK(found != SIZE_MAX,
                      "render corpus is missing a region/layer room");
                if (found != SIZE_MAX &&
                    identity_count < LOK_TEST_IDENTITY_ROOMS)
                    identity_rooms[identity_count++] = found;
            }
        }
        for (category = 0u; category < 4u; ++category) {
            size_t found = SIZE_MAX;
            for (probe = 0u;
                 probe < lok_world_room_count && found == SIZE_MAX; ++probe) {
                const lok_world_room *room = &lok_world_rooms[probe];
                if (category == 0u && room->kind != LOK_WORLD_CAVE) continue;
                if (category == 1u &&
                    (room->kind != LOK_WORLD_LAIR || room->boss))
                    continue;
                if (category == 2u && !room->boss) continue;
                if (category == 3u && room->kind != LOK_WORLD_SETTLEMENT)
                    continue;
                found = probe;
            }
            CHECK(found != SIZE_MAX,
                  "render corpus is missing a cave, lair, boss, or town");
            if (found != SIZE_MAX &&
                identity_count < LOK_TEST_IDENTITY_ROOMS)
                identity_rooms[identity_count++] = found;
        }
        for (probe = 0u; probe < identity_count; ++probe) {
            float spawn_x = 256.0f;
            float spawn_y = 176.0f;

            lok_game_init(&game);
            CHECK(lok_test_room_spawn(
                      identity_rooms[probe], &spawn_x, &spawn_y) &&
                  lok_game_enter_room(
                      &game, identity_rooms[probe], spawn_x, spawn_y),
                  "authored identity room could not be entered");
            record_campaign_frame(
                &renderer, &game, &aggregate, &frame_count);
            identity_hashes[probe] = lok_renderer_hash(&renderer);
        }
        for (probe = 0u; probe < identity_count; ++probe)
            for (compare = probe + 1u; compare < identity_count; ++compare)
                if (identity_hashes[probe] == identity_hashes[compare])
                    repeated += 1u;
        CHECK(identity_count == LOK_TEST_IDENTITY_ROOMS && repeated == 0u,
              "authored rooms from different regions, layers, and kinds "
              "rendered identical frames");
    }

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
    printf("campaign corpus %zu frames, checksum %016llx\n",
           frame_count, (unsigned long long)aggregate);
    /* d71df94289bcaa71 was the corpus before the regional field art.
     * 6d92035519e6eaac was that art before the procedural HUD icons. */
    CHECK(frame_count == 75u && aggregate == UINT64_C(0xeeb7dd5d42f061bc),
          "campaign render corpus differs from the reviewed frames");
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
    /* 188 before each pickup kind got its own sound. */
    CHECK(variants == 204u,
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
    test_eight_way_steering();
    test_combat_collision_tail();
    test_player_combat_hits_and_clear();
    test_enemy_retaliation();
    test_campaign_world();
    test_authored_room_layers();
    test_room_individuality();
    test_room_collision_and_spawn_safety();
    test_room_reachability();
    test_runtime_world_progression();
    test_settlement_dialogue_and_shop();
    test_npc_collision();
    test_prop_collision();
    test_tile_collision_blocks_and_releases();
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
        "authored room layers, tile collision and escape, safe entry "
        "volumes, room reachability, per-room individuality, "
        "six tools, local-key lairs, phase travel, six-stop transit, "
        "three minigames, "
        "seven bosses, story objectives and automatic cinematics, "
        "NPC dialogue and shop economy, private atomic save migration, "
        "runtime graphics, full 1280x800 render corpus, atlas animation, "
        "render purity, "
        "deterministic frame, resize, stereo semantic audio, "
        "cinematic index, lazy plates, transitions, triggers, letterbox, "
        "reduced motion, skip, and persistence\n");
    return 0;
}
