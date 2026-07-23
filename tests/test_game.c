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
                 "runtime graphics, atlas animation, render purity, "
                 "deterministic frame, resize, semantic audio, cinematic "
                 "index, lazy plates, transitions, triggers, letterbox, "
                 "reduced motion, skip, and persistence\n");
    return 0;
}
