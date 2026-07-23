#include "legend_of_kilix.h"

#include "kilix_game_kit.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void lok_signal_handler(int signal_number)
{
    lok_terminal_emergency_restore();
    _exit(128 + signal_number);
}

static void lok_install_signal_handlers(void)
{
    struct sigaction action;

    (void)memset(&action, 0, sizeof action);
    action.sa_handler = lok_signal_handler;
    (void)sigemptyset(&action.sa_mask);
    (void)sigaction(SIGINT, &action, NULL);
    (void)sigaction(SIGTERM, &action, NULL);
    (void)sigaction(SIGHUP, &action, NULL);
}

static void lok_print_usage(FILE *stream, const char *program)
{
    (void)fprintf(stream,
                  "usage: %s [--help | --smoke-test | --snapshot FILE]\n",
                  program);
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

static void lok_merge_pending_input(lok_input *pending,
                                    const lok_input *current)
{
    pending->move_x = current->move_x;
    pending->move_y = current->move_y;
    pending->attack_pressed = pending->attack_pressed ||
                              current->attack_pressed;
}

static void lok_consume_edge_input(lok_input *input)
{
    input->attack_pressed = false;
}

static int lok_interactive_run(void)
{
    lok_game game;
    lok_renderer renderer;
    lok_input current_input;
    lok_input pending_input;
    kilix_game_clock clock;
    kilix_game_clock_options clock_options;
    bool quit_requested = false;
    bool first_frame = true;
    uint64_t last_presented_step = UINT64_MAX;
    int width;
    int height;

    if (!lok_terminal_start(&width, &height)) {
        (void)fprintf(stderr, "legend-of-kilix: terminal start failed: %s\n",
                      strerror(errno));
        return 1;
    }
    lok_install_signal_handlers();
    if (!lok_renderer_init(&renderer, width, height)) {
        lok_terminal_stop();
        (void)fprintf(
            stderr, "legend-of-kilix: renderer initialization failed%s%s\n",
            lok_renderer_asset_error(&renderer)[0] != '\0' ? ": " : "",
            lok_renderer_asset_error(&renderer));
        return 1;
    }

    lok_game_init(&game);
    (void)memset(&pending_input, 0, sizeof pending_input);
    kilix_game_clock_options_init(&clock_options);
    clock_options.step_ns = KILIX_GAME_NANOSECONDS_PER_SECOND /
                            LOK_SIMULATION_HZ;
    if (!kilix_game_clock_init(&clock, &clock_options)) {
        lok_renderer_destroy(&renderer);
        lok_terminal_stop();
        (void)fprintf(stderr, "legend-of-kilix: clock initialization failed\n");
        return 1;
    }

    while (!quit_requested) {
        kilix_game_frame frame;
        uint32_t step;
        int resized_width;
        int resized_height;
        int64_t now;

        if (!lok_terminal_poll(&current_input, &quit_requested)) {
            break;
        }
        if (current_input.toggle_emitter_pressed) {
            lok_game_toggle_emitter(&game);
        }
        if (current_input.damage_pressed) {
            lok_game_toggle_demo_damage(&game);
        }
        if (current_input.refill_pressed) {
            lok_game_refill(&game);
        }
        lok_merge_pending_input(&pending_input, &current_input);

        now = kilix_game_monotonic_ns();
        frame = kilix_game_clock_advance(&clock, now);
        for (step = 0u; step < frame.steps; ++step) {
            lok_game_update(&game, &pending_input, LOK_TICK_SECONDS);
            lok_consume_edge_input(&pending_input);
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
            game.simulation_tick / 2u != last_presented_step / 2u) {
            const uint8_t *pixels;

            lok_render_frame(&renderer, &game);
            pixels = lok_renderer_pixels(&renderer);
            if (pixels == NULL ||
                !lok_terminal_present(pixels, width, height)) {
                break;
            }
            first_frame = false;
            last_presented_step = game.simulation_tick;
        }

        if (frame.steps == 0u) {
            (void)kilix_game_sleep_until_ns(now + INT64_C(1000000));
        }
    }

    lok_renderer_destroy(&renderer);
    lok_terminal_stop();
    return quit_requested ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc == 1) {
        return lok_interactive_run();
    }
    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        lok_print_usage(stdout, argv[0]);
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--smoke-test") == 0) {
        return lok_headless_run(NULL);
    }
    if (argc == 3 && strcmp(argv[1], "--snapshot") == 0) {
        return lok_headless_run(argv[2]);
    }
    lok_print_usage(stderr, argv[0]);
    return 2;
}
