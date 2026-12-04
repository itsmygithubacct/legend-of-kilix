#include "legend_of_kilix.h"
#include "app.h"
#include "showcase.h"

#include "kilix_game_kit.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void lok_print_usage(FILE *stream, const char *program)
{
    (void)fprintf(stream,
                  "usage: %s [--help | --smoke-test | --audio-test | "
                  "--route-test | --layout-test | --performance-test | --snapshot FILE | "
                  "--title-snapshot FILE | --map-snapshot FILE | "
                  "--inventory-snapshot FILE | "
                  "--room-gallery DIRECTORY | --room-snapshot ROOM_ID FILE | "
                  "--cinematic [SCENE|all] | "
                  "--cinematic-test | "
                  "--cinematic-snapshot SCENE FILE | "
                  "--screen-snapshot SCREEN FILE | --demo-test | "
                  "--selftest]\n",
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
          (uint64_t)LOK_WORLD_FLAG_BEAM_EMITTER |
          (uint64_t)LOK_WORLD_FLAG_COMMON_HEARTH_LIT)) !=
         ((uint64_t)LOK_WORLD_FLAG_SALVAGED_RIFLE |
          (uint64_t)LOK_WORLD_FLAG_ECHO_SCANNER |
          (uint64_t)LOK_WORLD_FLAG_CIRCUIT_KEY |
          (uint64_t)LOK_WORLD_FLAG_COLD_SPARK_CLEARED |
          (uint64_t)LOK_WORLD_FLAG_BEAM_EMITTER |
          (uint64_t)LOK_WORLD_FLAG_COMMON_HEARTH_LIT)) {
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

/*
 * Snapshot resolution.
 *
 * Every snapshot mode rendered at 1280x800 and nothing else, so the only size
 * the interface was ever looked at was the one it happened to be laid out
 * for.  Panels that overflowed in a narrower window - and several did, one of
 * them at 1280 itself - could not be seen going wrong.  Set LOK_SNAPSHOT_SIZE
 * to WIDTHxHEIGHT to render at another size.
 */
static void lok_snapshot_size(int *width, int *height)
{
    const char *spec = getenv("LOK_SNAPSHOT_SIZE");
    int parsed_width;
    int parsed_height;

    *width = 1280;
    *height = 800;
    if (spec == NULL || spec[0] == '\0') {
        return;
    }
    if (sscanf(spec, "%dx%d", &parsed_width, &parsed_height) != 2) {
        (void)fprintf(stderr,
                      "legend-of-kilix: LOK_SNAPSHOT_SIZE wants WIDTHxHEIGHT, "
                      "got %s; using 1280x800\n", spec);
        return;
    }
    if (parsed_width < 320 || parsed_height < 200 ||
        parsed_width > 7680 || parsed_height > 4320) {
        (void)fprintf(stderr,
                      "legend-of-kilix: LOK_SNAPSHOT_SIZE %dx%d out of range; "
                      "using 1280x800\n", parsed_width, parsed_height);
        return;
    }
    *width = parsed_width;
    *height = parsed_height;
}


/*
 * Layout regression check.
 *
 * The interface was only ever rendered at 1280x800, so panels that outgrew
 * themselves in another window went unnoticed: the Field Kit and the beacon
 * transit below 1152, the map's landmark list wherever a long name appeared,
 * and the minigame briefing at 1280 itself.  Each was found by hand, one at a
 * time, and nothing would have caught the next one.
 *
 * This renders each interface surface across a spread of window sizes and
 * fails if lit text reaches the outer edge of the screen.  It catches text
 * escaping the frame, which is what the map bug did; it does not catch text
 * crossing an internal panel boundary while staying on screen, which is what
 * the briefing bug did, so it is a floor rather than a proof.
 */
static bool lok_layout_text_at_edge(const lok_renderer *renderer,
                                    const uint8_t *pixels, int margin,
                                    int *out_x, int *out_y)
{
    int x;
    int y;
    for (y = 0; y < renderer->height; ++y) {
        for (x = 0; x < renderer->width; ++x) {
            size_t offset;
            int luminance;
            bool near_edge =
                x < margin || y < margin ||
                x >= renderer->width - margin ||
                y >= renderer->height - margin;
            if (!near_edge) {
                continue;
            }
            offset = ((size_t)y * (size_t)renderer->width + (size_t)x) * 4u;
            luminance = (int)pixels[offset] + (int)pixels[offset + 1u] +
                        (int)pixels[offset + 2u];
            /* Interface text is near-white or amber; game art never is. */
            if (luminance > 600 && pixels[offset + 1u] > 190u) {
                if (out_x != NULL) *out_x = x;
                if (out_y != NULL) *out_y = y;
                return true;
            }
        }
    }
    return false;
}

static int lok_layout_test(void)
{
    static const struct { int width; int height; } sizes[] = {
        {1000, 650}, {1024, 768}, {1152, 720}, {1280, 800},
        {1366, 768}, {1600, 900}, {1920, 1080},
    };
    static const char *const surface_names[] = {
        "inventory", "map", "transit", "briefing", "shop", "dialogue",
        "hud", "title", "minigame",
    };
    size_t size_index;
    size_t surface;
    int failures = 0;
    int checked = 0;

    for (size_index = 0u;
         size_index < sizeof sizes / sizeof sizes[0]; ++size_index) {
        for (surface = 0u;
             surface < sizeof surface_names / sizeof surface_names[0];
             ++surface) {
            lok_game game;
            lok_renderer renderer;
            const uint8_t *pixels;
            int at_x = 0;
            int at_y = 0;
            lok_game_init(&game);
            game.world_flags |=
                (uint64_t)LOK_WORLD_FLAG_ECHO_SCANNER |
                (uint64_t)LOK_WORLD_FLAG_CINDER_CHARGES |
                (uint64_t)LOK_WORLD_FLAG_FORGE_PAWS |
                (uint64_t)LOK_WORLD_FLAG_MAGLINE |
                (uint64_t)LOK_WORLD_FLAG_HEARTH_PRISM |
                (uint64_t)LOK_WORLD_FLAG_ARCSTEP_SOLES;
            game.canister_slots = (uint8_t)LOK_MAX_CANISTERS;
            game.canister_contents[0] =
                (uint8_t)LOK_CANISTER_EMBER_GEL;
            game.canister_contents[1] =
                (uint8_t)LOK_CANISTER_CHARGE_COOLANT;
            game.canister_contents[2] =
                (uint8_t)LOK_CANISTER_UTILITY_MOTE;
            if (surface == 0u) {
                game.inventory_active = true;
            } else if (surface == 2u) {
                game.transit_active = true;
            } else if (surface == 8u) {
                game.minigame_kind = LOK_MINIGAME_CIRCUIT_WEAVE;
                game.minigame_phase = LOK_MINIGAME_PHASE_PLAY;
            } else if (surface == 3u) {
                game.minigame_kind = LOK_MINIGAME_EMBER_RANGE;
                game.minigame_phase = LOK_MINIGAME_PHASE_BRIEFING;
            } else if (surface == 4u) {
                game.shop_active = true;
                game.sparks = 9999;
                (void)snprintf(game.shop_message,
                               sizeof game.shop_message, "%s",
                               "CANISTER FILLED WITH CHARGE COOLANT");
            } else if (surface == 6u) {
                /* The HUD is always drawn; give it its longest notice. */
                (void)snprintf(game.notice, sizeof game.notice, "%s",
                               "ARCHIVE BODY BROKEN - KEEP BOTH ROADS OPEN");
                game.notice_timer = 1.0f;
            } else if (surface == 5u) {
                game.dialogue_active = true;
                (void)snprintf(game.dialogue_speaker,
                               sizeof game.dialogue_speaker, "%s",
                               "PROFESSOR ORRIS");
                (void)snprintf(
                    game.dialogue_text, sizeof game.dialogue_text, "%s",
                    "I opened an emergency model. The Sovereign decided "
                    "the emergency was chartered and the model was the "
                    "charter.");
            }
            lok_layout_guard_reset();
            if (!lok_renderer_init(&renderer, sizes[size_index].width,
                                   sizes[size_index].height)) {
                (void)fprintf(stderr,
                              "legend-of-kilix: renderer init failed at "
                              "%dx%d\n", sizes[size_index].width,
                              sizes[size_index].height);
                return 1;
            }
            if (surface == 7u) {
                const bool slots[3] = {true, false, true};
                lok_render_title(&renderer, slots, 1u, "");
            } else if (surface == 1u) {
                size_t room;
                /*
                 * Reveal everything.  Revealing only the opening rooms hides
                 * the long landmark names - BELLOWS REACH OBSERVATORY and its
                 * Echo counterpart - which are the ones that overflow, so the
                 * check would pass by never rendering the failing case.
                 */
                for (room = 0u; room < lok_world_room_count; ++room)
                    (void)lok_game_enter_room(&game, room, 256.0f, 176.0f);
                lok_render_map(&renderer, &game, false);
            } else {
                lok_render_frame(&renderer, &game);
            }
            pixels = lok_renderer_pixels(&renderer);
            checked += 1;
            {
                const char *worst = "";
                int overrun = 0;
                int overruns = lok_layout_guard_violations(&worst, &overrun);
                (void)overrun;
                if (overruns > 0) {
                    (void)printf(
                        "FAIL: layout %s at %dx%d %s\n",
                        surface_names[surface],
                        sizes[size_index].width, sizes[size_index].height,
                        worst);
                    failures += 1;
                }
            }
            /*
             * The edge scan only makes sense where the whole frame is
             * interface. Over a panel the game is still drawn behind it, and
             * its embers and lanterns are bright enough to read as glyphs;
             * panels are covered by the guard above, which measures the text
             * itself rather than guessing from pixels.
             */
            if (surface == 1u && pixels != NULL &&
                lok_layout_text_at_edge(&renderer, pixels, 3,
                                        &at_x, &at_y)) {
                (void)printf(
                    "FAIL: layout %s at %dx%d puts text at the screen edge "
                    "(%d,%d)\n", surface_names[surface],
                    sizes[size_index].width, sizes[size_index].height,
                    at_x, at_y);
                failures += 1;
            }
            lok_renderer_destroy(&renderer);
        }
    }
    if (failures != 0) {
        (void)printf("FAIL: %d of %d interface layouts do not fit their "
                     "window\n", failures, checked);
        return 1;
    }
    (void)printf("PASS: layout %d interface renders across %zu window "
                 "sizes fit, with no text dropped\n", checked,
                 sizeof sizes / sizeof sizes[0]);
    return 0;
}

static int lok_ui_snapshot(bool title, const char *path)
{
    lok_game game;
    lok_renderer renderer;
    int snapshot_width;
    int snapshot_height;
    const bool title_saves[3] = {true, false, true};
    uint64_t hash;
    size_t index;
    lok_game_init(&game);
    lok_snapshot_size(&snapshot_width, &snapshot_height);
    if (!lok_renderer_init(&renderer, snapshot_width,
                           snapshot_height)) {
        (void)fprintf(stderr,
                      "legend-of-kilix: renderer initialization failed\n");
        return 1;
    }
    if (title) {
        lok_render_title(&renderer, title_saves, 1u, "");
    } else {
        for (index = 0u;
             index < lok_world_room_count && index < 7u; ++index)
            (void)lok_game_enter_room(
                &game, index, 256.0f, 176.0f);
        lok_render_map(&renderer, &game, false);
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

static int lok_inventory_snapshot(const char *path)
{
    lok_game game;
    lok_renderer renderer;
    int snapshot_width;
    int snapshot_height;
    uint64_t hash;

    lok_game_init(&game);
    game.world_flags |=
        (uint64_t)LOK_WORLD_FLAG_ECHO_SCANNER |
        (uint64_t)LOK_WORLD_FLAG_CINDER_CHARGES |
        (uint64_t)LOK_WORLD_FLAG_FORGE_PAWS |
        (uint64_t)LOK_WORLD_FLAG_MAGLINE |
        (uint64_t)LOK_WORLD_FLAG_HEARTH_PRISM |
        (uint64_t)LOK_WORLD_FLAG_ARCSTEP_SOLES |
        (uint64_t)LOK_WORLD_FLAG_LEAF_SIGIL |
        (uint64_t)LOK_WORLD_FLAG_WAVE_SIGIL |
        (uint64_t)LOK_WORLD_FLAG_RAIL_CORE;
    game.selected_tool = LOK_TOOL_HEARTH_PRISM;
    game.inventory_cursor = (int)LOK_TOOL_HEARTH_PRISM;
    game.inventory_active = true;
    game.canister_slots = (uint8_t)LOK_MAX_CANISTERS;
    game.canister_contents[0] = (uint8_t)LOK_CANISTER_EMBER_GEL;
    game.canister_contents[1] =
        (uint8_t)LOK_CANISTER_CHARGE_COOLANT;
    game.canister_contents[2] =
        (uint8_t)LOK_CANISTER_UTILITY_MOTE;
    lok_snapshot_size(&snapshot_width, &snapshot_height);
    if (!lok_renderer_init(&renderer, snapshot_width,
                           snapshot_height)) {
        (void)fprintf(stderr,
                      "legend-of-kilix: renderer initialization failed\n");
        return 1;
    }
    lok_render_frame(&renderer, &game);
    hash = lok_renderer_hash(&renderer);
    if (!lok_renderer_write_ppm(&renderer, path)) {
        (void)fprintf(stderr, "legend-of-kilix: could not write %s: %s\n",
                      path, strerror(errno));
        lok_renderer_destroy(&renderer);
        return 1;
    }
    (void)printf(
        "PASS: ui=inventory frame_hash=%016llx snapshot=%s\n",
        (unsigned long long)hash, path);
    lok_renderer_destroy(&renderer);
    return hash == 0u ? 1 : 0;
}

/*
 * Room review tooling. The spawn search walks the room's authored entry
 * volumes, then its exit lanes, then every cell, so a layout with no standable
 * cell fails loudly instead of producing a misleading picture.
 */
static int lok_render_room_snapshot(lok_renderer *renderer, const char *room_id,
                                    const char *path)
{
    lok_game game;
    const lok_world_room *room;
    const lok_world_layers *layers;
    size_t room_index;
    size_t index;
    uint64_t hash;
    bool entered = false;

    room_index = lok_world_find_room(room_id);
    room = lok_world_room_at(room_index);
    if (room == NULL) {
        (void)fprintf(stderr, "legend-of-kilix: unknown room: %s\n",
                      room_id);
        return 1;
    }
    lok_game_init(&game);
    layers = lok_world_room_layers(room);
    if (layers != NULL) {
        for (index = 0u;
             index < layers->entry_safety_count && !entered; ++index)
            entered = lok_game_enter_room(
                &game, room_index, layers->entry_safety[index].x,
                layers->entry_safety[index].y);
    }
    for (index = 0u; index < room->exit_count && !entered; ++index)
        entered = lok_game_enter_room(
            &game, room_index, room->exits[index].spawn_x,
            room->exits[index].spawn_y);
    if (!entered)
        entered = lok_game_enter_room(
            &game, room_index, (float)LOK_ROOM_WIDTH * 0.5f,
            (float)LOK_ROOM_HEIGHT * 0.5f);
    for (index = 0u;
         index < (size_t)(LOK_ROOM_COLUMNS * LOK_ROOM_ROWS) && !entered;
         ++index)
        entered = lok_game_enter_room(
            &game, room_index,
            (float)(index % LOK_ROOM_COLUMNS) *
                (float)LOK_TILE_SIZE + (float)LOK_TILE_SIZE * 0.5f,
            (float)(index / LOK_ROOM_COLUMNS) *
                (float)LOK_TILE_SIZE + (float)LOK_TILE_SIZE * 0.5f);
    if (!entered) {
        (void)fprintf(
            stderr,
            "legend-of-kilix: room %s has no standable spawn cell\n",
            room->id);
        return 1;
    }
    lok_render_frame(renderer, &game);
    hash = lok_renderer_hash(renderer);
    if (!lok_renderer_write_ppm(renderer, path)) {
        (void)fprintf(stderr, "legend-of-kilix: could not write %s: %s\n",
                      path, strerror(errno));
        return 1;
    }
    (void)printf(
        "PASS: room=%s spawn=%.1f,%.1f frame_hash=%016llx snapshot=%s\n",
        room->id, (double)game.player_x, (double)game.player_y,
        (unsigned long long)hash, path);
    return hash == 0u ? 1 : 0;
}

static int lok_room_snapshots(const char *room_id, const char *destination)
{
    lok_renderer renderer;
    int snapshot_width, snapshot_height;
    int result = 0;
    lok_snapshot_size(&snapshot_width, &snapshot_height);
    if (!lok_renderer_init(&renderer, snapshot_width,
                           snapshot_height)) {
        (void)fprintf(
            stderr, "legend-of-kilix: renderer initialization failed%s%s\n",
            lok_renderer_asset_error(&renderer)[0] != '\0' ? ": " : "",
            lok_renderer_asset_error(&renderer));
        return 1;
    }
    if (room_id) {
        result = lok_render_room_snapshot(&renderer, room_id, destination);
    } else {
        for (size_t i = 0; i < lok_world_room_count; ++i) {
            const char *id = lok_world_room_at(i)->id;
            char path[4096];
            int n = snprintf(path, sizeof path, "%s/%s.ppm", destination, id);
            if (n < 0 || (size_t)n >= sizeof path) {
                (void)fprintf(stderr, "gallery output path exceeds buffer\n");
                result = 1;
                break;
            }
            result = lok_render_room_snapshot(&renderer, id, path);
            if (result) break;
        }
    }
    lok_renderer_destroy(&renderer);
    return result;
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

static int lok_compare_i64(const void *left, const void *right)
{
    const int64_t a = *(const int64_t *)left;
    const int64_t b = *(const int64_t *)right;
    return a < b ? -1 : a > b ? 1 : 0;
}

/*
 * PROJECT_SCOPE states the target as "CPU render-plus-pack ... under 16 ms at
 * the 95th percentile", so the budget is judged on process CPU time.  Wall
 * time is still reported, but on a loaded machine it measures the scheduler
 * rather than the renderer and would turn the gate into a coin flip.
 */
static int64_t lok_cpu_ns(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &now) != 0) return 0;
    return (int64_t)now.tv_sec * INT64_C(1000000000) +
           (int64_t)now.tv_nsec;
}

static int lok_performance_test(void)
{
    enum {
        LOK_PERFORMANCE_WARMUP = 20,
        LOK_PERFORMANCE_SAMPLES = 120
    };
    lok_game game;
    lok_renderer renderer;
    int64_t samples[LOK_PERFORMANCE_SAMPLES];
    int64_t cpu_samples[LOK_PERFORMANCE_SAMPLES];
    int64_t render_samples[LOK_PERFORMANCE_SAMPLES];
    int64_t pack_samples[LOK_PERFORMANCE_SAMPLES];
    int64_t uncached_cpu[LOK_PERFORMANCE_SAMPLES];
    int64_t total = 0;
    int sample;
    size_t room_index =
        lok_world_find_room("aurora-array-boss");
    uint64_t aggregate = UINT64_C(1469598103934665603);

    lok_game_init(&game);
    game.world_flags |=
        LOK_WORLD_FLAG_SALVAGED_RIFLE |
        LOK_WORLD_FLAG_BEAM_EMITTER |
        LOK_WORLD_FLAG_ECHO_SCANNER |
        LOK_WORLD_FLAG_CINDER_CHARGES |
        LOK_WORLD_FLAG_FORGE_PAWS |
        LOK_WORLD_FLAG_MAGLINE |
        LOK_WORLD_FLAG_HEARTH_PRISM |
        LOK_WORLD_FLAG_ARCSTEP_SOLES;
    game.beam_emitter_unlocked = true;
    if (room_index == SIZE_MAX ||
        !lok_game_enter_room(
            &game, room_index, 256.0f, 240.0f) ||
        !lok_renderer_init(&renderer, 1280, 800)) {
        (void)fprintf(
            stderr,
            "legend-of-kilix: performance fixture initialization failed\n");
        return 1;
    }
    for (sample = -LOK_PERFORMANCE_WARMUP;
         sample < LOK_PERFORMANCE_SAMPLES; ++sample) {
        int64_t started;
        int64_t cpu_started;
        int64_t rendered;
        int64_t elapsed;
        int64_t cpu_elapsed;
        const uint8_t *pixels;
        game.simulation_tick += 1u;
        game.player_moving = (game.simulation_tick & UINT64_C(1)) != 0u;
        cpu_started = lok_cpu_ns();
        started = kilix_game_monotonic_ns();
        lok_render_frame(&renderer, &game);
        rendered = kilix_game_monotonic_ns();
        pixels = lok_renderer_pixels(&renderer);
        elapsed = kilix_game_monotonic_ns() - started;
        cpu_elapsed = lok_cpu_ns() - cpu_started;
        if (pixels == NULL || elapsed < 0) {
            lok_renderer_destroy(&renderer);
            (void)fprintf(
                stderr,
                "legend-of-kilix: performance render failed\n");
            return 1;
        }
        aggregate ^= pixels[
            (size_t)(sample + LOK_PERFORMANCE_WARMUP) %
            lok_renderer_pixel_count(&renderer)];
        aggregate *= UINT64_C(1099511628211);
        if (sample >= 0) {
            samples[sample] = elapsed;
            cpu_samples[sample] = cpu_elapsed;
            render_samples[sample] = rendered - started;
            pack_samples[sample] =
                elapsed - render_samples[sample];
            total += elapsed;
        }
    }
    /*
     * Second fixture: force a background-cache miss every frame by cycling
     * rooms.  The cached fixture above only ever measures the steady state, so
     * without this the cost of composing the authored layers is never measured
     * at all - which is exactly where a layered renderer can regress.
     */
    for (sample = -LOK_PERFORMANCE_WARMUP;
         sample < LOK_PERFORMANCE_SAMPLES; ++sample) {
        size_t cycle = (size_t)(sample + LOK_PERFORMANCE_WARMUP);
        int64_t cpu_started;
        const lok_world_layers *layers;
        size_t target = cycle % lok_world_room_count;
        const lok_world_room *room = lok_world_room_at(target);
        if (room == NULL) continue;
        layers = lok_world_room_layers(room);
        if (layers == NULL || layers->entry_safety_count == 0u) continue;
        if (!lok_game_enter_room(
                &game, target, layers->entry_safety[0].x,
                layers->entry_safety[0].y))
            continue;
        game.simulation_tick += 1u;
        cpu_started = lok_cpu_ns();
        lok_render_frame(&renderer, &game);
        (void)lok_renderer_pixels(&renderer);
        if (sample >= 0)
            uncached_cpu[sample] = lok_cpu_ns() - cpu_started;
    }
    qsort(cpu_samples, LOK_PERFORMANCE_SAMPLES,
          sizeof cpu_samples[0], lok_compare_i64);
    qsort(uncached_cpu, LOK_PERFORMANCE_SAMPLES,
          sizeof uncached_cpu[0], lok_compare_i64);
    qsort(samples, LOK_PERFORMANCE_SAMPLES,
          sizeof samples[0], lok_compare_i64);
    qsort(render_samples, LOK_PERFORMANCE_SAMPLES,
          sizeof render_samples[0], lok_compare_i64);
    qsort(pack_samples, LOK_PERFORMANCE_SAMPLES,
          sizeof pack_samples[0], lok_compare_i64);
    {
        const int64_t median =
            samples[LOK_PERFORMANCE_SAMPLES / 2];
        const int64_t p95 =
            samples[(LOK_PERFORMANCE_SAMPLES * 95 + 99) / 100 - 1];
        const int64_t maximum =
            samples[LOK_PERFORMANCE_SAMPLES - 1];
        const int64_t render_p95 =
            render_samples[
                (LOK_PERFORMANCE_SAMPLES * 95 + 99) / 100 - 1];
        const int64_t pack_p95 =
            pack_samples[
                (LOK_PERFORMANCE_SAMPLES * 95 + 99) / 100 - 1];
        const double mean_ms =
            (double)total /
            (double)LOK_PERFORMANCE_SAMPLES / 1000000.0;
        const int64_t cpu_p95 =
            cpu_samples[(LOK_PERFORMANCE_SAMPLES * 95 + 99) / 100 - 1];
        const int64_t uncached_p95 =
            uncached_cpu[(LOK_PERFORMANCE_SAMPLES * 95 + 99) / 100 - 1];
        const double median_ms = (double)median / 1000000.0;
        const double p95_ms = (double)p95 / 1000000.0;
        const double maximum_ms = (double)maximum / 1000000.0;
        (void)printf(
            "%s: render-pack 1280x800 samples=%d "
            "cpu-p95=%.3fms budget=16.000ms "
            "uncached-cpu-p95=%.3fms "
            "wall-mean=%.3fms wall-median=%.3fms wall-p95=%.3fms "
            "wall-max=%.3fms wall-render-p95=%.3fms "
            "wall-pack-p95=%.3fms hash=%016llx\n",
            cpu_p95 <= INT64_C(16000000) ? "PASS" : "FAIL",
            LOK_PERFORMANCE_SAMPLES,
            (double)cpu_p95 / 1000000.0,
            (double)uncached_p95 / 1000000.0,
            mean_ms, median_ms, p95_ms, maximum_ms,
            (double)render_p95 / 1000000.0,
            (double)pack_p95 / 1000000.0,
            (unsigned long long)aggregate);
        lok_renderer_destroy(&renderer);
        return cpu_p95 <= INT64_C(16000000) ? 0 : 1;
    }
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
    int snapshot_width;
    int snapshot_height;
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
    lok_snapshot_size(&snapshot_width, &snapshot_height);
    if (!lok_renderer_init(&renderer, snapshot_width,
                           snapshot_height)) {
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

static int lok_interactive_run(const char *requested_scene,
                               bool requested_sequence,
                               bool force_cinematic)
{
    return lok_app_run(requested_scene, requested_sequence,
                       force_cinematic);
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
    if (argc == 2 && strcmp(argv[1], "--layout-test") == 0) {
        return lok_layout_test();
    }
    if (argc == 2 && strcmp(argv[1], "--route-test") == 0) {
        return lok_headless_route_test();
    }
    if (argc == 2 && strcmp(argv[1], "--performance-test") == 0) {
        return lok_performance_test();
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
    if (argc == 2 && (strcmp(argv[1], "--selftest") == 0 ||
                      strcmp(argv[1], "--render-test") == 0)) {
        return lok_showcase_selftest();
    }
    if (argc == 2 && strcmp(argv[1], "--demo-test") == 0) {
        return lok_showcase_demo_test();
    }
    if (argc == 4 && strcmp(argv[1], "--screen-snapshot") == 0) {
        return lok_showcase_snapshot(argv[2], argv[3]);
    }
    if (argc == 3 && strcmp(argv[1], "--title-snapshot") == 0) {
        return lok_showcase_snapshot("title", argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "--map-snapshot") == 0) {
        return lok_ui_snapshot(false, argv[2]);
    }
    if (argc == 3 &&
        strcmp(argv[1], "--inventory-snapshot") == 0) {
        return lok_inventory_snapshot(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "--cinematic") == 0) {
        if (strcmp(argv[2], "all") == 0) {
            return lok_interactive_run(NULL, true, true);
        }
        return lok_interactive_run(argv[2], false, true);
    }
    if (argc == 3 && strcmp(argv[1], "--room-gallery") == 0)
        return lok_room_snapshots(NULL, argv[2]);
    if (argc == 4 && strcmp(argv[1], "--room-snapshot") == 0) {
        return lok_room_snapshots(argv[2], argv[3]);
    }
    if (argc == 4 &&
        strcmp(argv[1], "--cinematic-snapshot") == 0) {
        return lok_cinematic_snapshot(argv[2], argv[3]);
    }
    lok_print_usage(stderr, argv[0]);
    return 2;
}
