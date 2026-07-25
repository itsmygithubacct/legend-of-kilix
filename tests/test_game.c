#include "legend_of_kilix.h"

#include <math.h>
#include <stdio.h>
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

static void test_attack_decision_table(void)
{
    lok_game game;
    int charge;

    lok_game_init(&game);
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

    lok_game_init(&game);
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

    lok_game_init(&game);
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
    CHECK(game.enemies[1].x == 374.0f,
          "hit stop failed to hold the struck enemy initially");
    advance_ticks(&game, 5);
    CHECK(game.enemies[1].x > 374.0f,
          "rifle-butt contact did not knock the enemy backward");

    lok_game_init(&game);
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

    lok_game_init(&game);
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

    lok_game_init(&game);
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

    lok_game_init(&game);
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
    CHECK(variants == 18u,
          "semantic audio variation count is incomplete");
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
                 "atlas animation, render purity, "
                 "deterministic frame, resize, semantic audio, cinematic "
                 "index, lazy plates, transitions, triggers, letterbox, "
                 "reduced motion, skip, and persistence\n");
    return 0;
}
