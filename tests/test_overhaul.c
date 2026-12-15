/*
 * Rules for the systems the 0.2.4 overhaul added: persisted settings,
 * difficulty, the front-end shell, presentation effects, the attract demo
 * and pointer hit testing. Headless and deterministic.
 */
#include "demo.h"
#include "fx.h"
#include "legend_of_kilix.h"
#include "settings.h"
#include "shell.h"
#include "showcase.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;
static int checks;

#define CHECK(condition, message) \
    do { \
        checks += 1; \
        if (!(condition)) { \
            (void)fprintf(stderr, "FAIL:%d: %s\n", __LINE__, (message)); \
            failures += 1; \
        } \
    } while (0)

static lok_menu_input menu(void)
{
    lok_menu_input input;
    lok_menu_input_clear(&input);
    return input;
}

/* ------------------------------------------------------------------ */

static void test_settings_text(void)
{
    lok_settings settings;
    lok_settings parsed;
    char text[1024];
    size_t length;

    lok_settings_defaults(&settings);
    CHECK(settings.music_volume == 7 && settings.effects_volume == 8 &&
          settings.ambience_volume == 6, "default volumes changed");
    CHECK(settings.difficulty == LOK_DIFFICULTY_NORMAL &&
          settings.screen_shake && settings.flashes &&
          !settings.reduced_motion && settings.last_slot == 1,
          "defaults are not the designed campaign");

    settings.music_volume = 3;
    settings.difficulty = LOK_DIFFICULTY_HARD;
    settings.screen_shake = false;
    settings.reduced_motion = true;
    settings.transport = LOK_TRANSPORT_INLINE;
    settings.resolution = LOK_RESOLUTION_960;
    settings.last_slot = 3;
    length = lok_settings_format(&settings, text, sizeof text);
    CHECK(length > 0u && length < sizeof text, "settings did not format");
    lok_settings_parse(&parsed, text, length);
    CHECK(memcmp(&parsed, &settings, sizeof settings) == 0,
          "settings do not survive a format/parse round trip");

    {
        static const char messy[] =
            "# hand edited\n"
            "  music_volume = 99  \n"
            "effects_volume=-4\n"
            "difficulty = STORY\n"
            "screen_shake = off\n"
            "unknown_key = whatever\n"
            "flashes\n"
            "last_slot = 7\n";
        lok_settings_parse(&parsed, messy, sizeof messy - 1u);
        CHECK(parsed.music_volume == 10 && parsed.effects_volume == 0,
              "out-of-range volumes were not clamped");
        CHECK(parsed.difficulty == LOK_DIFFICULTY_STORY,
              "difficulty value should be case-insensitive");
        CHECK(!parsed.screen_shake, "off did not parse as false");
        CHECK(parsed.flashes, "a malformed line changed a setting");
        CHECK(parsed.last_slot >= 1 && parsed.last_slot <= 3,
              "last slot escaped 1..3");
        CHECK(parsed.ambience_volume == 6,
              "keys absent from the file should keep their defaults");
    }
}

static void test_settings_adjust(void)
{
    lok_settings settings;
    int step;
    char value[64];
    lok_settings_defaults(&settings);
    for (step = 0; step < 20; ++step)
        (void)lok_settings_adjust(&settings, LOK_SETTING_MUSIC, 1);
    CHECK(settings.music_volume == 10, "music volume should stop at 10");
    CHECK(!lok_settings_adjust(&settings, LOK_SETTING_MUSIC, 1),
          "adjust past the top should report no change");
    for (step = 0; step < 20; ++step)
        (void)lok_settings_adjust(&settings, LOK_SETTING_MUSIC, -1);
    CHECK(settings.music_volume == 0, "music volume should stop at 0");
    CHECK(lok_settings_volume_gain(0) == 0.0f &&
          fabsf(lok_settings_volume_gain(10) - 1.0f) < 1.0e-6f &&
          lok_settings_volume_gain(5) < 0.5f,
          "volume gain should be silent, unity and perceptual");

    (void)lok_settings_adjust(&settings, LOK_SETTING_DIFFICULTY, 1);
    CHECK(settings.difficulty != LOK_DIFFICULTY_NORMAL,
          "difficulty should step");
    (void)lok_settings_adjust(&settings, LOK_SETTING_SCREEN_SHAKE, 1);
    CHECK(!settings.screen_shake, "a toggle row should flip");
    lok_setting_row_value(&settings, LOK_SETTING_SCREEN_SHAKE, value,
                          sizeof value);
    CHECK(strcmp(value, "OFF") == 0, "toggle value text");
    CHECK(lok_setting_row_needs_restart(LOK_SETTING_RESOLUTION) &&
          lok_setting_row_needs_restart(LOK_SETTING_TRANSPORT) &&
          !lok_setting_row_needs_restart(LOK_SETTING_MUSIC),
          "only resolution and transport wait for a restart");
    {
        int row;
        for (row = 0; row < LOK_SETTING_ROW_COUNT; ++row)
            CHECK(lok_setting_row_label((lok_setting_row)row)[0] != '\0' &&
                  lok_setting_row_help((lok_setting_row)row)[0] != '\0',
                  "every settings row needs a label and help line");
    }
    {
        int width;
        int height;
        settings.resolution = LOK_RESOLUTION_640;
        lok_settings_frame_cap(&settings, &width, &height);
        CHECK(width == 640 && height == 400, "640 frame cap");
        settings.resolution = LOK_RESOLUTION_AUTO;
        lok_settings_frame_cap(&settings, &width, &height);
        CHECK(width == 1600 && height == 1000, "automatic frame cap");
    }
}

static void test_settings_disk(void)
{
    char template[] = "/tmp/lok-overhaul-XXXXXX";
    char path[512];
    char *base = mkdtemp(template);
    lok_settings settings;
    lok_settings loaded;
    struct stat status;
    CHECK(base != NULL, "could not create a temporary directory");
    if (base == NULL) return;
    CHECK(!lok_settings_load(&loaded, base) &&
          loaded.music_volume == 7,
          "a missing settings file should load the defaults");
    lok_settings_defaults(&settings);
    settings.effects_volume = 2;
    settings.difficulty = LOK_DIFFICULTY_STORY;
    CHECK(lok_settings_save(&settings, base), "settings did not save");
    (void)snprintf(path, sizeof path, "%s/legend-of-kilix/settings.cfg",
                   base);
    CHECK(stat(path, &status) == 0 && (status.st_mode & 077) == 0,
          "the settings file should be private");
    CHECK(lok_settings_load(&loaded, base) &&
          memcmp(&loaded, &settings, sizeof settings) == 0,
          "settings did not reload as saved");
    (void)unlink(path);
    (void)snprintf(path, sizeof path, "%s/legend-of-kilix", base);
    (void)rmdir(path);
    (void)rmdir(base);
}

/* ------------------------------------------------------------------ */

static void test_difficulty(void)
{
    CHECK(lok_difficulty_scale_damage(LOK_DIFFICULTY_NORMAL, 2, false) == 2 &&
          lok_difficulty_scale_damage(LOK_DIFFICULTY_NORMAL, 3, true) == 3,
          "normal must not change damage");
    CHECK(lok_difficulty_scale_damage(LOK_DIFFICULTY_STORY, 1, false) >= 1 &&
          lok_difficulty_scale_damage(LOK_DIFFICULTY_STORY, 3, true) < 3,
          "story softens guardians but every hit still lands");
    CHECK(lok_difficulty_scale_damage(LOK_DIFFICULTY_HARD, 2, true) > 2,
          "hard guardians hit harder");
    CHECK(lok_difficulty_scale_cooldown(LOK_DIFFICULTY_STORY, 1.0f) > 1.0f &&
          lok_difficulty_scale_cooldown(LOK_DIFFICULTY_HARD, 1.0f) < 1.0f &&
          lok_difficulty_scale_cooldown(LOK_DIFFICULTY_NORMAL, 1.0f) == 1.0f,
          "enemy cooldowns follow difficulty");
    CHECK(lok_difficulty_knockout_spark_loss(LOK_DIFFICULTY_NORMAL, 100) == 0 &&
          lok_difficulty_knockout_spark_loss(LOK_DIFFICULTY_STORY, 100) == 0 &&
          lok_difficulty_knockout_spark_loss(LOK_DIFFICULTY_HARD, 100) == 25,
          "only hard costs sparks on a knockout");

    /* The same guardian blow, three ways. */
    {
        int damage[3];
        int mode;
        for (mode = 0; mode < 3; ++mode) {
            lok_game game;
            lok_input idle;
            int tick;
            size_t room = lok_world_find_room("rootglass-foundry-boss");
            lok_game_init(&game);
            (void)memset(&idle, 0, sizeof idle);
            damage[mode] = -1;
            if (room == SIZE_MAX ||
                !lok_game_enter_room(&game, room, 256.0f, 200.0f) ||
                game.enemy_count == 0u)
                continue;
            game.difficulty = (lok_difficulty)mode;
            game.maximum_vitality = 12;
            game.vitality = 12;
            game.enemies[0].boss_phase = 2;
            game.enemy_combat_active = true;
            game.enemy_awareness_delay = 0.0f;
            game.enemy_attack_cooldown = 0.0f;
            game.player_x = game.enemies[0].x - 40.0f;
            game.player_y = game.enemies[0].y;
            for (tick = 0; tick < LOK_SIMULATION_HZ * 4 &&
                           game.vitality == 12; ++tick)
                lok_game_update(&game, &idle, LOK_TICK_SECONDS);
            damage[mode] = 12 - game.vitality;
        }
        CHECK(damage[LOK_DIFFICULTY_NORMAL] == 2,
              "a phase-two guardian blow should cost two on normal");
        CHECK(damage[LOK_DIFFICULTY_STORY] == 1 &&
              damage[LOK_DIFFICULTY_HARD] == 3,
              "guardian blows do not follow the difficulty setting");
    }
}

/* Encounters wake up and close in; guardians hold their arenas. */
static void test_enemy_ai(void)
{
    lok_game game;
    lok_input idle;
    size_t room = lok_world_find_room("embercross-west");
    size_t index;
    int tick;
    float before = 0.0f;
    float after = 0.0f;
    (void)memset(&idle, 0, sizeof idle);
    lok_game_init(&game);
    CHECK(room != SIZE_MAX &&
          lok_game_enter_room(&game, room, 256.0f, 200.0f) &&
          game.enemy_count > 0u, "the AI test room has enemies");
    CHECK(!game.enemy_combat_active && game.enemy_awareness_delay > 0.0f,
          "a room starts quiet with a short grace");
    for (index = 0u; index < game.enemy_count; ++index) {
        float dx = game.enemies[index].x - game.player_x;
        float dy = game.enemies[index].y - game.player_y;
        before += sqrtf(dx * dx + dy * dy);
    }
    /* Walk up to the first enemy. */
    game.player_x = game.enemies[0].x + 90.0f;
    game.player_y = game.enemies[0].y;
    for (tick = 0; tick < LOK_SIMULATION_HZ && !game.enemy_combat_active;
         ++tick)
        lok_game_update(&game, &idle, LOK_TICK_SECONDS);
    CHECK(game.enemy_combat_active,
          "an enemy should notice Kilix standing close by");
    {
        float start_x = game.enemies[0].x;
        for (tick = 0; tick < LOK_SIMULATION_HZ / 2; ++tick)
            lok_game_update(&game, &idle, LOK_TICK_SECONDS);
        if (!game.enemies[0].ranged)
            CHECK(game.enemies[0].x != start_x,
                  "an awake melee enemy should close the distance");
    }
    for (index = 0u; index < game.enemy_count; ++index) {
        float dx = game.enemies[index].x - game.player_x;
        float dy = game.enemies[index].y - game.player_y;
        after += sqrtf(dx * dx + dy * dy);
        CHECK(game.enemies[index].x >= 24.0f &&
              game.enemies[index].x <= (float)LOK_ROOM_WIDTH - 24.0f,
              "enemies stay inside the room");
    }
    (void)before;
    (void)after;

    /* Speed follows difficulty. */
    CHECK(lok_difficulty_scale_speed(LOK_DIFFICULTY_STORY, 10.0f) < 10.0f &&
          lok_difficulty_scale_speed(LOK_DIFFICULTY_HARD, 10.0f) > 10.0f,
          "enemy speed follows difficulty");

    /* Guardians do not leave their arena anchor. */
    room = lok_world_find_room("rootglass-foundry-boss");
    lok_game_init(&game);
    if (room != SIZE_MAX &&
        lok_game_enter_room(&game, room, 256.0f, 200.0f) &&
        game.enemy_count > 0u) {
        float anchor_x = game.enemies[0].x;
        float anchor_y = game.enemies[0].y;
        for (tick = 0; tick < LOK_SIMULATION_HZ * 3; ++tick)
            lok_game_update(&game, &idle, LOK_TICK_SECONDS);
        CHECK(game.enemy_combat_active,
              "a guardian should wake when Kilix enters its arena");
        CHECK(game.enemies[0].x == anchor_x && game.enemies[0].y == anchor_y,
              "a guardian should hold its arena anchor");
    }
}

static void test_boss_titles(void)
{
    int index;
    for (index = 0; index < 7; ++index) {
        const char *title = lok_game_boss_title(index);
        CHECK(title != NULL && title[0] != '\0' &&
              strstr(title, " - ") != NULL,
              "every guardian needs a NAME - EPITHET title");
    }
}

/* ------------------------------------------------------------------ */

static void test_shell_title(void)
{
    lok_shell shell;
    lok_settings settings;
    lok_menu_input input;
    lok_shell_result result;

    lok_settings_defaults(&settings);
    lok_shell_init(&shell);
    lok_shell_open_title(&shell);
    CHECK(!lok_shell_any_save(&shell), "a fresh shell has no saves");
    CHECK(!lok_shell_title_item_enabled(&shell, LOK_TITLE_CONTINUE) &&
          !lok_shell_title_item_enabled(&shell, LOK_TITLE_LOAD_GAME),
          "continue and load need a save");
    CHECK(shell.title_cursor == LOK_TITLE_NEW_GAME,
          "with no saves the cursor starts on a new journey");
    input = menu();
    input.up = true;
    (void)lok_shell_handle(&shell, &settings, &input);
    CHECK(shell.title_cursor == LOK_TITLE_QUIT,
          "moving up should skip the disabled rows and wrap");

    shell.slots[1].exists = true;
    shell.last_slot = 2u;
    lok_shell_open_title(&shell);
    CHECK(shell.title_cursor == LOK_TITLE_CONTINUE &&
          lok_shell_continue_slot(&shell) == 2u,
          "with a save the cursor starts on continue for the last slot");
    input = menu();
    input.confirm = true;
    result = lok_shell_handle(&shell, &settings, &input);
    CHECK(result.action == LOK_SHELL_ACTION_LOAD_GAME && result.slot == 2u,
          "continue loads the last slot");

    /* New journey into an occupied slot asks first; NO is the default. */
    lok_shell_open_title(&shell);
    shell.title_cursor = LOK_TITLE_NEW_GAME;
    result = lok_shell_handle(&shell, &settings, &input);
    CHECK(shell.screen == LOK_SHELL_SLOTS && shell.slots_for_new_game &&
          shell.slot_cursor == 0, "new journey picks the first empty slot");
    shell.slot_cursor = 1;
    result = lok_shell_handle(&shell, &settings, &input);
    CHECK(shell.screen == LOK_SHELL_CONFIRM &&
          shell.confirm == LOK_CONFIRM_OVERWRITE_SLOT &&
          shell.confirm_cursor == 1 &&
          result.action == LOK_SHELL_ACTION_NONE,
          "overwriting a save must ask, defaulting to no");
    result = lok_shell_handle(&shell, &settings, &input);
    CHECK(result.action == LOK_SHELL_ACTION_NONE &&
          shell.screen == LOK_SHELL_SLOTS,
          "confirming the default must not overwrite");
    result = lok_shell_handle(&shell, &settings, &input);
    input = menu();
    input.left = true;
    (void)lok_shell_handle(&shell, &settings, &input);
    input = menu();
    input.confirm = true;
    result = lok_shell_handle(&shell, &settings, &input);
    CHECK(result.action == LOK_SHELL_ACTION_NEW_GAME && result.slot == 2u,
          "choosing yes starts the new journey in that slot");

    /* Quit, from the row or from Escape, asks before leaving. */
    lok_shell_open_title(&shell);
    shell.title_cursor = LOK_TITLE_QUIT;
    input = menu();
    input.confirm = true;
    result = lok_shell_handle(&shell, &settings, &input);
    CHECK(shell.screen == LOK_SHELL_CONFIRM &&
          shell.confirm == LOK_CONFIRM_QUIT_GAME &&
          shell.confirm_cursor == 1 &&
          result.action == LOK_SHELL_ACTION_NONE,
          "quit asks before leaving, defaulting to no");
    input = menu();
    input.click = LOK_HIT_ROW(0);
    result = lok_shell_handle(&shell, &settings, &input);
    CHECK(result.action == LOK_SHELL_ACTION_QUIT,
          "yes on the quit prompt leaves");

    /* Escape on the title asks before quitting. */
    lok_shell_open_title(&shell);
    input = menu();
    input.back = true;
    (void)lok_shell_handle(&shell, &settings, &input);
    CHECK(shell.screen == LOK_SHELL_CONFIRM &&
          shell.confirm == LOK_CONFIRM_QUIT_GAME, "escape asks to quit");
    (void)lok_shell_handle(&shell, &settings, &input);
    CHECK(shell.screen == LOK_SHELL_TITLE, "escape again stays");
}

static void test_shell_settings_and_pause(void)
{
    lok_shell shell;
    lok_settings settings;
    lok_menu_input input;
    lok_shell_result result;
    int before;

    lok_settings_defaults(&settings);
    lok_shell_init(&shell);
    lok_shell_open_pause(&shell);
    CHECK(shell.screen == LOK_SHELL_PAUSE && shell.pause_cursor == 0,
          "pause opens on resume");
    shell.pause_cursor = LOK_PAUSE_SETTINGS;
    input = menu();
    input.confirm = true;
    (void)lok_shell_handle(&shell, &settings, &input);
    CHECK(shell.screen == LOK_SHELL_SETTINGS &&
          shell.back_screen == LOK_SHELL_PAUSE, "settings from pause");
    before = settings.music_volume;
    input = menu();
    input.right = true;
    result = lok_shell_handle(&shell, &settings, &input);
    CHECK(settings.music_volume == before + 1 &&
          result.action == LOK_SHELL_ACTION_SETTINGS_CHANGED,
          "right raises the selected volume and reports it");
    shell.settings_cursor = LOK_SETTING_RESOLUTION;
    (void)lok_shell_handle(&shell, &settings, &input);
    input = menu();
    input.back = true;
    (void)lok_shell_handle(&shell, &settings, &input);
    CHECK(shell.screen == LOK_SHELL_PAUSE && shell.message[0] != '\0',
          "leaving settings returns to pause and notes the restart");

    /* Mouse: clicking the decrement arrow of a row. */
    shell.pause_cursor = LOK_PAUSE_SETTINGS;
    input = menu();
    input.confirm = true;
    (void)lok_shell_handle(&shell, &settings, &input);
    before = settings.effects_volume;
    input = menu();
    input.click = LOK_HIT_DECREMENT(LOK_SETTING_EFFECTS);
    (void)lok_shell_handle(&shell, &settings, &input);
    CHECK(settings.effects_volume == before - 1 &&
          shell.settings_cursor == LOK_SETTING_EFFECTS,
          "clicking a row arrow selects the row and steps it");
    input = menu();
    input.click = LOK_HIT_BACK;
    (void)lok_shell_handle(&shell, &settings, &input);
    CHECK(shell.screen == LOK_SHELL_PAUSE, "the back button leaves");

    /* Quit to title asks; yes quits. */
    shell.pause_cursor = LOK_PAUSE_QUIT_TITLE;
    input = menu();
    input.confirm = true;
    (void)lok_shell_handle(&shell, &settings, &input);
    CHECK(shell.screen == LOK_SHELL_CONFIRM, "quit to title asks");
    input = menu();
    input.click = LOK_HIT_ROW(0);
    result = lok_shell_handle(&shell, &settings, &input);
    CHECK(result.action == LOK_SHELL_ACTION_QUIT_TO_TITLE,
          "clicking yes quits to the title");

    lok_shell_open_pause(&shell);
    input = menu();
    input.back = true;
    result = lok_shell_handle(&shell, &settings, &input);
    CHECK(result.action == LOK_SHELL_ACTION_RESUME &&
          shell.screen == LOK_SHELL_PLAYING, "back resumes from pause");

    lok_shell_open_controls(&shell, LOK_SHELL_PLAYING);
    result = lok_shell_handle(&shell, &settings, &input);
    CHECK(result.action == LOK_SHELL_ACTION_RESUME &&
          shell.screen == LOK_SHELL_PLAYING,
          "controls opened in play return to play");
}

static void test_shell_idle_demo(void)
{
    lok_shell shell;
    lok_settings settings;
    lok_menu_input input;
    lok_shell_result result;
    int tick;
    bool started = false;
    lok_settings_defaults(&settings);
    lok_shell_init(&shell);
    lok_shell_open_title(&shell);
    for (tick = 0; tick < LOK_SIMULATION_HZ * 20; ++tick)
        started |= lok_shell_tick(&shell, LOK_TICK_SECONDS).action ==
                   LOK_SHELL_ACTION_START_DEMO;
    input = menu();
    input.any = true;
    (void)lok_shell_handle(&shell, &settings, &input);
    for (tick = 0; tick < LOK_SIMULATION_HZ * 20; ++tick)
        started |= lok_shell_tick(&shell, LOK_TICK_SECONDS).action ==
                   LOK_SHELL_ACTION_START_DEMO;
    CHECK(!started, "input should hold off the attract demo");
    for (tick = 0; tick < LOK_SIMULATION_HZ * 5 && !started; ++tick) {
        result = lok_shell_tick(&shell, LOK_TICK_SECONDS);
        started = result.action == LOK_SHELL_ACTION_START_DEMO;
    }
    CHECK(started, "an idle title should start the attract demo");
    shell.screen = LOK_SHELL_SETTINGS;
    started = false;
    for (tick = 0; tick < LOK_SIMULATION_HZ * 40; ++tick)
        started |= lok_shell_tick(&shell, LOK_TICK_SECONDS).action ==
                   LOK_SHELL_ACTION_START_DEMO;
    CHECK(!started, "only the title starts the demo");
}

static void test_slot_summary(void)
{
    lok_game game;
    lok_slot_summary summary;
    lok_game_init(&game);
    game.world_flags |= (uint64_t)LOK_WORLD_FLAG_LEAF_SIGIL |
                        (uint64_t)LOK_WORLD_FLAG_ECHO_SCANNER;
    game.play_time_ticks = (uint64_t)LOK_SIMULATION_HZ * 3600u;
    game.minigame_records[1] = 9u;
    lok_slot_summary_from_game(&summary, &game);
    CHECK(summary.exists && summary.play_ticks == game.play_time_ticks,
          "summary keeps the play time");
    CHECK(summary.tools >= 1 && summary.beacons >= 1 &&
          summary.records[1] == 9u && summary.area[0] != '\0',
          "summary counts tools, beacons, records and names the area");
    CHECK(summary.completion_percent >= 0 &&
          summary.completion_percent <= 100, "completion is a percentage");
}

/* ------------------------------------------------------------------ */

static uint64_t fx_digest(const lok_fx *fx)
{
    uint64_t hash = UINT64_C(1469598103934665603);
    size_t index;
    for (index = 0u; index < fx->particle_count; ++index) {
        const unsigned char *bytes =
            (const unsigned char *)&fx->particles[index];
        size_t byte;
        for (byte = 0u; byte < sizeof fx->particles[index]; ++byte) {
            hash ^= bytes[byte];
            hash *= UINT64_C(1099511628211);
        }
    }
    return hash ^ (uint64_t)fx->popup_count;
}

static void test_fx(void)
{
    static lok_game game;
    static lok_game before;
    static lok_fx first;
    static lok_fx second;
    size_t room = lok_world_find_room("whitewire-bridge");
    int run;
    uint64_t digest[2];

    for (run = 0; run < 2; ++run) {
        lok_fx *fx = run == 0 ? &first : &second;
        lok_game_init(&game);
        if (room != SIZE_MAX)
            (void)lok_game_enter_room(&game, room, 256.0f, 200.0f);
        lok_fx_init(fx, 1234u);
        fx->damage_numbers = true;
        fx->flashes = true;
        lok_fx_reset(fx, &game);
        before = game;
        if (game.enemy_count > 0u) game.enemies[0].vitality -= 1;
        lok_fx_observe(fx, &before, &game);
        lok_fx_update(fx, &game, LOK_TICK_SECONDS);
        digest[run] = fx_digest(fx);
    }
    CHECK(first.particle_count > 0u && first.popup_count > 0u,
          "an enemy hit should spark and show its damage");
    CHECK(digest[0] == digest[1], "effects must be deterministic");

    /* Damage numbers off: sparks yes, popups no. */
    lok_fx_init(&first, 1234u);
    first.damage_numbers = false;
    lok_fx_reset(&first, &game);
    before = game;
    game.enemies[0].vitality -= 1;
    lok_fx_observe(&first, &before, &game);
    CHECK(first.popup_count == 0u && first.particle_count > 0u,
          "damage numbers can be turned off");

    /* Particles never exceed their pool and expire. */
    {
        int burst;
        int tick;
        for (burst = 0; burst < 40; ++burst)
            lok_fx_burst(&first, LOK_PARTICLE_SPARK, 100.0f, 100.0f, 40,
                         80.0f, 0.5f, 0xffffffu);
        CHECK(first.particle_count <= LOK_FX_MAX_PARTICLES,
              "particle pool overflowed");
        for (tick = 0; tick < LOK_SIMULATION_HZ * 4; ++tick)
            lok_fx_update(&first, &game, LOK_TICK_SECONDS);
        CHECK(first.particle_count <= 80u,
              "burst particles should expire, leaving only ambience");
    }

    /* Room changes: neighbours slide, everything else fades. */
    {
        const lok_world_room *current;
        size_t exit;
        lok_game_init(&game);
        current = lok_world_room_at(game.current_room);
        lok_fx_init(&first, 9u);
        lok_fx_reset(&first, &game);
        before = game;
        for (exit = 0u; current != NULL && exit < current->exit_count;
             ++exit) {
            size_t target = current->exits[exit].target_room;
            const lok_world_room *next = lok_world_room_at(target);
            if (next != NULL && strcmp(next->layer, current->layer) == 0 &&
                lok_game_enter_room(&game, target,
                                    current->exits[exit].spawn_x,
                                    current->exits[exit].spawn_y))
                break;
        }
        lok_fx_observe(&first, &before, &game);
        CHECK(game.current_room != before.current_room &&
              first.transition_pending &&
              first.transition != LOK_TRANSITION_NONE,
              "a room change should start a transition");
        first.transition_pending = false;
        {
            int tick;
            for (tick = 0; tick < LOK_SIMULATION_HZ; ++tick)
                lok_fx_update(&first, &game, LOK_TICK_SECONDS);
        }
        CHECK(!lok_fx_transition_active(&first),
              "transitions finish within a second");
    }
    {
        size_t index;
        for (index = 0u; index < lok_world_room_count; ++index)
            CHECK(lok_fx_ambient_for_room(lok_world_room_at(index)) !=
                  LOK_AMBIENT_NONE,
                  "every room should have an ambient particle mood");
    }
}

/* ------------------------------------------------------------------ */

static void test_demo(void)
{
    static lok_game first;
    static lok_game second;
    lok_demo demo_a;
    lok_demo demo_b;
    int tick;
    bool same = true;
    CHECK(lok_demo_start(&demo_a, &first) && lok_demo_start(&demo_b, &second),
          "the demo could not start");
    for (tick = 0; tick < LOK_SIMULATION_HZ * 30; ++tick) {
        lok_input a;
        lok_input b;
        lok_demo_pilot(&demo_a, &first, &a, LOK_TICK_SECONDS);
        lok_demo_pilot(&demo_b, &second, &b, LOK_TICK_SECONDS);
        same &= memcmp(&a, &b, sizeof a) == 0;
        lok_game_update(&first, &a, LOK_TICK_SECONDS);
        lok_game_update(&second, &b, LOK_TICK_SECONDS);
        (void)lok_demo_advance(&demo_a, &first, LOK_TICK_SECONDS);
        (void)lok_demo_advance(&demo_b, &second, LOK_TICK_SECONDS);
        CHECK(first.vitality > 0, "the demo pilot must never go down");
    }
    CHECK(same && first.player_x == second.player_x &&
          first.current_room == second.current_room,
          "the demo pilot must be deterministic");
    CHECK(demo_a.stage > 0u, "the demo should move through its tour");
    CHECK(lok_showcase_demo_test() == 0, "the full demo tour failed");
}

/* ------------------------------------------------------------------ */

static void test_hit_testing(void)
{
    lok_renderer renderer;
    float room_x;
    float room_y;
    int hit;
    size_t index;
    if (!lok_renderer_init(&renderer, 1280, 800)) {
        CHECK(false, "renderer init");
        return;
    }
    CHECK(lok_showcase_render(&renderer, "title"), "title renders");
    CHECK(renderer.hit_count >= (size_t)LOK_TITLE_ITEM_COUNT,
          "every title row should be clickable");
    for (index = 0u; index < renderer.hit_count; ++index) {
        const lok_hit_rect *rect = &renderer.hits[index];
        hit = lok_renderer_hit_test(&renderer, rect->x + rect->width / 2,
                                    rect->y + rect->height / 2);
        CHECK(hit == rect->id, "a click in a row's centre hits that row");
        CHECK(rect->x >= 0 && rect->y >= 0 &&
              rect->x + rect->width <= renderer.width &&
              rect->y + rect->height <= renderer.height,
              "hit rectangles stay on screen");
    }
    CHECK(lok_renderer_hit_test(&renderer, -5, -5) < 0,
          "a click off screen hits nothing");

    CHECK(lok_showcase_render(&renderer, "settings"), "settings render");
    {
        bool decrement = false;
        bool increment = false;
        bool back = false;
        for (index = 0u; index < renderer.hit_count; ++index) {
            int id = renderer.hits[index].id;
            decrement |= LOK_HIT_KIND(id) == 0x100;
            increment |= LOK_HIT_KIND(id) == 0x200;
            back |= id == LOK_HIT_BACK;
        }
        CHECK(decrement && increment && back,
              "settings rows need arrows and a back button");
    }

    CHECK(lok_showcase_render(&renderer, "play"), "play renders");
    CHECK(!lok_renderer_screen_to_room(&renderer, 2, 2, &room_x, &room_y),
          "the HUD is not part of the room");
    CHECK(lok_renderer_screen_to_room(&renderer, renderer.width / 2,
                                      renderer.height / 2 + 30, &room_x,
                                      &room_y) &&
          room_x > 200.0f && room_x < 312.0f && room_y > 100.0f &&
          room_y < (float)LOK_ROOM_HEIGHT,
          "the centre of the screen maps into the middle of the room");
    lok_renderer_destroy(&renderer);
}

static void test_screens_render(void)
{
    lok_renderer renderer;
    size_t index;
    if (!lok_renderer_init(&renderer, 640, 400)) {
        CHECK(false, "renderer init at the minimum size");
        return;
    }
    for (index = 0u; index < lok_showcase_count(); ++index) {
        lok_layout_guard_reset();
        CHECK(lok_showcase_render(&renderer, lok_showcase_name(index)),
              "a showcase screen failed to render");
        CHECK(lok_renderer_hash(&renderer) != 0u, "blank frame");
        {
            const char *worst = "";
            int overrun = 0;
            int violations = lok_layout_guard_violations(&worst, &overrun);
            if (violations != 0)
                (void)fprintf(stderr, "  %s at 640x400: %s\n",
                              lok_showcase_name(index), worst);
            CHECK(violations == 0,
                  "front-end text must fit its panel at 640x400");
        }
    }
    lok_renderer_destroy(&renderer);
}

/*
 * The text guard measures width only. Check height too: at every window
 * size the layout test covers, each front-end screen keeps every clickable
 * row on screen (QUIT used to fall off the title at 1000x650).
 */
static void test_screens_fit_vertically(void)
{
    static const struct { int width; int height; } sizes[] = {
        {600, 360}, {630, 378}, {640, 400}, {800, 500},
        {960, 600}, {1000, 650}, {1024, 768},
        {1152, 720}, {1280, 800}, {1366, 768}, {1600, 900}, {1600, 1000},
        {1920, 1080},
    };
    size_t size_index;
    for (size_index = 0u; size_index < sizeof sizes / sizeof sizes[0];
         ++size_index) {
        lok_renderer renderer;
        size_t index;
        if (!lok_renderer_init(&renderer, sizes[size_index].width,
                               sizes[size_index].height)) {
            CHECK(false, "renderer init");
            continue;
        }
        for (index = 0u; index < lok_showcase_count(); ++index) {
            size_t hit;
            bool inside = true;
            CHECK(lok_showcase_render(&renderer, lok_showcase_name(index)),
                  "a showcase screen failed to render");
            for (hit = 0u; hit < renderer.hit_count; ++hit) {
                const lok_hit_rect *rect = &renderer.hits[hit];
                inside &= rect->x >= 0 && rect->y >= 0 &&
                          rect->x + rect->width <= renderer.width &&
                          rect->y + rect->height <= renderer.height;
            }
            if (!inside)
                (void)fprintf(stderr, "  %s at %dx%d: a row is off screen\n",
                              lok_showcase_name(index),
                              sizes[size_index].width,
                              sizes[size_index].height);
            CHECK(inside, "every clickable row must be on screen");
        }
        lok_renderer_destroy(&renderer);
    }
}

/* Device names select a layout; stored slots stay xpad positions. */
static void test_gamepad_layouts(void)
{
    CHECK(lok_gamepad_canonical_button(NULL, 0) == 0, "missing name is xpad");
    CHECK(lok_gamepad_canonical_button("", 3) == 3, "empty name is xpad");
    CHECK(lok_gamepad_canonical_axis("Unknown Pad", 6) == 6,
          "unknown name keeps the xpad d-pad");
    CHECK(lok_gamepad_canonical_button(
              "Microsoft X-Box 360 pad", 3) == 3,
          "xpad north stays inventory");
    CHECK(lok_gamepad_canonical_button(
              "Microsoft X-Box pad", 3) == 2,
          "original Xbox west is the tool button");
    CHECK(lok_gamepad_canonical_button(
              "Microsoft X-Box pad", 4) == 3,
          "original Xbox north is inventory");
    CHECK(lok_gamepad_canonical_button(
              "Microsoft X-Box pad", 5) < 0,
          "original Xbox has no bumper in that slot");
    CHECK(lok_gamepad_canonical_button(
              "Sony Interactive Entertainment DualSense Wireless Controller",
              2) == 3,
          "DualSense triangle is inventory");
    CHECK(lok_gamepad_canonical_button(
              "Sony Interactive Entertainment DualSense Wireless Controller",
              3) == 2,
          "DualSense square is the tool button");
    CHECK(lok_gamepad_canonical_button(
              "Sony Interactive Entertainment Wireless Controller", 8) == 6,
          "DualShock share is the map button");
    CHECK(lok_gamepad_canonical_button(
              "Sony Interactive Entertainment Wireless Controller", 6) < 0,
          "DualShock digital trigger is not a named button");
    CHECK(lok_gamepad_canonical_button(
              "Nintendo Switch Pro Controller", 0) == 0,
          "Switch south confirms");
    CHECK(lok_gamepad_canonical_button(
              "Nintendo Switch Pro Controller", 2) == 3,
          "Switch north is inventory");
    CHECK(lok_gamepad_canonical_button(
              "Nintendo Switch Pro Controller", 5) == 4,
          "Switch left bumper is previous tool");
    CHECK(lok_gamepad_canonical_button(
              "Pro Controller", 4) < 0,
          "Switch capture is not a named button");
    CHECK(lok_gamepad_canonical_axis(
              "Nintendo Switch Pro Controller", 2) == 3,
          "Switch right stick X lands on the right-stick slot");
    CHECK(lok_gamepad_canonical_axis(
              "Nintendo Switch Pro Controller", 4) == 6,
          "Switch d-pad X lands on the d-pad slot");
    CHECK(lok_gamepad_canonical_axis(
              "Nintendo Switch Pro Controller", 6) < 0,
          "Switch has no trigger axis");
    CHECK(lok_gamepad_canonical_button(
              "8BitDo Pro 2 Wired Controller", 2) == 2,
          "8BitDo XInput keeps the xpad west button");
    CHECK(lok_gamepad_canonical_button(
              "8BitDo SN30 Pro", 2) == 3,
          "8BitDo Switch mode uses the Pro Controller north button");
}

int main(void)
{
    test_gamepad_layouts();
    test_settings_text();
    test_settings_adjust();
    test_settings_disk();
    test_difficulty();
    test_boss_titles();
    test_enemy_ai();
    test_shell_title();
    test_shell_settings_and_pause();
    test_shell_idle_demo();
    test_slot_summary();
    test_fx();
    test_demo();
    test_hit_testing();
    test_screens_render();
    test_screens_fit_vertically();
    if (failures != 0) {
        (void)fprintf(stderr, "FAIL: %d of %d overhaul checks\n", failures,
                      checks);
        return 1;
    }
    (void)printf("PASS: %d overhaul checks: gamepad layouts, settings text and disk, "
                 "difficulty, enemy AI, guardian titles, title/slot/settings/pause "
                 "flows, idle demo, slot summaries, effects, demo pilot, "
                 "hit testing, front-end layout at 640x400, rows on screen at "
                 "13 sizes\n", checks);
    return 0;
}
