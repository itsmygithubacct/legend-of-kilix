#ifndef LEGEND_OF_KILIX_DEMO_H
#define LEGEND_OF_KILIX_DEMO_H

/*
 * Attract mode. After the title sits idle, Kilix plays a short tour of
 * showcase rooms on autopilot: a firefight, a settlement, a lair, a guardian
 * and the Echo layer. The demo runs on its own lok_game, never touches a save
 * slot, and its pilot is a pure function of the game state plus its own seed,
 * so the same tour plays out identically every time (--demo-test checks it).
 */

#include "legend_of_kilix.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LOK_DEMO_STAGE_COUNT 6

typedef struct lok_demo {
    bool active;
    size_t stage;
    float stage_time;
    float total_time;
    uint32_t seed;
    float wander_x;
    float wander_y;
    float wander_time;
    float stuck_time;
    float last_x;
    float last_y;
    float attack_cooldown;
    int escape_x;
    int escape_y;
    float escape_time;
    /* Tallies for --demo-test. */
    int defeated;
    int alive_last;
    int stages_entered;
} lok_demo;

/* Prepares the game for the first stage. False if a showcase room is gone. */
bool lok_demo_start(lok_demo *demo, lok_game *game);
/* Starts the tour at a later stage: snapshots of a single showcase room. */
bool lok_demo_start_at(lok_demo *demo, lok_game *game, size_t stage);
/* The pilot's input for this tick. */
void lok_demo_pilot(lok_demo *demo, const lok_game *game, lok_input *input,
                    float seconds);
/* Keeps the demo safe and moves between stages. False once the tour ends. */
bool lok_demo_advance(lok_demo *demo, lok_game *game, float seconds);
const char *lok_demo_stage_room(size_t stage);

#endif
