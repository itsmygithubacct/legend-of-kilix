#include "legend_of_kilix.h"

#include <stdio.h>
#include <string.h>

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
    CHECK(lok_game_try_attack(&game) == LOK_ATTACK_RIFLE_BUTT,
          "locked emitter must use the rifle butt");
    CHECK(game.rifle_charge == charge,
          "rifle-butt attack must not consume charge");

    reset_attack(&game);
    game.beam_emitter_unlocked = true;
    game.vitality = game.maximum_vitality - 1;
    CHECK(lok_game_try_attack(&game) == LOK_ATTACK_RIFLE_BUTT,
          "damaged firekitten must use the rifle butt");

    reset_attack(&game);
    game.vitality = game.maximum_vitality;
    game.rifle_charge = 0;
    CHECK(lok_game_try_attack(&game) == LOK_ATTACK_RIFLE_BUTT,
          "zero charge must use the rifle butt");

    reset_attack(&game);
    game.rifle_charge = 3;
    CHECK(lok_game_try_attack(&game) == LOK_ATTACK_LASER,
          "unlocked full-vitality charged attack must fire a laser");
    CHECK(game.rifle_charge == 2,
          "laser attack must consume exactly one charge");
    CHECK(game.laser.active, "laser attack must activate a projectile");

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

static void test_render_is_deterministic_and_pure(void)
{
    lok_game game;
    lok_game snapshot;
    lok_renderer renderer;
    uint64_t first_hash;
    uint64_t second_hash;
    uint64_t moving_hash;
    uint64_t attack_hash;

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
    game.player_moving = true;
    game.simulation_tick = 5u;
    lok_render_frame(&renderer, &game);
    moving_hash = lok_renderer_hash(&renderer);
    CHECK(moving_hash != first_hash,
          "walk animation did not select a different atlas frame");
    game.player_moving = false;
    game.last_attack = LOK_ATTACK_RIFLE_BUTT;
    game.attack_animation_timer = 0.22f;
    game.rifle_butt_timer = 0.08f;
    lok_render_frame(&renderer, &game);
    attack_hash = lok_renderer_hash(&renderer);
    CHECK(attack_hash != moving_hash && attack_hash != first_hash,
          "rifle-butt animation and effect were not rendered");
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

int main(void)
{
    test_attack_decision_table();
    test_movement_and_validation();
    test_render_is_deterministic_and_pure();
    test_semantic_audio();

    if (failures != 0) {
        (void)fprintf(stderr, "FAIL: %d Legend of Kilix skeleton test(s)\n",
                      failures);
        return 1;
    }
    (void)printf("PASS: attack matrix, movement bounds, state validation, "
                 "runtime graphics, atlas animation, render purity, "
                 "deterministic frame, resize, and semantic audio\n");
    return 0;
}
