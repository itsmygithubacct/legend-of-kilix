#include "legend_of_kilix.h"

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
                  "--room-snapshot ROOM_ID FILE | "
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
static int lok_room_snapshot(const char *room_id, const char *path)
{
    lok_game game;
    lok_renderer renderer;
    int snapshot_width;
    int snapshot_height;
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
    lok_snapshot_size(&snapshot_width, &snapshot_height);
    if (!lok_renderer_init(&renderer, snapshot_width,
                           snapshot_height)) {
        (void)fprintf(
            stderr, "legend-of-kilix: renderer initialization failed%s%s\n",
            lok_renderer_asset_error(&renderer)[0] != '\0' ? ": " : "",
            lok_renderer_asset_error(&renderer));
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
        "PASS: room=%s spawn=%.1f,%.1f frame_hash=%016llx snapshot=%s\n",
        room->id, (double)game.player_x, (double)game.player_y,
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

static void lok_merge_pending_input(lok_input *pending,
                                    const lok_input *current)
{
    pending->move_x = current->move_x;
    pending->move_y = current->move_y;
    pending->attack_pressed = pending->attack_pressed ||
                              current->attack_pressed;
    pending->interact_pressed = pending->interact_pressed ||
                                current->interact_pressed;
    pending->tool_pressed = pending->tool_pressed ||
                            current->tool_pressed;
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
    pending->help_pressed = pending->help_pressed ||
                            current->help_pressed;
    pending->mute_pressed = pending->mute_pressed ||
                           current->mute_pressed;
}

static void lok_consume_edge_input(lok_input *input)
{
    input->attack_pressed = false;
    input->interact_pressed = false;
    input->tool_pressed = false;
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
    input->help_pressed = false;
    input->mute_pressed = false;
}

static lok_music_scene lok_music_for_game(const lok_game *game)
{
    const lok_world_room *room =
        lok_world_room_at(game->current_room);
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
    if (strcmp(room->layer, "echo") == 0)
        return LOK_MUSIC_SCENE_ECHO;
    if (room->kind == LOK_WORLD_SETTLEMENT)
        return LOK_MUSIC_SCENE_SETTLEMENT;
    if (room->kind == LOK_WORLD_CAVE ||
        room->kind == LOK_WORLD_LAIR)
        return LOK_MUSIC_SCENE_LAIR;
    return LOK_MUSIC_SCENE_OVERWORLD;
}

/*
 * Ambience follows the place rather than the situation: the music scene
 * already reacts to combat and defeat, so the bed stays with the region and
 * lets the two layers say different things.
 */
static lok_audio_cue lok_ambience_for_game(const lok_game *game)
{
    const lok_world_room *room =
        lok_world_room_at(game->current_room);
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
        if (game->enemies[index].alive)
            total += game->enemies[index].vitality;
    return total;
}

static int lok_enemy_boss_phase_total(const lok_game *game)
{
    int total = 0;
    size_t index;
    for (index = 0u; index < game->enemy_count; ++index)
        if (game->enemies[index].boss)
            total += game->enemies[index].boss_phase;
    return total;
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
    default:
        return LOK_AUDIO_TOOL_SCANNER;
    }
}

static bool lok_state_words_differ(const uint64_t *before,
                                   const uint64_t *after,
                                   size_t word_count)
{
    return before != NULL && after != NULL &&
           memcmp(before, after,
                  word_count * sizeof before[0]) != 0;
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
    bool title_has_saves[3] = {false, false, false};
    unsigned int title_selected_slot = 1u;
    unsigned int active_save_slot = 1u;
    bool map_active = false;
    bool map_echo_layer = false;
    bool help_active = false;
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
        unsigned int slot;
        bool selected_existing = false;
        for (slot = 1u; slot <= 3u; ++slot) {
            lok_game saved_game;
            lok_save_status save_status =
                lok_game_load_slot(
                    &saved_game, slot, NULL, NULL, 0u);
            title_has_saves[slot - 1u] =
                save_status == LOK_SAVE_OK;
            if (!selected_existing &&
                title_has_saves[slot - 1u]) {
                title_selected_slot = slot;
                selected_existing = true;
            }
            if (save_status == LOK_SAVE_CORRUPT ||
                save_status == LOK_SAVE_INVALID) {
                (void)snprintf(
                    title_message, sizeof title_message,
                    "ONE OR MORE SAVES ARE UNREADABLE");
            }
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
            } else if (current_input.menu_up_pressed) {
                title_selected_slot =
                    title_selected_slot == 1u ?
                    3u : title_selected_slot - 1u;
                lok_audio_play(&audio, LOK_AUDIO_UI_CURSOR);
                first_frame = true;
            } else if (current_input.menu_down_pressed) {
                title_selected_slot =
                    title_selected_slot == 3u ?
                    1u : title_selected_slot + 1u;
                lok_audio_play(&audio, LOK_AUDIO_UI_CURSOR);
                first_frame = true;
            } else if (confirm) {
                bool started = false;
                lok_audio_play(&audio, LOK_AUDIO_UI_CONFIRM);
                active_save_slot = title_selected_slot;
                if (title_has_saves[active_save_slot - 1u]) {
                    lok_save_status save_status = lok_game_load_slot(
                        &game, active_save_slot, NULL, title_message,
                        sizeof title_message);
                    started = save_status == LOK_SAVE_OK;
                    if (!started) {
                        title_has_saves[active_save_slot - 1u] = false;
                    }
                } else {
                    lok_game_init(&game);
                    game.story_events |=
                        (uint16_t)LOK_STORY_OPENING;
                    started =
                        lok_game_save_slot(
                            &game, active_save_slot, NULL, title_message,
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
                    lok_audio_set_ambience(
                        &audio, lok_ambience_for_game(&game));
                }
                first_frame = true;
            }
            (void)memset(&current_input, 0, sizeof current_input);
        } else if (help_active) {
            if (current_input.help_pressed ||
                current_input.cinematic_cancel_pressed) {
                help_active = false;
                lok_audio_play(&audio, LOK_AUDIO_UI_CANCEL);
                first_frame = true;
            }
            (void)memset(&current_input, 0, sizeof current_input);
        } else if (map_active) {
            if (current_input.map_pressed ||
                current_input.cinematic_cancel_pressed) {
                map_active = false;
                lok_audio_play(&audio, LOK_AUDIO_UI_MAP_CLOSE);
                lok_audio_play(&audio, LOK_AUDIO_UI_CANCEL);
                first_frame = true;
            } else if (current_input.cinematic_previous_pressed) {
                map_echo_layer = false;
                lok_audio_play(&audio, LOK_AUDIO_UI_CURSOR);
                first_frame = true;
            } else if (current_input.cinematic_confirm_pressed &&
                       current_input.move_x > 0) {
                map_echo_layer = true;
                lok_audio_play(&audio, LOK_AUDIO_UI_CURSOR);
                first_frame = true;
            }
            (void)memset(&current_input, 0, sizeof current_input);
        } else if (pause_active) {
            if (current_input.cinematic_confirm_pressed ||
                current_input.interact_pressed) {
                lok_save_status save_status = lok_game_save_slot(
                    &game, active_save_slot, NULL, pause_message,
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
                   current_input.help_pressed) {
            help_active = true;
            lok_audio_play(&audio, LOK_AUDIO_UI_CONFIRM);
            current_input.help_pressed = false;
            first_frame = true;
        } else if (!cinematic.active &&
                   current_input.cinematic_cancel_pressed &&
                   !game.dialogue_active &&
                   !game.shop_active &&
                   !game.inventory_active &&
                   !game.transit_active &&
                   game.minigame_kind == LOK_MINIGAME_NONE) {
            pause_active = true;
            lok_audio_play(&audio, LOK_AUDIO_UI_CONFIRM);
            current_input.cinematic_cancel_pressed = false;
            first_frame = true;
        } else if (!cinematic.active &&
                   game.minigame_kind == LOK_MINIGAME_NONE &&
                   !game.dialogue_active &&
                   !game.shop_active &&
                   !game.inventory_active &&
                   !game.transit_active &&
                   current_input.map_pressed) {
            const lok_world_room *map_room =
                lok_world_room_at(game.current_room);
            map_active = true;
            lok_audio_play(&audio, LOK_AUDIO_UI_MAP_OPEN);
            map_echo_layer =
                map_room != NULL &&
                strcmp(map_room->layer, "echo") == 0;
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
        if (!title_active && !map_active && !help_active &&
            !pause_active &&
            !cinematic.active &&
            !game.dialogue_active && !game.shop_active &&
            !game.inventory_active && !game.transit_active &&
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
            if (title_active || map_active || help_active ||
                pause_active) {
                /* Modal screens deliberately freeze campaign simulation. */
            } else if (cinematic.active) {
                lok_cinematic_update(&cinematic, &pending_input,
                                     LOK_TICK_SECONDS);
            } else {
                bool attack_ready = pending_input.attack_pressed &&
                                    game.attack_cooldown <=
                                    LOK_TICK_SECONDS;
                float tool_effect_before = game.tool_effect_timer;
                int vitality_before = game.vitality;
                int charge_before = game.rifle_charge;
                int sparks_before = game.sparks;
                int circuit_keys_before = game.circuit_keys;
                int enemy_vitality_before =
                    lok_enemy_vitality_total(&game);
                int boss_phase_before =
                    lok_enemy_boss_phase_total(&game);
                float enemy_attack_timer_before =
                    game.enemy_attack_timer;
                size_t enemies_alive_before =
                    lok_enemy_alive_count(&game);
                size_t room_before = game.current_room;
                uint64_t flags_before = game.world_flags;
                uint16_t story_before = game.story_events;
                lok_tool tool_before = game.selected_tool;
                uint8_t canister_slots_before =
                    game.canister_slots;
                uint8_t canisters_before[LOK_MAX_CANISTERS];
                lok_minigame_kind minigame_before =
                    game.minigame_kind;
                lok_minigame_phase minigame_phase_before =
                    game.minigame_phase;
                int minigame_score_before =
                    game.minigame_score;
                uint64_t cleared_before[LOK_WORLD_ROOM_WORDS];
                uint64_t pickups_before[LOK_WORLD_PICKUP_WORDS];
                uint64_t exits_before[LOK_WORLD_EXIT_WORDS];
                uint64_t inspected_before[LOK_WORLD_EXIT_WORDS];
                uint32_t records_before[LOK_MINIGAME_COUNT - 1];
                const lok_world_room *prior_room =
                    lok_world_room_at(room_before);
                bool echo_before =
                    prior_room != NULL &&
                    strcmp(prior_room->layer, "echo") == 0;
                const char *cinematic_id;
                bool cinematic_sequence = false;
                bool dialogue_before = game.dialogue_active;
                bool shop_before = game.shop_active;
                bool inventory_before = game.inventory_active;
                bool encounter_cleared_before =
                    game.encounter_cleared;
                float notice_timer_before = game.notice_timer;
                char notice_before[sizeof game.notice];
                char shop_message_before[sizeof game.shop_message];
                (void)memcpy(
                    cleared_before, game.cleared_rooms,
                    sizeof cleared_before);
                (void)memcpy(
                    pickups_before, game.collected_pickups,
                    sizeof pickups_before);
                (void)memcpy(
                    exits_before, game.opened_exits,
                    sizeof exits_before);
                (void)memcpy(
                    inspected_before, game.inspected_exits,
                    sizeof inspected_before);
                (void)memcpy(
                    records_before, game.minigame_records,
                    sizeof records_before);
                (void)memcpy(
                    canisters_before, game.canister_contents,
                    sizeof canisters_before);
                (void)snprintf(
                    notice_before, sizeof notice_before,
                    "%s", game.notice);
                (void)snprintf(
                    shop_message_before, sizeof shop_message_before,
                    "%s", game.shop_message);

                lok_game_update(&game, &pending_input, LOK_TICK_SECONDS);
                cinematic_id = lok_game_claim_cinematic(
                    &game, room_before, flags_before,
                    &cinematic_sequence);
                if (cinematic_id != NULL &&
                    !lok_cinematic_start_id(
                        &cinematic, cinematic_id,
                        cinematic_sequence)) {
                    (void)snprintf(
                        game.notice, sizeof game.notice,
                        "CINEMATIC ERROR");
                    game.notice_timer = 1.8f;
                }
                if (attack_ready &&
                    minigame_before == LOK_MINIGAME_NONE &&
                    game.attack_cooldown > LOK_TICK_SECONDS &&
                    game.last_attack != LOK_ATTACK_NONE) {
                    lok_audio_play(
                        &audio,
                        game.last_attack == LOK_ATTACK_LASER ?
                        LOK_AUDIO_LASER : LOK_AUDIO_RIFLE_BUTT);
                }
                if (enemy_attack_timer_before <= 0.0f &&
                    game.enemy_attack_timer > 0.0f)
                    lok_audio_play(&audio, LOK_AUDIO_ENEMY_ATTACK);
                if (tool_effect_before <= 0.0f &&
                    game.tool_effect_timer > 0.0f)
                    lok_audio_play(
                        &audio, lok_audio_cue_for_tool(tool_before));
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
                    lok_audio_set_ambience(
                        &audio, lok_ambience_for_game(&game));
                }
                if (lok_enemy_boss_phase_total(&game) >
                    boss_phase_before)
                    lok_audio_play(&audio, LOK_AUDIO_BOSS_PHASE);
                if (game.circuit_keys < circuit_keys_before)
                    lok_audio_play(&audio, LOK_AUDIO_DOOR_OPEN);
                else if (game.circuit_keys > circuit_keys_before &&
                         ((game.world_flags ^ flags_before) &
                          (uint64_t)
                          LOK_WORLD_FLAG_CIRCUIT_KEY) == 0u)
                    lok_audio_play(&audio, LOK_AUDIO_PICKUP_KEY);
                if (strcmp(game.notice,
                           "LOCAL CIRCUIT KEY REQUIRED") == 0 &&
                    (strcmp(notice_before, game.notice) != 0 ||
                     notice_timer_before <= LOK_TICK_SECONDS))
                    lok_audio_play(&audio, LOK_AUDIO_DOOR_LOCKED);
                if (minigame_before == LOK_MINIGAME_NONE &&
                    game.minigame_kind != LOK_MINIGAME_NONE) {
                    lok_audio_play(&audio, LOK_AUDIO_MINIGAME_START);
                } else if (minigame_phase_before ==
                               LOK_MINIGAME_PHASE_PLAY &&
                           game.minigame_phase ==
                               LOK_MINIGAME_PHASE_RESULT) {
                    lok_audio_play(
                        &audio,
                        game.minigame_result_medal ?
                        LOK_AUDIO_MINIGAME_MEDAL :
                        LOK_AUDIO_MINIGAME_FAIL);
                } else if (game.minigame_kind !=
                               LOK_MINIGAME_NONE &&
                           game.minigame_phase ==
                               LOK_MINIGAME_PHASE_PLAY &&
                           game.minigame_score >
                               minigame_score_before) {
                    lok_audio_play(
                        &audio, LOK_AUDIO_MINIGAME_SCORE);
                }
                if (game.current_room != room_before) {
                    const lok_world_room *next_room =
                        lok_world_room_at(game.current_room);
                    bool echo_after =
                        next_room != NULL &&
                        strcmp(next_room->layer, "echo") == 0;
                    if (echo_after != echo_before)
                        lok_audio_play(
                            &audio,
                            echo_after ? LOK_AUDIO_PHASE_ENTER :
                            LOK_AUDIO_PHASE_RETURN);
                    else if (strcmp(
                                 game.notice,
                                 "BEACON TRANSIT COMPLETE") == 0)
                        lok_audio_play(&audio, LOK_AUDIO_TRANSIT);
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
                    if ((gained &
                         ((uint64_t)LOK_WORLD_FLAG_LEAF_SIGIL |
                          (uint64_t)LOK_WORLD_FLAG_WAVE_SIGIL |
                          (uint64_t)LOK_WORLD_FLAG_PEAK_SIGIL |
                          (uint64_t)LOK_WORLD_FLAG_RAIL_CORE |
                          (uint64_t)LOK_WORLD_FLAG_CROWN_CORE |
                          (uint64_t)LOK_WORLD_FLAG_COMMON_HEARTH_LIT)) != 0u)
                        lok_audio_play(
                            &audio, LOK_AUDIO_BEACON_RESTORED);
                    if ((gained &
                         ((uint64_t)LOK_WORLD_FLAG_COLD_SPARK_CLEARED |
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
                        lok_audio_play(
                            &audio, LOK_AUDIO_OBJECTIVE);
                }
                if (game.sparks > sparks_before)
                    lok_audio_play(&audio, LOK_AUDIO_PICKUP_SPARK);
                if (game.rifle_charge > charge_before)
                    lok_audio_play(&audio, LOK_AUDIO_REFILL);
                if (!dialogue_before && game.dialogue_active)
                    lok_audio_play(&audio, LOK_AUDIO_UI_DIALOGUE);
                if (!shop_before && game.shop_active)
                    lok_audio_play(&audio, LOK_AUDIO_SHOP_OPEN);
                /*
                 * The Field Kit had no sound of its own and borrowed the
                 * generic confirm and cancel, so opening it sounded like
                 * pressing a button in it. Its own cues shipped unwired.
                 */
                {
                    lok_audio_cue queued;
                    while (lok_game_take_cue(&game, &queued))
                        lok_audio_play(&audio, queued);
                }
                {
                    lok_audio_cue footstep;
                    if (lok_game_take_footstep(&game, &footstep))
                        lok_audio_play(&audio, footstep);
                }
                if (!inventory_before && game.inventory_active)
                    lok_audio_play(&audio, LOK_AUDIO_UI_INVENTORY_OPEN);
                if (inventory_before && !game.inventory_active)
                    lok_audio_play(&audio, LOK_AUDIO_UI_INVENTORY_CLOSE);
                if (shop_before && game.shop_active &&
                    strcmp(shop_message_before,
                           game.shop_message) != 0) {
                    lok_audio_play(
                        &audio, game.sparks < sparks_before ?
                        LOK_AUDIO_PURCHASE :
                        LOK_AUDIO_PURCHASE_DENIED);
                }
                if (game.current_room != room_before ||
                    game.minigame_kind != minigame_before ||
                    (game.vitality <= 0) !=
                    (vitality_before <= 0) ||
                    ((game.world_flags ^ flags_before) &
                     (uint64_t)
                     LOK_WORLD_FLAG_COMMON_HEARTH_LIT) != 0u) {
                    (void)lok_audio_set_scene(
                        &audio, lok_music_for_game(&game));
                    lok_audio_set_ambience(
                        &audio, lok_ambience_for_game(&game));
                }
                if (game_started &&
                    (game.current_room != room_before ||
                     game.world_flags != flags_before ||
                     game.story_events != story_before ||
                     game.sparks != sparks_before ||
                     game.circuit_keys != circuit_keys_before ||
                     game.selected_tool != tool_before ||
                     game.canister_slots != canister_slots_before ||
                     memcmp(canisters_before, game.canister_contents,
                            sizeof canisters_before) != 0 ||
                     lok_state_words_differ(
                         cleared_before, game.cleared_rooms,
                         LOK_WORLD_ROOM_WORDS) ||
                     lok_state_words_differ(
                         pickups_before, game.collected_pickups,
                         LOK_WORLD_PICKUP_WORDS) ||
                     lok_state_words_differ(
                         exits_before, game.opened_exits,
                         LOK_WORLD_EXIT_WORDS) ||
                     lok_state_words_differ(
                         inspected_before, game.inspected_exits,
                         LOK_WORLD_EXIT_WORDS) ||
                     memcmp(records_before, game.minigame_records,
                            sizeof records_before) != 0)) {
                    (void)lok_game_save_slot(
                        &game, active_save_slot, NULL, NULL, 0u);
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
                    &renderer, title_has_saves,
                    title_selected_slot, title_message);
            } else if (map_active) {
                lok_render_map(
                    &renderer, &game, map_echo_layer);
            } else if (help_active) {
                lok_render_help(&renderer, &game);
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
        (void)lok_game_save_slot(
            &game, active_save_slot, NULL, NULL, 0u);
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
    if (argc == 3 && strcmp(argv[1], "--title-snapshot") == 0) {
        return lok_ui_snapshot(true, argv[2]);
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
    if (argc == 4 && strcmp(argv[1], "--room-snapshot") == 0) {
        return lok_room_snapshot(argv[2], argv[3]);
    }
    if (argc == 4 &&
        strcmp(argv[1], "--cinematic-snapshot") == 0) {
        return lok_cinematic_snapshot(argv[2], argv[3]);
    }
    lok_print_usage(stderr, argv[0]);
    return 2;
}
