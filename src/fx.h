#ifndef LEGEND_OF_KILIX_FX_H
#define LEGEND_OF_KILIX_FX_H

/*
 * Presentation-only feedback: particles, floating numbers, hit flashes, the
 * hurt glow, area banners, the boss bar and room slides. It watches the
 * simulation from outside - lok_fx_observe() compares the game before and
 * after a tick - and never writes back, so the campaign stays exactly as
 * deterministic with effects on, off, or absent. Its random numbers come
 * from its own seed for the same reason.
 */

#include "legend_of_kilix.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LOK_FX_MAX_PARTICLES 384
#define LOK_FX_MAX_POPUPS 24
#define LOK_FX_SLIDE_SECONDS 0.36f
#define LOK_FX_FADE_SECONDS 0.42f
#define LOK_FX_BANNER_SECONDS 2.6f

typedef enum lok_particle_kind {
    LOK_PARTICLE_SPARK = 0,  /* fast streak, fades quickly */
    LOK_PARTICLE_EMBER,      /* glowing dot that drifts up */
    LOK_PARTICLE_DUST,       /* soft puff that expands */
    LOK_PARTICLE_GLINT,      /* twinkling cross */
    LOK_PARTICLE_RING,       /* expanding ring */
    LOK_PARTICLE_AMBIENT     /* region weather, screen-wrapped */
} lok_particle_kind;

typedef struct lok_particle {
    float x;
    float y;
    float vx;
    float vy;
    float gravity;
    float life;
    float max_life;
    float size;
    uint32_t color;
    uint8_t kind;
} lok_particle;

typedef struct lok_popup {
    float x;
    float y;
    float life;
    float max_life;
    uint32_t color;
    bool large;
    char text[24];
} lok_popup;

typedef enum lok_transition_kind {
    LOK_TRANSITION_NONE = 0,
    LOK_TRANSITION_SLIDE,
    LOK_TRANSITION_FADE
} lok_transition_kind;

typedef enum lok_ambient_kind {
    LOK_AMBIENT_NONE = 0,
    LOK_AMBIENT_EMBERS,
    LOK_AMBIENT_POLLEN,
    LOK_AMBIENT_MIST,
    LOK_AMBIENT_GRIT,
    LOK_AMBIENT_ASH,
    LOK_AMBIENT_SNOW,
    LOK_AMBIENT_ECHO,
    LOK_AMBIENT_MOTES
} lok_ambient_kind;

typedef struct lok_fx {
    lok_particle particles[LOK_FX_MAX_PARTICLES];
    size_t particle_count;
    lok_popup popups[LOK_FX_MAX_POPUPS];
    size_t popup_count;
    uint32_t seed;
    float time;

    float hurt_glow;
    float white_flash;
    float enemy_flash[LOK_MAX_ROOM_ENEMIES];
    float pickup_flash;

    float banner_timer;
    char banner_title[48];
    char banner_subtitle[48];

    bool boss_present;
    float boss_alpha;
    float boss_ratio;
    float boss_ratio_lag;
    int boss_phase;
    char boss_name[48];

    float vitality_lag;
    float knockout_time;
    int knockout_spark_loss;

    /* Room transition. The renderer owns the frame copies; fx owns timing. */
    lok_transition_kind transition;
    bool transition_pending;
    float transition_time;
    float transition_total;
    int transition_dx;
    int transition_dy;

    lok_ambient_kind ambient;
    float ambient_accumulator;
    size_t ambient_room;

    /* Settings mirrored in by the shell. */
    bool reduced_motion;
    bool damage_numbers;
    bool flashes;
} lok_fx;

void lok_fx_init(lok_fx *fx, uint32_t seed);
/* Forget everything tied to a room or a session (load, title, demo). */
void lok_fx_reset(lok_fx *fx, const lok_game *game);
void lok_fx_observe(lok_fx *fx, const lok_game *before,
                    const lok_game *after);
void lok_fx_update(lok_fx *fx, const lok_game *game, float seconds);
bool lok_fx_transition_active(const lok_fx *fx);
/* 0 at the start of a transition, 1 at its end. */
float lok_fx_transition_progress(const lok_fx *fx);

void lok_fx_burst(lok_fx *fx, lok_particle_kind kind, float x, float y,
                  int count, float speed, float life, uint32_t color);
void lok_fx_popup(lok_fx *fx, float x, float y, const char *text,
                  uint32_t color, bool large);
lok_ambient_kind lok_fx_ambient_for_room(const lok_world_room *room);

#endif
