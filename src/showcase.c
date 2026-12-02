/*
 * Headless views of the front end: sample screens for snapshots and the
 * layout check, the attract-demo test, and the deterministic self-test.
 * Nothing here touches the terminal, the audio device or a save file.
 */
#include "showcase.h"

#include "demo.h"
#include "fx.h"
#include "settings.h"
#include "shell.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const lok_showcase_names[] = {
    "title", "slots", "new", "settings", "controls", "records",
    "pause", "confirm", "play", "town", "lair", "boss", "echo", "demo",
};

size_t lok_showcase_count(void)
{
    return sizeof lok_showcase_names / sizeof lok_showcase_names[0];
}

const char *lok_showcase_name(size_t index)
{
    return index < lok_showcase_count() ? lok_showcase_names[index] : NULL;
}

static void lok_showcase_progress(lok_game *game, int depth)
{
    lok_game_init(game);
    game->world_flags |= (uint64_t)LOK_WORLD_FLAG_SALVAGED_RIFLE |
                         (uint64_t)LOK_WORLD_FLAG_ECHO_SCANNER |
                         (uint64_t)LOK_WORLD_FLAG_COLD_SPARK_CLEARED |
                         (uint64_t)LOK_WORLD_FLAG_CINDER_CHARGES;
    game->maximum_vitality = 7;
    game->vitality = 5;
    game->sparks = 86;
    game->play_time_ticks = (uint64_t)LOK_SIMULATION_HZ * 60u * 47u;
    game->minigame_records[0] = 31u;
    if (depth > 1) {
        game->world_flags |= (uint64_t)LOK_WORLD_FLAG_BEAM_EMITTER |
                             (uint64_t)LOK_WORLD_FLAG_FORGE_PAWS |
                             (uint64_t)LOK_WORLD_FLAG_MAGLINE |
                             (uint64_t)LOK_WORLD_FLAG_LEAF_SIGIL |
                             (uint64_t)LOK_WORLD_FLAG_WAVE_SIGIL |
                             (uint64_t)LOK_WORLD_FLAG_HEARTH_PRISM;
        game->beam_emitter_unlocked = true;
        game->maximum_vitality = 11;
        game->vitality = 9;
        game->sparks = 412;
        game->play_time_ticks = (uint64_t)LOK_SIMULATION_HZ * 60u * 312u;
        game->minigame_records[1] = 8u;
        game->minigame_records[2] = 126u;
    }
    {
        size_t room;
        size_t limit = depth > 1 ? 120u : 24u;
        for (room = 0u; room < lok_world_room_count && room < limit; ++room)
            (void)lok_game_enter_room(game, room, 256.0f, 200.0f);
        room = lok_world_find_room(depth > 1 ? "glassgrass-plain" :
                                               "charcoal-orchard");
        if (room != SIZE_MAX)
            (void)lok_game_enter_room(game, room, 256.0f, 200.0f);
    }
}

void lok_showcase_shell(lok_shell *shell, lok_settings *settings)
{
    lok_game sample;
    lok_shell_init(shell);
    lok_settings_defaults(settings);
    lok_showcase_progress(&sample, 1);
    lok_slot_summary_from_game(&shell->slots[0], &sample);
    lok_showcase_progress(&sample, 2);
    lok_slot_summary_from_game(&shell->slots[2], &sample);
    (void)memset(&shell->slots[1], 0, sizeof shell->slots[1]);
    shell->last_slot = 3u;
    shell->cinematics_seen = 7;
    shell->cinematics_total = 11;
    shell->clock = 3.25f;
    lok_shell_open_title(shell);
}

static bool lok_showcase_run_demo(lok_renderer *renderer, lok_fx *fx,
                                  lok_game *game, size_t stage,
                                  float seconds, bool overlay)
{
    lok_demo demo;
    int ticks;
    int tick;
    {
        /* LOK_SHOWCASE_SECONDS picks another moment, for framing shots. */
        const char *override = getenv("LOK_SHOWCASE_SECONDS");
        if (override != NULL && override[0] != '\0') {
            float parsed = strtof(override, NULL);
            if (parsed > 0.0f && parsed < 120.0f) seconds = parsed;
        }
    }
    ticks = (int)(seconds * (float)LOK_SIMULATION_HZ);
    if (!lok_demo_start_at(&demo, game, stage)) return false;
    lok_fx_init(fx, UINT32_C(0x51ed270b));
    fx->reduced_motion = false;
    fx->damage_numbers = true;
    fx->flashes = true;
    lok_fx_reset(fx, game);
    for (tick = 0; tick < ticks; ++tick) {
        lok_input pilot;
        lok_game before = *game;
        if (!lok_fx_transition_active(fx)) {
            lok_demo_pilot(&demo, game, &pilot, LOK_TICK_SECONDS);
            lok_game_update(game, &pilot, LOK_TICK_SECONDS);
            lok_fx_observe(fx, &before, game);
            {
                lok_audio_cue cue;
                while (lok_game_take_cue(game, &cue)) {
                }
                (void)lok_game_take_footstep(game, &cue);
            }
            /* Stay in the showcase room: no stage advance here. */
            game->vitality = game->maximum_vitality;
            game->knockout_timer = 0.0f;
            game->dialogue_active = false;
        }
        lok_fx_update(fx, game, LOK_TICK_SECONDS);
    }
    renderer->fx = fx;
    renderer->demo_overlay = overlay;
    renderer->demo_time = seconds;
    renderer->hit_count = 0u;
    lok_render_frame(renderer, game);
    return true;
}

bool lok_showcase_render(lok_renderer *renderer, const char *name)
{
    static lok_shell shell;
    static lok_settings settings;
    static lok_game game;
    static lok_fx fx;
    if (renderer == NULL || name == NULL) return false;
    lok_showcase_shell(&shell, &settings);
    lok_fx_init(&fx, UINT32_C(0x51ed270b));
    renderer->fx = &fx;
    renderer->demo_overlay = false;
    renderer->ui_time = shell.clock;
    lok_render_options_from_settings(&renderer->options, &settings);
    if (strcmp(name, "play") == 0)
        return lok_showcase_run_demo(renderer, &fx, &game, 2u, 3.4f, false);
    if (strcmp(name, "town") == 0)
        return lok_showcase_run_demo(renderer, &fx, &game, 1u, 2.0f, false);
    if (strcmp(name, "lair") == 0)
        return lok_showcase_run_demo(renderer, &fx, &game, 3u, 3.0f, false);
    if (strcmp(name, "boss") == 0)
        return lok_showcase_run_demo(renderer, &fx, &game, 4u, 5.5f, false);
    if (strcmp(name, "echo") == 0)
        return lok_showcase_run_demo(renderer, &fx, &game, 5u, 3.0f, false);
    if (strcmp(name, "demo") == 0)
        return lok_showcase_run_demo(renderer, &fx, &game, 0u, 2.4f, true);

    lok_showcase_progress(&game, 2);
    if (strcmp(name, "title") == 0) {
        lok_render_shell(renderer, &shell, &settings, NULL);
    } else if (strcmp(name, "slots") == 0 || strcmp(name, "new") == 0) {
        lok_menu_input input;
        lok_menu_input_clear(&input);
        shell.title_cursor = strcmp(name, "new") == 0 ?
                             (int)LOK_TITLE_NEW_GAME :
                             (int)LOK_TITLE_LOAD_GAME;
        input.confirm = true;
        (void)lok_shell_handle(&shell, &settings, &input);
        shell.slot_cursor = strcmp(name, "new") == 0 ? 1 : 2;
        lok_render_shell(renderer, &shell, &settings, NULL);
    } else if (strcmp(name, "settings") == 0) {
        shell.screen = LOK_SHELL_SETTINGS;
        shell.back_screen = LOK_SHELL_TITLE;
        shell.settings_cursor = (int)LOK_SETTING_DIFFICULTY;
        lok_render_shell(renderer, &shell, &settings, NULL);
    } else if (strcmp(name, "controls") == 0) {
        lok_shell_open_controls(&shell, LOK_SHELL_TITLE);
        lok_render_shell(renderer, &shell, &settings, NULL);
    } else if (strcmp(name, "records") == 0) {
        shell.screen = LOK_SHELL_RECORDS;
        shell.back_screen = LOK_SHELL_TITLE;
        lok_render_shell(renderer, &shell, &settings, NULL);
    } else if (strcmp(name, "pause") == 0) {
        lok_shell_open_pause(&shell);
        lok_render_shell(renderer, &shell, &settings, &game);
    } else if (strcmp(name, "confirm") == 0) {
        lok_menu_input input;
        lok_shell_open_pause(&shell);
        shell.pause_cursor = (int)LOK_PAUSE_QUIT_TITLE;
        lok_menu_input_clear(&input);
        input.confirm = true;
        (void)lok_shell_handle(&shell, &settings, &input);
        lok_render_shell(renderer, &shell, &settings, &game);
    } else {
        return false;
    }
    return true;
}

static int lok_showcase_size(int *width, int *height)
{
    const char *spec = getenv("LOK_SNAPSHOT_SIZE");
    *width = 1280;
    *height = 800;
    if (spec != NULL && spec[0] != '\0') {
        int w;
        int h;
        if (sscanf(spec, "%dx%d", &w, &h) == 2 && w >= 320 && h >= 200 &&
            w <= 7680 && h <= 4320) {
            *width = w;
            *height = h;
        }
    }
    return 0;
}

int lok_showcase_snapshot(const char *name, const char *path)
{
    lok_renderer renderer;
    int width;
    int height;
    uint64_t hash;
    (void)lok_showcase_size(&width, &height);
    if (!lok_renderer_init(&renderer, width, height)) {
        (void)fprintf(stderr, "legend-of-kilix: renderer initialization "
                              "failed%s%s\n",
                      lok_renderer_asset_error(&renderer)[0] != '\0' ?
                      ": " : "", lok_renderer_asset_error(&renderer));
        return 1;
    }
    if (!lok_showcase_render(&renderer, name)) {
        size_t index;
        (void)fprintf(stderr, "legend-of-kilix: unknown screen %s; one of:",
                      name);
        for (index = 0u; index < lok_showcase_count(); ++index)
            (void)fprintf(stderr, " %s", lok_showcase_name(index));
        (void)fprintf(stderr, "\n");
        lok_renderer_destroy(&renderer);
        return 1;
    }
    hash = lok_renderer_hash(&renderer);
    if (!lok_renderer_write_ppm(&renderer, path)) {
        (void)fprintf(stderr, "legend-of-kilix: could not write %s: %s\n",
                      path, strerror(errno));
        lok_renderer_destroy(&renderer);
        return 1;
    }
    (void)printf("PASS: screen=%s %dx%d frame_hash=%016llx snapshot=%s\n",
                 name, width, height, (unsigned long long)hash, path);
    lok_renderer_destroy(&renderer);
    return hash == 0u ? 1 : 0;
}

/* ------------------------------------------------------------------ */
/* Attract demo test                                                    */
/* ------------------------------------------------------------------ */

static uint64_t lok_fnv(uint64_t hash, const void *data, size_t size)
{
    const unsigned char *bytes = data;
    size_t index;
    for (index = 0u; index < size; ++index) {
        hash ^= bytes[index];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

typedef struct lok_tour_result {
    uint64_t hash;
    int defeated;
    int stages;
    int attacks;
    int particles_peak;
    int popups_seen;
    float seconds;
    size_t rooms[LOK_DEMO_STAGE_COUNT];
} lok_tour_result;

static void lok_showcase_tour(lok_tour_result *result)
{
    static lok_game game;
    static lok_fx fx;
    lok_demo demo;
    uint64_t hash = UINT64_C(1469598103934665603);
    int tick = 0;
    (void)memset(result, 0, sizeof *result);
    if (!lok_demo_start(&demo, &game)) return;
    lok_fx_init(&fx, UINT32_C(0x51ed270b));
    lok_fx_reset(&fx, &game);
    result->rooms[0] = game.current_room;
    while (demo.active && tick < LOK_SIMULATION_HZ * 120) {
        lok_input pilot;
        lok_game before = game;
        if (!lok_fx_transition_active(&fx)) {
            size_t stage = demo.stage;
            lok_demo_pilot(&demo, &game, &pilot, LOK_TICK_SECONDS);
            if (pilot.attack_pressed) result->attacks += 1;
            lok_game_update(&game, &pilot, LOK_TICK_SECONDS);
            lok_fx_observe(&fx, &before, &game);
            {
                lok_audio_cue cue;
                while (lok_game_take_cue(&game, &cue)) {
                }
                (void)lok_game_take_footstep(&game, &cue);
            }
            if (!lok_demo_advance(&demo, &game, LOK_TICK_SECONDS)) break;
            if (demo.stage != stage && demo.stage < LOK_DEMO_STAGE_COUNT)
                result->rooms[demo.stage] = game.current_room;
        }
        lok_fx_update(&fx, &game, LOK_TICK_SECONDS);
        if ((int)fx.particle_count > result->particles_peak)
            result->particles_peak = (int)fx.particle_count;
        if (fx.popup_count > 0u) result->popups_seen += 1;
        hash = lok_fnv(hash, &game.player_x, sizeof game.player_x);
        hash = lok_fnv(hash, &game.player_y, sizeof game.player_y);
        hash = lok_fnv(hash, &game.current_room, sizeof game.current_room);
        hash = lok_fnv(hash, &fx.particle_count, sizeof fx.particle_count);
        tick += 1;
    }
    result->hash = hash;
    result->defeated = demo.defeated;
    result->stages = demo.stages_entered;
    result->seconds = (float)tick / (float)LOK_SIMULATION_HZ;
}

int lok_showcase_demo_test(void)
{
    static lok_tour_result first;
    static lok_tour_result second;
    size_t stage;
    int failures = 0;
    lok_showcase_tour(&first);
    lok_showcase_tour(&second);
    if (first.hash != second.hash) {
        (void)printf("FAIL: demo tour is not deterministic "
                     "(%016llx vs %016llx)\n",
                     (unsigned long long)first.hash,
                     (unsigned long long)second.hash);
        failures += 1;
    }
    if (first.stages != LOK_DEMO_STAGE_COUNT) {
        (void)printf("FAIL: demo entered %d of %d showcase rooms\n",
                     first.stages, LOK_DEMO_STAGE_COUNT);
        failures += 1;
    }
    for (stage = 0u; stage < LOK_DEMO_STAGE_COUNT; ++stage) {
        size_t expected = lok_world_find_room(lok_demo_stage_room(stage));
        if (first.rooms[stage] != expected) {
            (void)printf("FAIL: demo stage %zu is not in %s\n", stage,
                         lok_demo_stage_room(stage));
            failures += 1;
        }
    }
    if (first.defeated < 3) {
        (void)printf("FAIL: the demo pilot only defeated %d enemies\n",
                     first.defeated);
        failures += 1;
    }
    if (first.attacks < 20 || first.particles_peak < 20 ||
        first.popups_seen == 0) {
        (void)printf("FAIL: the demo shows too little action (attacks=%d "
                     "particles=%d popups=%d)\n", first.attacks,
                     first.particles_peak, first.popups_seen);
        failures += 1;
    }
    if (failures != 0) return 1;
    (void)printf("PASS: demo tour %.1fs stages=%d defeated=%d attacks=%d "
                 "particle_peak=%d hash=%016llx\n", (double)first.seconds,
                 first.stages, first.defeated, first.attacks,
                 first.particles_peak, (unsigned long long)first.hash);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Self-test: every front-end path, twice, byte for byte               */
/* ------------------------------------------------------------------ */

static uint64_t lok_showcase_pass(int *screens)
{
    lok_renderer renderer;
    uint64_t hash = UINT64_C(1469598103934665603);
    size_t index;
    *screens = 0;
    if (!lok_renderer_init(&renderer, 960, 600)) return 0u;
    for (index = 0u; index < lok_showcase_count(); ++index) {
        uint64_t frame;
        if (!lok_showcase_render(&renderer, lok_showcase_name(index))) {
            lok_renderer_destroy(&renderer);
            return 0u;
        }
        frame = lok_renderer_hash(&renderer);
        hash = lok_fnv(hash, &frame, sizeof frame);
        *screens += 1;
    }
    lok_renderer_destroy(&renderer);
    return hash;
}

int lok_showcase_selftest(void)
{
    int screens_a = 0;
    int screens_b = 0;
    uint64_t first = lok_showcase_pass(&screens_a);
    uint64_t second = lok_showcase_pass(&screens_b);
    if (first == 0u || first != second || screens_a != screens_b) {
        (void)printf("FAIL: selftest frames differ between runs "
                     "(%016llx vs %016llx)\n", (unsigned long long)first,
                     (unsigned long long)second);
        return 1;
    }
    if (lok_showcase_demo_test() != 0) return 1;
    (void)printf("PASS: selftest screens=%d frames_hash=%016llx\n",
                 screens_a, (unsigned long long)first);
    return 0;
}
