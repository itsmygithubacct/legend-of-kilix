#include "fx.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static uint32_t lok_fx_next(lok_fx *fx)
{
    /* xorshift32: small, fast, and independent of the simulation. */
    uint32_t value = fx->seed != 0u ? fx->seed : UINT32_C(0x9e3779b9);
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    fx->seed = value;
    return value;
}

static float lok_fx_unit(lok_fx *fx)
{
    return (float)(lok_fx_next(fx) >> 8) / 16777216.0f;
}

static float lok_fx_range(lok_fx *fx, float low, float high)
{
    return low + (high - low) * lok_fx_unit(fx);
}

void lok_fx_init(lok_fx *fx, uint32_t seed)
{
    if (fx == NULL) return;
    (void)memset(fx, 0, sizeof *fx);
    fx->seed = seed != 0u ? seed : UINT32_C(0x2545f491);
    fx->damage_numbers = true;
    fx->flashes = true;
    fx->ambient_room = SIZE_MAX;
}

void lok_fx_reset(lok_fx *fx, const lok_game *game)
{
    uint32_t seed;
    bool reduced;
    bool numbers;
    bool flashes;
    if (fx == NULL) return;
    seed = fx->seed;
    reduced = fx->reduced_motion;
    numbers = fx->damage_numbers;
    flashes = fx->flashes;
    lok_fx_init(fx, seed);
    fx->reduced_motion = reduced;
    fx->damage_numbers = numbers;
    fx->flashes = flashes;
    if (game != NULL) fx->vitality_lag = (float)game->vitality;
}

static lok_particle *lok_fx_spawn(lok_fx *fx)
{
    if (fx->particle_count >= LOK_FX_MAX_PARTICLES) {
        /* Recycle the oldest so a big burst never silently drops. */
        (void)memmove(&fx->particles[0], &fx->particles[1],
                      (LOK_FX_MAX_PARTICLES - 1u) * sizeof fx->particles[0]);
        fx->particle_count = LOK_FX_MAX_PARTICLES - 1u;
    }
    (void)memset(&fx->particles[fx->particle_count], 0,
                 sizeof fx->particles[0]);
    return &fx->particles[fx->particle_count++];
}

void lok_fx_burst(lok_fx *fx, lok_particle_kind kind, float x, float y,
                  int count, float speed, float life, uint32_t color)
{
    int index;
    if (fx == NULL || count <= 0) return;
    if (fx->reduced_motion && kind != LOK_PARTICLE_RING)
        count = (count + 2) / 3;
    for (index = 0; index < count; ++index) {
        lok_particle *particle = lok_fx_spawn(fx);
        float angle = lok_fx_range(fx, 0.0f, 6.2831853f);
        float magnitude = speed * lok_fx_range(fx, 0.35f, 1.0f);
        particle->kind = (uint8_t)kind;
        particle->x = x + lok_fx_range(fx, -3.0f, 3.0f);
        particle->y = y + lok_fx_range(fx, -3.0f, 3.0f);
        particle->vx = cosf(angle) * magnitude;
        particle->vy = sinf(angle) * magnitude;
        particle->max_life = life * lok_fx_range(fx, 0.6f, 1.0f);
        particle->life = particle->max_life;
        particle->color = color;
        switch (kind) {
        case LOK_PARTICLE_SPARK:
            particle->size = lok_fx_range(fx, 1.5f, 2.5f);
            particle->gravity = 220.0f;
            particle->vy -= speed * 0.35f;
            break;
        case LOK_PARTICLE_EMBER:
            particle->size = lok_fx_range(fx, 1.5f, 3.0f);
            particle->gravity = -40.0f;
            break;
        case LOK_PARTICLE_DUST:
            particle->size = lok_fx_range(fx, 3.0f, 5.0f);
            particle->vy *= 0.4f;
            break;
        case LOK_PARTICLE_GLINT:
            particle->size = lok_fx_range(fx, 2.0f, 4.0f);
            particle->gravity = -20.0f;
            break;
        case LOK_PARTICLE_RING:
            particle->x = x;
            particle->y = y;
            particle->vx = 0.0f;
            particle->vy = 0.0f;
            particle->size = speed;
            particle->max_life = life;
            particle->life = life;
            index = count; /* one ring per call */
            break;
        case LOK_PARTICLE_AMBIENT:
        default:
            particle->size = 1.5f;
            break;
        }
    }
}

void lok_fx_popup(lok_fx *fx, float x, float y, const char *text,
                  uint32_t color, bool large)
{
    lok_popup *popup;
    if (fx == NULL || text == NULL || text[0] == '\0') return;
    if (fx->popup_count >= LOK_FX_MAX_POPUPS) {
        (void)memmove(&fx->popups[0], &fx->popups[1],
                      (LOK_FX_MAX_POPUPS - 1u) * sizeof fx->popups[0]);
        fx->popup_count = LOK_FX_MAX_POPUPS - 1u;
    }
    popup = &fx->popups[fx->popup_count++];
    (void)memset(popup, 0, sizeof *popup);
    popup->x = x;
    popup->y = y;
    popup->max_life = large ? 1.6f : 0.9f;
    popup->life = popup->max_life;
    popup->color = color;
    popup->large = large;
    (void)snprintf(popup->text, sizeof popup->text, "%s", text);
}

lok_ambient_kind lok_fx_ambient_for_room(const lok_world_room *room)
{
    if (room == NULL) return LOK_AMBIENT_NONE;
    if (room->layer != NULL && strcmp(room->layer, "echo") == 0)
        return LOK_AMBIENT_ECHO;
    if (room->kind == LOK_WORLD_LAIR || room->kind == LOK_WORLD_CAVE)
        return LOK_AMBIENT_MOTES;
    if (room->kind == LOK_WORLD_SETTLEMENT) return LOK_AMBIENT_EMBERS;
    if (room->region == NULL) return LOK_AMBIENT_NONE;
    if (strcmp(room->region, "embercross-basin") == 0)
        return LOK_AMBIENT_EMBERS;
    if (strcmp(room->region, "sootbloom-canopy") == 0)
        return LOK_AMBIENT_POLLEN;
    if (strcmp(room->region, "copperwash-delta") == 0)
        return LOK_AMBIENT_MIST;
    if (strcmp(room->region, "glasswind-mesa") == 0)
        return LOK_AMBIENT_GRIT;
    if (strcmp(room->region, "cinderrail-barrens") == 0)
        return LOK_AMBIENT_ASH;
    if (strcmp(room->region, "frostline-crown") == 0)
        return LOK_AMBIENT_SNOW;
    return LOK_AMBIENT_NONE;
}

static void lok_fx_pretty(const char *identifier, char *output,
                          size_t output_size)
{
    size_t index = 0u;
    if (output == NULL || output_size == 0u) return;
    if (identifier == NULL) {
        output[0] = '\0';
        return;
    }
    while (identifier[index] != '\0' && index + 1u < output_size) {
        char byte = identifier[index];
        output[index] = byte == '-' ? ' ' :
                        (byte >= 'a' && byte <= 'z' ?
                         (char)(byte - 'a' + 'A') : byte);
        ++index;
    }
    output[index] = '\0';
}

/* The banner shows when the player crosses into a different named area. */
static void lok_fx_area_key(const lok_world_room *room, char *key,
                            size_t key_size)
{
    if (room == NULL) {
        key[0] = '\0';
        return;
    }
    if (room->site != NULL && room->site[0] != '\0')
        (void)snprintf(key, key_size, "site:%s", room->site);
    else if (room->kind == LOK_WORLD_SETTLEMENT ||
             room->kind == LOK_WORLD_CAVE)
        (void)snprintf(key, key_size, "room:%s", room->id);
    else
        (void)snprintf(key, key_size, "%s:%s",
                       room->layer != NULL ? room->layer : "",
                       room->region != NULL ? room->region : "");
}

static void lok_fx_area_banner(lok_fx *fx, const lok_world_room *room)
{
    bool echo = room->layer != NULL && strcmp(room->layer, "echo") == 0;
    char region[48];
    lok_fx_pretty(room->region, region, sizeof region);
    if (room->site != NULL && room->site[0] != '\0') {
        lok_fx_pretty(room->site, fx->banner_title,
                      sizeof fx->banner_title);
        (void)snprintf(fx->banner_subtitle, sizeof fx->banner_subtitle,
                       "%s%s", echo ? "ECHO  " : "", region);
    } else if (room->kind == LOK_WORLD_SETTLEMENT ||
               room->kind == LOK_WORLD_CAVE) {
        lok_world_room_display_name(room, fx->banner_title,
                                    sizeof fx->banner_title);
        (void)snprintf(fx->banner_subtitle, sizeof fx->banner_subtitle,
                       "%s", region);
    } else {
        (void)snprintf(fx->banner_title, sizeof fx->banner_title, "%s",
                       region);
        (void)snprintf(fx->banner_subtitle, sizeof fx->banner_subtitle,
                       "%s", echo ? "THE ECHO LAYER" : "HEARTHSIDE");
    }
    fx->banner_timer = LOK_FX_BANNER_SECONDS;
}

static void lok_fx_track_boss(lok_fx *fx, const lok_game *game,
                              bool snap)
{
    size_t index;
    fx->boss_present = false;
    for (index = 0u; index < game->enemy_count; ++index) {
        const lok_enemy *enemy = &game->enemies[index];
        if (!enemy->boss) continue;
        if (enemy->alive) {
            const char *title =
                lok_game_boss_title(enemy->boss_atlas_index);
            const char *dash = strstr(title, " - ");
            size_t length = dash != NULL ? (size_t)(dash - title) :
                                           strlen(title);
            if (length >= sizeof fx->boss_name)
                length = sizeof fx->boss_name - 1u;
            (void)memcpy(fx->boss_name, title, length);
            fx->boss_name[length] = '\0';
            fx->boss_present = true;
            fx->boss_phase = enemy->boss_phase;
            fx->boss_ratio = enemy->maximum_vitality > 0 ?
                             (float)enemy->vitality /
                             (float)enemy->maximum_vitality : 0.0f;
            if (snap) fx->boss_ratio_lag = fx->boss_ratio;
        } else {
            fx->boss_ratio = 0.0f;
        }
        return;
    }
}

static bool lok_fx_rooms_adjacent(size_t from, size_t to,
                                  lok_world_direction *direction)
{
    const lok_world_room *room = lok_world_room_at(from);
    size_t index;
    if (room == NULL) return false;
    for (index = 0u; index < room->exit_count; ++index) {
        if (room->exits[index].target_room == to) {
            if (direction != NULL) *direction = room->exits[index].direction;
            return true;
        }
    }
    return false;
}

static void lok_fx_begin_transition(lok_fx *fx, const lok_game *before,
                                    const lok_game *after)
{
    lok_world_direction direction = LOK_WORLD_NORTH;
    const lok_world_room *from = lok_world_room_at(before->current_room);
    const lok_world_room *to = lok_world_room_at(after->current_room);
    bool same_layer = from != NULL && to != NULL && from->layer != NULL &&
                      to->layer != NULL &&
                      strcmp(from->layer, to->layer) == 0;
    bool edge = before->player_x <= 56.0f ||
                before->player_x >= (float)LOK_ROOM_WIDTH - 56.0f ||
                before->player_y <= 56.0f ||
                before->player_y >= (float)LOK_ROOM_HEIGHT - 56.0f;
    fx->transition_dx = 0;
    fx->transition_dy = 0;
    if (same_layer && edge &&
        lok_fx_rooms_adjacent(before->current_room, after->current_room,
                              &direction) &&
        !fx->reduced_motion) {
        fx->transition = LOK_TRANSITION_SLIDE;
        fx->transition_total = LOK_FX_SLIDE_SECONDS;
        switch (direction) {
        case LOK_WORLD_NORTH: fx->transition_dy = -1; break;
        case LOK_WORLD_SOUTH: fx->transition_dy = 1; break;
        case LOK_WORLD_WEST: fx->transition_dx = -1; break;
        case LOK_WORLD_EAST:
        default: fx->transition_dx = 1; break;
        }
    } else {
        fx->transition = LOK_TRANSITION_FADE;
        fx->transition_total = fx->reduced_motion ?
                               0.22f : LOK_FX_FADE_SECONDS;
    }
    fx->transition_time = 0.0f;
    fx->transition_pending = true;
}

static uint64_t lok_fx_bits_gained(const uint64_t *before,
                                   const uint64_t *after, size_t words,
                                   size_t *first)
{
    size_t index;
    for (index = 0u; index < words; ++index) {
        uint64_t gained = after[index] & ~before[index];
        if (gained != 0u) {
            unsigned int bit = 0u;
            while ((gained & (UINT64_C(1) << bit)) == 0u) ++bit;
            if (first != NULL) *first = index * 64u + bit;
            return gained;
        }
    }
    return 0u;
}

void lok_fx_observe(lok_fx *fx, const lok_game *before,
                    const lok_game *after)
{
    size_t index;
    char text[24];
    if (fx == NULL || before == NULL || after == NULL) return;

    if (after->current_room != before->current_room) {
        const lok_world_room *from = lok_world_room_at(before->current_room);
        const lok_world_room *to = lok_world_room_at(after->current_room);
        char before_key[96];
        char after_key[96];
        lok_fx_begin_transition(fx, before, after);
        /* Room-bound effects do not follow the player through a door. */
        fx->particle_count = 0u;
        fx->popup_count = 0u;
        (void)memset(fx->enemy_flash, 0, sizeof fx->enemy_flash);
        lok_fx_area_key(from, before_key, sizeof before_key);
        lok_fx_area_key(to, after_key, sizeof after_key);
        if (to != NULL && strcmp(before_key, after_key) != 0)
            lok_fx_area_banner(fx, to);
        lok_fx_track_boss(fx, after, true);
        fx->boss_alpha = 0.0f;
        return;
    }

    for (index = 0u; index < after->enemy_count &&
                     index < before->enemy_count; ++index) {
        const lok_enemy *was = &before->enemies[index];
        const lok_enemy *now = &after->enemies[index];
        int lost = was->vitality - now->vitality;
        if (!was->alive || lost <= 0) continue;
        {
            bool laser = after->laser.active || before->laser.active ||
                         after->last_attack == LOK_ATTACK_LASER;
            uint32_t color = laser ? UINT32_C(0x7ff3ff) :
                                     UINT32_C(0xffb347);
            float y = now->y - (now->boss ? 70.0f : 26.0f);
            lok_fx_burst(fx, LOK_PARTICLE_SPARK, now->x, y,
                         now->boss ? 16 : 10, 150.0f, 0.38f, color);
            if (index < LOK_MAX_ROOM_ENEMIES && fx->flashes)
                fx->enemy_flash[index] = 0.14f;
            if (fx->damage_numbers) {
                (void)snprintf(text, sizeof text, "%d", lost);
                lok_fx_popup(fx, now->x + lok_fx_range(fx, -6.0f, 6.0f),
                             y - 14.0f, text,
                             laser ? UINT32_C(0x9ff8ff) :
                                     UINT32_C(0xffe0a0),
                             now->boss);
            }
        }
        if (!now->alive) {
            float y = now->y - (now->boss ? 60.0f : 20.0f);
            lok_fx_burst(fx, LOK_PARTICLE_EMBER, now->x, y,
                         now->boss ? 60 : 22, now->boss ? 160.0f : 90.0f,
                         now->boss ? 1.6f : 0.9f, UINT32_C(0xff8b2f));
            lok_fx_burst(fx, LOK_PARTICLE_DUST, now->x, now->y - 8.0f,
                         now->boss ? 18 : 8, 40.0f, 0.7f,
                         UINT32_C(0x5b4a44));
            lok_fx_burst(fx, LOK_PARTICLE_RING, now->x, y, 1,
                         now->boss ? 120.0f : 46.0f, 0.45f,
                         UINT32_C(0xffd37a));
        }
    }

    if (!before->encounter_cleared && after->encounter_cleared) {
        const lok_world_room *room = lok_world_room_at(after->current_room);
        bool boss = room != NULL && room->boss;
        if (boss) {
            if (fx->flashes) fx->white_flash = 0.85f;
            lok_fx_popup(fx, (float)LOK_ROOM_WIDTH * 0.5f,
                         (float)LOK_ROOM_HEIGHT * 0.38f,
                         "GUARDIAN DOWN", UINT32_C(0xffd37a), true);
        } else {
            lok_fx_popup(fx, after->player_x, after->player_y - 80.0f,
                         "CLEAR", UINT32_C(0x69f7b2), true);
        }
        lok_fx_burst(fx, LOK_PARTICLE_RING, after->player_x,
                     after->player_y - 24.0f, 1, 140.0f, 0.6f,
                     UINT32_C(0x69f7b2));
    }

    if (after->vitality < before->vitality) {
        int lost = before->vitality - after->vitality;
        fx->hurt_glow = 1.0f;
        lok_fx_burst(fx, LOK_PARTICLE_SPARK, after->player_x,
                     after->player_y - 30.0f, 12, 140.0f, 0.4f,
                     UINT32_C(0xff5a4a));
        if (fx->damage_numbers) {
            (void)snprintf(text, sizeof text, "-%d", lost);
            lok_fx_popup(fx, after->player_x, after->player_y - 66.0f,
                         text, UINT32_C(0xff6f61), false);
        }
    } else if (after->vitality > before->vitality &&
               before->vitality > 0) {
        (void)snprintf(text, sizeof text, "+%d",
                       after->vitality - before->vitality);
        lok_fx_popup(fx, after->player_x, after->player_y - 66.0f, text,
                     UINT32_C(0x7dff9a), false);
        lok_fx_burst(fx, LOK_PARTICLE_GLINT, after->player_x,
                     after->player_y - 30.0f, 8, 50.0f, 0.7f,
                     UINT32_C(0x7dff9a));
    }

    if (after->sparks > before->sparks) {
        (void)snprintf(text, sizeof text, "+%d",
                       after->sparks - before->sparks);
        lok_fx_popup(fx, after->player_x + 18.0f, after->player_y - 58.0f,
                     text, UINT32_C(0xffd37a), false);
    }

    {
        size_t pickup_state = SIZE_MAX;
        if (lok_fx_bits_gained(before->collected_pickups,
                               after->collected_pickups,
                               LOK_WORLD_PICKUP_WORDS, &pickup_state) !=
            0u) {
            const lok_world_room *room =
                lok_world_room_at(after->current_room);
            float x = after->player_x;
            float y = after->player_y - 24.0f;
            if (room != NULL) {
                size_t pickup;
                for (pickup = 0u; pickup < room->pickup_count; ++pickup) {
                    if (room->pickups[pickup].state_index == pickup_state) {
                        x = room->pickups[pickup].x;
                        y = room->pickups[pickup].y - 16.0f;
                    }
                }
            }
            lok_fx_burst(fx, LOK_PARTICLE_GLINT, x, y, 14, 80.0f, 0.8f,
                         UINT32_C(0xfff1b0));
            lok_fx_burst(fx, LOK_PARTICLE_RING, x, y, 1, 34.0f, 0.4f,
                         UINT32_C(0xfff1b0));
            fx->pickup_flash = 0.3f;
        }
    }

    if (before->laser.active && !after->laser.active) {
        lok_fx_burst(fx, LOK_PARTICLE_SPARK, before->laser.x,
                     before->laser.y, 6, 110.0f, 0.25f,
                     UINT32_C(0x7ff3ff));
    }

    if (before->tool_effect_timer <= 0.0f && after->tool_effect_timer > 0.0f) {
        float dx = 0.0f;
        float dy = 0.0f;
        switch (after->facing) {
        case LOK_DIRECTION_LEFT: dx = -1.0f; break;
        case LOK_DIRECTION_RIGHT: dx = 1.0f; break;
        case LOK_DIRECTION_UP: dy = -1.0f; break;
        case LOK_DIRECTION_DOWN:
        default: dy = 1.0f; break;
        }
        switch (after->selected_tool) {
        case LOK_TOOL_CINDER_CHARGES:
            lok_fx_burst(fx, LOK_PARTICLE_EMBER,
                         after->player_x + dx * 48.0f,
                         after->player_y - 20.0f + dy * 48.0f, 26, 170.0f,
                         0.8f, UINT32_C(0xff7a2f));
            lok_fx_burst(fx, LOK_PARTICLE_RING,
                         after->player_x + dx * 48.0f,
                         after->player_y - 20.0f + dy * 48.0f, 1, 60.0f,
                         0.35f, UINT32_C(0xffb347));
            break;
        case LOK_TOOL_ECHO_SCANNER:
            lok_fx_burst(fx, LOK_PARTICLE_RING, after->player_x,
                         after->player_y - 24.0f, 1, 160.0f, 0.7f,
                         UINT32_C(0x66eaff));
            break;
        case LOK_TOOL_ARCSTEP_SOLES:
            lok_fx_burst(fx, LOK_PARTICLE_DUST, before->player_x,
                         before->player_y - 4.0f, 10, 60.0f, 0.5f,
                         UINT32_C(0x8fd8ff));
            break;
        case LOK_TOOL_HEARTH_PRISM:
            lok_fx_burst(fx, LOK_PARTICLE_GLINT, after->player_x,
                         after->player_y - 40.0f, 12, 70.0f, 0.6f,
                         UINT32_C(0xffc46b));
            break;
        case LOK_TOOL_FORGE_PAWS:
            lok_fx_burst(fx, LOK_PARTICLE_DUST,
                         after->player_x + dx * 30.0f,
                         after->player_y - 8.0f + dy * 30.0f, 8, 50.0f,
                         0.45f, UINT32_C(0x9a8170));
            break;
        case LOK_TOOL_MAGLINE:
        case LOK_TOOL_COUNT:
        default:
            lok_fx_burst(fx, LOK_PARTICLE_SPARK,
                         after->player_x + dx * 20.0f,
                         after->player_y - 30.0f + dy * 20.0f, 6, 90.0f,
                         0.3f, UINT32_C(0xc79bff));
            break;
        }
    }

    if (after->step_distance < before->step_distance &&
        after->player_moving && !fx->reduced_motion) {
        lok_fx_burst(fx, LOK_PARTICLE_DUST, after->player_x,
                     after->player_y - 2.0f, 2, 18.0f, 0.35f,
                     UINT32_C(0x6b5b4b));
    }

    if (before->knockout_timer <= 0.0f && after->knockout_timer > 0.0f) {
        fx->knockout_time = 0.0f;
        fx->knockout_spark_loss = after->knockout_spark_loss;
        lok_fx_burst(fx, LOK_PARTICLE_EMBER, after->player_x,
                     after->player_y - 24.0f, 30, 90.0f, 1.2f,
                     UINT32_C(0xff8b2f));
    }

    lok_fx_track_boss(fx, after, false);
}

static void lok_fx_spawn_ambient(lok_fx *fx, float seconds)
{
    float rate;
    uint32_t color;
    if (fx->ambient == LOK_AMBIENT_NONE) return;
    switch (fx->ambient) {
    case LOK_AMBIENT_SNOW: rate = 14.0f; color = UINT32_C(0xeaf6ff); break;
    case LOK_AMBIENT_ASH: rate = 9.0f; color = UINT32_C(0x8c8078); break;
    case LOK_AMBIENT_EMBERS: rate = 5.0f; color = UINT32_C(0xffa040); break;
    case LOK_AMBIENT_POLLEN: rate = 6.0f; color = UINT32_C(0xe8f59a); break;
    case LOK_AMBIENT_MIST: rate = 5.0f; color = UINT32_C(0xa8e6f0); break;
    case LOK_AMBIENT_GRIT: rate = 10.0f; color = UINT32_C(0xd8b98a); break;
    case LOK_AMBIENT_ECHO: rate = 7.0f; color = UINT32_C(0x7ff3ff); break;
    case LOK_AMBIENT_MOTES: rate = 4.0f; color = UINT32_C(0xffe3b0); break;
    case LOK_AMBIENT_NONE:
    default: return;
    }
    if (fx->reduced_motion) rate *= 0.35f;
    fx->ambient_accumulator += rate * seconds;
    while (fx->ambient_accumulator >= 1.0f) {
        lok_particle *particle;
        size_t ambient_count = 0u;
        size_t index;
        fx->ambient_accumulator -= 1.0f;
        for (index = 0u; index < fx->particle_count; ++index)
            if (fx->particles[index].kind == LOK_PARTICLE_AMBIENT)
                ++ambient_count;
        if (ambient_count >= 60u) continue;
        particle = lok_fx_spawn(fx);
        particle->kind = LOK_PARTICLE_AMBIENT;
        particle->color = color;
        particle->x = lok_fx_range(fx, 0.0f, (float)LOK_ROOM_WIDTH);
        particle->y = lok_fx_range(fx, 0.0f, (float)LOK_ROOM_HEIGHT);
        particle->max_life = lok_fx_range(fx, 3.0f, 6.0f);
        particle->life = particle->max_life;
        particle->size = lok_fx_range(fx, 1.0f, 2.2f);
        switch (fx->ambient) {
        case LOK_AMBIENT_SNOW:
            particle->vx = lok_fx_range(fx, -14.0f, 6.0f);
            particle->vy = lok_fx_range(fx, 22.0f, 40.0f);
            particle->size = lok_fx_range(fx, 1.2f, 2.6f);
            break;
        case LOK_AMBIENT_ASH:
            particle->vx = lok_fx_range(fx, 8.0f, 22.0f);
            particle->vy = lok_fx_range(fx, 6.0f, 16.0f);
            break;
        case LOK_AMBIENT_EMBERS:
            particle->vx = lok_fx_range(fx, -6.0f, 6.0f);
            particle->vy = lok_fx_range(fx, -26.0f, -12.0f);
            break;
        case LOK_AMBIENT_GRIT:
            particle->vx = lok_fx_range(fx, 40.0f, 80.0f);
            particle->vy = lok_fx_range(fx, -4.0f, 4.0f);
            particle->size = 1.0f;
            break;
        case LOK_AMBIENT_POLLEN:
        case LOK_AMBIENT_MIST:
        case LOK_AMBIENT_ECHO:
        case LOK_AMBIENT_MOTES:
        case LOK_AMBIENT_NONE:
        default:
            particle->vx = lok_fx_range(fx, -8.0f, 8.0f);
            particle->vy = lok_fx_range(fx, -8.0f, 4.0f);
            break;
        }
    }
}

void lok_fx_update(lok_fx *fx, const lok_game *game, float seconds)
{
    size_t index;
    size_t kept;
    if (fx == NULL || !(seconds > 0.0f)) return;
    fx->time += seconds;
    if (fx->time > 3600.0f) fx->time -= 3600.0f;

    if (game != NULL && fx->ambient_room != game->current_room) {
        fx->ambient_room = game->current_room;
        fx->ambient = lok_fx_ambient_for_room(
            lok_world_room_at(game->current_room));
        fx->ambient_accumulator = 6.0f; /* start with a little weather */
    }
    if (game != NULL && game->minigame_kind == LOK_MINIGAME_NONE)
        lok_fx_spawn_ambient(fx, seconds);

    kept = 0u;
    for (index = 0u; index < fx->particle_count; ++index) {
        lok_particle *particle = &fx->particles[index];
        particle->life -= seconds;
        if (particle->life <= 0.0f) continue;
        particle->vy += particle->gravity * seconds;
        if (particle->kind == LOK_PARTICLE_SPARK ||
            particle->kind == LOK_PARTICLE_DUST) {
            float drag = 1.0f - 3.2f * seconds;
            if (drag < 0.0f) drag = 0.0f;
            particle->vx *= drag;
            particle->vy *= particle->kind == LOK_PARTICLE_DUST ? drag : 1.0f;
        }
        if (particle->kind == LOK_PARTICLE_AMBIENT) {
            particle->vx += sinf(fx->time * 1.3f + particle->y * 0.05f) *
                            4.0f * seconds;
        }
        particle->x += particle->vx * seconds;
        particle->y += particle->vy * seconds;
        if (kept != index) fx->particles[kept] = *particle;
        ++kept;
    }
    fx->particle_count = kept;

    kept = 0u;
    for (index = 0u; index < fx->popup_count; ++index) {
        lok_popup *popup = &fx->popups[index];
        popup->life -= seconds;
        if (popup->life <= 0.0f) continue;
        popup->y -= (popup->large ? 14.0f : 34.0f) * seconds;
        if (kept != index) fx->popups[kept] = *popup;
        ++kept;
    }
    fx->popup_count = kept;

    fx->hurt_glow -= seconds * 2.2f;
    if (fx->hurt_glow < 0.0f) fx->hurt_glow = 0.0f;
    fx->white_flash -= seconds * 2.4f;
    if (fx->white_flash < 0.0f) fx->white_flash = 0.0f;
    fx->pickup_flash -= seconds;
    if (fx->pickup_flash < 0.0f) fx->pickup_flash = 0.0f;
    for (index = 0u; index < LOK_MAX_ROOM_ENEMIES; ++index) {
        fx->enemy_flash[index] -= seconds;
        if (fx->enemy_flash[index] < 0.0f) fx->enemy_flash[index] = 0.0f;
    }
    if (fx->banner_timer > 0.0f) {
        fx->banner_timer -= seconds;
        if (fx->banner_timer < 0.0f) fx->banner_timer = 0.0f;
    }
    if (game != NULL) {
        float target = (float)game->vitality;
        if (fx->vitality_lag < target) fx->vitality_lag = target;
        else fx->vitality_lag -= (fx->vitality_lag - target) *
                                 (1.0f - expf(-4.0f * seconds)) + 0.0f;
        if (fx->vitality_lag - target < 0.02f) fx->vitality_lag = target;
        if (game->knockout_timer > 0.0f) fx->knockout_time += seconds;
        else fx->knockout_time = 0.0f;
    }
    {
        float target_alpha = fx->boss_present ? 1.0f : 0.0f;
        float rate = 3.0f * seconds;
        if (fx->boss_alpha < target_alpha)
            fx->boss_alpha = fx->boss_alpha + rate > target_alpha ?
                             target_alpha : fx->boss_alpha + rate;
        else if (fx->boss_alpha > target_alpha)
            fx->boss_alpha = fx->boss_alpha - rate < target_alpha ?
                             target_alpha : fx->boss_alpha - rate;
        if (fx->boss_ratio_lag > fx->boss_ratio)
            fx->boss_ratio_lag -= (fx->boss_ratio_lag - fx->boss_ratio) *
                                  (1.0f - expf(-3.0f * seconds)) +
                                  0.05f * seconds;
        if (fx->boss_ratio_lag < fx->boss_ratio)
            fx->boss_ratio_lag = fx->boss_ratio;
    }
    if (fx->transition != LOK_TRANSITION_NONE && !fx->transition_pending) {
        fx->transition_time += seconds;
        if (fx->transition_time >= fx->transition_total) {
            fx->transition = LOK_TRANSITION_NONE;
            fx->transition_time = 0.0f;
        }
    }
}

bool lok_fx_transition_active(const lok_fx *fx)
{
    return fx != NULL && fx->transition != LOK_TRANSITION_NONE;
}

float lok_fx_transition_progress(const lok_fx *fx)
{
    float progress;
    if (fx == NULL || fx->transition == LOK_TRANSITION_NONE ||
        fx->transition_total <= 0.0f)
        return 1.0f;
    progress = fx->transition_time / fx->transition_total;
    return progress < 0.0f ? 0.0f : (progress > 1.0f ? 1.0f : progress);
}
