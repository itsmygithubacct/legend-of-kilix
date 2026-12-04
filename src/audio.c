#include "legend_of_kilix.h"

#include <stdio.h>

#include <string.h>

static const kilix_game_audio_cue_spec LOK_AUDIO_SPECS[] = {
    {LOK_AUDIO_RIFLE_BUTT, 0u,
     "assets/audio/sfx/combat/rifle_butt_swing_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_RIFLE_BUTT, 1u,
     "assets/audio/sfx/combat/rifle_butt_swing_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_RIFLE_BUTT, 2u,
     "assets/audio/sfx/combat/rifle_butt_swing_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_RIFLE_BUTT, 3u,
     "assets/audio/sfx/combat/rifle_butt_swing_04.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_RIFLE_BUTT, 4u,
     "assets/audio/sfx/combat/rifle_butt_swing_05.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_LASER, 0u,
     "assets/audio/sfx/combat/laser_launch_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_LASER, 1u,
     "assets/audio/sfx/combat/laser_launch_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_LASER, 2u,
     "assets/audio/sfx/combat/laser_launch_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_LASER, 3u,
     "assets/audio/sfx/combat/laser_launch_04.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_LASER, 4u,
     "assets/audio/sfx/combat/laser_launch_05.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_HURT, 0u,
     "assets/audio/sfx/combat/kilix_hurt_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_HURT, 1u,
     "assets/audio/sfx/combat/kilix_hurt_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_HURT, 2u,
     "assets/audio/sfx/combat/kilix_hurt_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_HURT, 3u,
     "assets/audio/sfx/combat/kilix_hurt_04.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_HURT, 4u,
     "assets/audio/sfx/combat/kilix_hurt_05.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_EMITTER, 0u,
     "assets/audio/sfx/pickup/beam_emitter.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_REFILL, 0u,
     "assets/audio/sfx/pickup/charge_refill_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_REFILL, 1u,
     "assets/audio/sfx/pickup/charge_refill_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_UI_CONFIRM, 0u,
     "assets/audio/sfx/ui/confirm_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_UI_CONFIRM, 1u,
     "assets/audio/sfx/ui/confirm_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_UI_CANCEL, 0u,
     "assets/audio/sfx/ui/cancel.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_UI_CURSOR, 0u,
     "assets/audio/sfx/ui/cursor_move_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_UI_CURSOR, 1u,
     "assets/audio/sfx/ui/cursor_move_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_UI_CURSOR, 2u,
     "assets/audio/sfx/ui/cursor_move_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_UI_DIALOGUE, 0u,
     "assets/audio/sfx/ui/dialogue_open.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_UI_SAVE, 0u,
     "assets/audio/sfx/ui/save_complete.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_UI_INVENTORY_OPEN, 0u,
     "assets/audio/sfx/ui/inventory_open.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_UI_INVENTORY_CLOSE, 0u,
     "assets/audio/sfx/ui/inventory_close.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_UI_MAP_OPEN, 0u,
     "assets/audio/sfx/ui/map_open.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_UI_MAP_CLOSE, 0u,
     "assets/audio/sfx/ui/map_close.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_UI_ERROR, 0u,
     "assets/audio/sfx/ui/error.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_SPARK, 0u,
     "assets/audio/sfx/pickup/spark_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_SPARK, 1u,
     "assets/audio/sfx/pickup/spark_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_SPARK, 2u,
     "assets/audio/sfx/pickup/spark_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_SPARK, 3u,
     "assets/audio/sfx/pickup/spark_04.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_TOOL, 0u,
     "assets/audio/sfx/pickup/tool_acquired.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_KEY, 0u,
     "assets/audio/sfx/pickup/circuit_key_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_KEY, 1u,
     "assets/audio/sfx/pickup/circuit_key_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_SHOP_OPEN, 0u,
     "assets/audio/sfx/service/shop_open.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PURCHASE, 0u,
     "assets/audio/sfx/service/purchase_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PURCHASE, 1u,
     "assets/audio/sfx/service/purchase_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PURCHASE_DENIED, 0u,
     "assets/audio/sfx/service/purchase_denied_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PURCHASE_DENIED, 1u,
     "assets/audio/sfx/service/purchase_denied_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_ENEMY_HIT, 0u,
     "assets/audio/sfx/combat/enemy_hit_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_ENEMY_HIT, 1u,
     "assets/audio/sfx/combat/enemy_hit_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_ENEMY_HIT, 2u,
     "assets/audio/sfx/combat/enemy_hit_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_ENEMY_HIT, 3u,
     "assets/audio/sfx/combat/enemy_hit_04.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_ENEMY_HIT, 4u,
     "assets/audio/sfx/combat/enemy_hit_05.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_ENEMY_DEFEAT, 0u,
     "assets/audio/sfx/combat/enemy_defeat_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_ENEMY_DEFEAT, 1u,
     "assets/audio/sfx/combat/enemy_defeat_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_ENEMY_DEFEAT, 2u,
     "assets/audio/sfx/combat/enemy_defeat_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_ENEMY_DEFEAT, 3u,
     "assets/audio/sfx/combat/enemy_defeat_04.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_ENEMY_DEFEAT, 4u,
     "assets/audio/sfx/combat/enemy_defeat_05.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_ENEMY_ATTACK, 0u,
     "assets/audio/sfx/combat/enemy_attack_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_ENEMY_ATTACK, 1u,
     "assets/audio/sfx/combat/enemy_attack_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_ENEMY_ATTACK, 2u,
     "assets/audio/sfx/combat/enemy_attack_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_ENEMY_ATTACK, 3u,
     "assets/audio/sfx/combat/enemy_attack_04.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_ENCOUNTER_CLEAR, 0u,
     "assets/audio/sfx/combat/encounter_clear_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_ENCOUNTER_CLEAR, 1u,
     "assets/audio/sfx/combat/encounter_clear_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_BOSS_DEFEAT, 0u,
     "assets/audio/sfx/boss/boss_defeat_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_BOSS_DEFEAT, 1u,
     "assets/audio/sfx/boss/boss_defeat_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_SCANNER, 0u,
     "assets/audio/sfx/tools/scanner_ping_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_SCANNER, 1u,
     "assets/audio/sfx/tools/scanner_ping_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_SCANNER, 2u,
     "assets/audio/sfx/tools/scanner_ping_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_CINDER, 0u,
     "assets/audio/sfx/tools/cinder_explode_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_CINDER, 1u,
     "assets/audio/sfx/tools/cinder_explode_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_CINDER, 2u,
     "assets/audio/sfx/tools/cinder_explode_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_CINDER, 3u,
     "assets/audio/sfx/tools/cinder_explode_04.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_FORGE, 0u,
     "assets/audio/sfx/tools/forge_slam_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_FORGE, 1u,
     "assets/audio/sfx/tools/forge_slam_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_FORGE, 2u,
     "assets/audio/sfx/tools/forge_slam_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_FORGE, 3u,
     "assets/audio/sfx/tools/forge_slam_04.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_MAGLINE, 0u,
     "assets/audio/sfx/tools/magline_latch_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_MAGLINE, 1u,
     "assets/audio/sfx/tools/magline_latch_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_MAGLINE, 2u,
     "assets/audio/sfx/tools/magline_latch_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_MAGLINE, 3u,
     "assets/audio/sfx/tools/magline_latch_04.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_PRISM, 0u,
     "assets/audio/sfx/tools/prism_cast_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_PRISM, 1u,
     "assets/audio/sfx/tools/prism_cast_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_PRISM, 2u,
     "assets/audio/sfx/tools/prism_cast_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_PRISM, 3u,
     "assets/audio/sfx/tools/prism_cast_04.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_ARCSTEP, 0u,
     "assets/audio/sfx/movement/arcstep_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_ARCSTEP, 1u,
     "assets/audio/sfx/movement/arcstep_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_ARCSTEP, 2u,
     "assets/audio/sfx/movement/arcstep_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TOOL_ARCSTEP, 3u,
     "assets/audio/sfx/movement/arcstep_04.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PHASE_ENTER, 0u,
     "assets/audio/sfx/tools/phase_enter_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PHASE_ENTER, 1u,
     "assets/audio/sfx/tools/phase_enter_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PHASE_ENTER, 2u,
     "assets/audio/sfx/tools/phase_enter_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PHASE_RETURN, 0u,
     "assets/audio/sfx/tools/phase_return_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PHASE_RETURN, 1u,
     "assets/audio/sfx/tools/phase_return_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PHASE_RETURN, 2u,
     "assets/audio/sfx/tools/phase_return_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TRANSIT, 0u,
     "assets/audio/sfx/tools/transit_arrive_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_TRANSIT, 1u,
     "assets/audio/sfx/tools/transit_arrive_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_DOOR_OPEN, 0u,
     "assets/audio/sfx/world/door_open_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_DOOR_OPEN, 1u,
     "assets/audio/sfx/world/door_open_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_DOOR_OPEN, 2u,
     "assets/audio/sfx/world/door_open_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_DOOR_LOCKED, 0u,
     "assets/audio/sfx/world/door_locked_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_DOOR_LOCKED, 1u,
     "assets/audio/sfx/world/door_locked_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_MINIGAME_START, 0u,
     "assets/audio/sfx/minigame/start.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_MINIGAME_SCORE, 0u,
     "assets/audio/sfx/minigame/score_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_MINIGAME_SCORE, 1u,
     "assets/audio/sfx/minigame/score_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_MINIGAME_SCORE, 2u,
     "assets/audio/sfx/minigame/score_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_MINIGAME_SCORE, 3u,
     "assets/audio/sfx/minigame/score_04.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_MINIGAME_MEDAL, 0u,
     "assets/audio/sfx/minigame/medal_gold.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_MINIGAME_FAIL, 0u,
     "assets/audio/sfx/minigame/fail.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_BOSS_PHASE, 0u,
     "assets/audio/sfx/boss/boss_phase_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_BOSS_PHASE, 1u,
     "assets/audio/sfx/boss/boss_phase_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_BEACON_RESTORED, 0u,
     "assets/audio/sfx/world/beacon_restored.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_OBJECTIVE, 0u,
     "assets/audio/sfx/ui/objective_update.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_AMBIENCE_EMBERCROSS, 0u,
     "assets/audio/ambience/embercross_01.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_EMBERCROSS, 1u,
     "assets/audio/ambience/embercross_02.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_SOOTBLOOM, 0u,
     "assets/audio/ambience/sootbloom_01.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_SOOTBLOOM, 1u,
     "assets/audio/ambience/sootbloom_02.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_COPPERWASH, 0u,
     "assets/audio/ambience/copperwash_01.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_COPPERWASH, 1u,
     "assets/audio/ambience/copperwash_02.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_GLASSWIND, 0u,
     "assets/audio/ambience/glasswind_01.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_GLASSWIND, 1u,
     "assets/audio/ambience/glasswind_02.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_CINDERRAIL, 0u,
     "assets/audio/ambience/cinderrail_01.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_CINDERRAIL, 1u,
     "assets/audio/ambience/cinderrail_02.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_FROSTLINE, 0u,
     "assets/audio/ambience/frostline_01.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_FROSTLINE, 1u,
     "assets/audio/ambience/frostline_02.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_ECHO_LAYER, 0u,
     "assets/audio/ambience/echo_layer_01.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_ECHO_LAYER, 1u,
     "assets/audio/ambience/echo_layer_02.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_SETTLEMENT, 0u,
     "assets/audio/ambience/settlement_01.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_SETTLEMENT, 1u,
     "assets/audio/ambience/settlement_02.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_LAIR, 0u,
     "assets/audio/ambience/lair_01.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_LAIR, 1u,
     "assets/audio/ambience/lair_02.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_BOSS_ARENA, 0u,
     "assets/audio/ambience/boss_arena_01.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_BOSS_ARENA, 1u,
     "assets/audio/ambience/boss_arena_02.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_BEACON_HEARTH, 0u,
     "assets/audio/ambience/beacon_hearth_01.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_AMBIENCE_BEACON_HEARTH, 1u,
     "assets/audio/ambience/beacon_hearth_02.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_MUSIC_TITLE, 0u,
     "assets/audio/music/title.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_MUSIC_OVERWORLD, 0u,
     "assets/audio/music/overworld.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_MUSIC_SETTLEMENT, 0u,
     "assets/audio/music/settlement.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_MUSIC_LAIR, 0u,
     "assets/audio/music/lair.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_MUSIC_BOSS, 0u,
     "assets/audio/music/boss.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_MUSIC_ECHO, 0u,
     "assets/audio/music/echo.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_MUSIC_MINIGAME, 0u,
     "assets/audio/music/minigame.wav", 1.0f, 1.0f, true},
    {LOK_AUDIO_MUSIC_DEFEAT, 0u,
     "assets/audio/music/defeat.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_MUSIC_VICTORY, 0u,
     "assets/audio/music/victory.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_STEP_DIRT, 0u,
     "assets/audio/sfx/movement/step_dirt_01.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_DIRT, 1u,
     "assets/audio/sfx/movement/step_dirt_02.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_DIRT, 2u,
     "assets/audio/sfx/movement/step_dirt_03.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_DIRT, 3u,
     "assets/audio/sfx/movement/step_dirt_04.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_GRASS, 0u,
     "assets/audio/sfx/movement/step_grass_01.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_GRASS, 1u,
     "assets/audio/sfx/movement/step_grass_02.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_GRASS, 2u,
     "assets/audio/sfx/movement/step_grass_03.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_GRASS, 3u,
     "assets/audio/sfx/movement/step_grass_04.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_GRAVEL, 0u,
     "assets/audio/sfx/movement/step_gravel_01.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_GRAVEL, 1u,
     "assets/audio/sfx/movement/step_gravel_02.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_GRAVEL, 2u,
     "assets/audio/sfx/movement/step_gravel_03.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_GRAVEL, 3u,
     "assets/audio/sfx/movement/step_gravel_04.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_STONE, 0u,
     "assets/audio/sfx/movement/step_stone_01.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_STONE, 1u,
     "assets/audio/sfx/movement/step_stone_02.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_STONE, 2u,
     "assets/audio/sfx/movement/step_stone_03.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_STONE, 3u,
     "assets/audio/sfx/movement/step_stone_04.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_WOOD, 0u,
     "assets/audio/sfx/movement/step_wood_01.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_WOOD, 1u,
     "assets/audio/sfx/movement/step_wood_02.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_WOOD, 2u,
     "assets/audio/sfx/movement/step_wood_03.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_WOOD, 3u,
     "assets/audio/sfx/movement/step_wood_04.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_SNOW, 0u,
     "assets/audio/sfx/movement/step_snow_01.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_SNOW, 1u,
     "assets/audio/sfx/movement/step_snow_02.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_SNOW, 2u,
     "assets/audio/sfx/movement/step_snow_03.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_SNOW, 3u,
     "assets/audio/sfx/movement/step_snow_04.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_METAL, 0u,
     "assets/audio/sfx/movement/step_metal_01.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_METAL, 1u,
     "assets/audio/sfx/movement/step_metal_02.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_METAL, 2u,
     "assets/audio/sfx/movement/step_metal_03.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_STEP_METAL, 3u,
     "assets/audio/sfx/movement/step_metal_04.wav", 0.7f, 1.0f, false},
    {LOK_AUDIO_LASER_IMPACT_ENEMY, 0u,
     "assets/audio/sfx/combat/laser_impact_enemy_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_LASER_IMPACT_ENEMY, 1u,
     "assets/audio/sfx/combat/laser_impact_enemy_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_LASER_IMPACT_ENEMY, 2u,
     "assets/audio/sfx/combat/laser_impact_enemy_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_LASER_IMPACT_ENEMY, 3u,
     "assets/audio/sfx/combat/laser_impact_enemy_04.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_LASER_IMPACT_ENEMY, 4u,
     "assets/audio/sfx/combat/laser_impact_enemy_05.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_LASER_IMPACT_STONE, 0u,
     "assets/audio/sfx/combat/laser_impact_stone_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_LASER_IMPACT_STONE, 1u,
     "assets/audio/sfx/combat/laser_impact_stone_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_LASER_IMPACT_STONE, 2u,
     "assets/audio/sfx/combat/laser_impact_stone_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_LASER_IMPACT_STONE, 3u,
     "assets/audio/sfx/combat/laser_impact_stone_04.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_RIFLE_BUTT_HIT_ENEMY, 0u,
     "assets/audio/sfx/combat/rifle_butt_hit_enemy_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_RIFLE_BUTT_HIT_ENEMY, 1u,
     "assets/audio/sfx/combat/rifle_butt_hit_enemy_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_RIFLE_BUTT_HIT_ENEMY, 2u,
     "assets/audio/sfx/combat/rifle_butt_hit_enemy_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_RIFLE_BUTT_HIT_ENEMY, 3u,
     "assets/audio/sfx/combat/rifle_butt_hit_enemy_04.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_RIFLE_BUTT_HIT_ENEMY, 4u,
     "assets/audio/sfx/combat/rifle_butt_hit_enemy_05.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_RIFLE_BUTT_HIT_STONE, 0u,
     "assets/audio/sfx/combat/rifle_butt_hit_stone_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_RIFLE_BUTT_HIT_STONE, 1u,
     "assets/audio/sfx/combat/rifle_butt_hit_stone_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_RIFLE_BUTT_HIT_STONE, 2u,
     "assets/audio/sfx/combat/rifle_butt_hit_stone_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_RIFLE_BUTT_HIT_STONE, 3u,
     "assets/audio/sfx/combat/rifle_butt_hit_stone_04.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_DRY_SHOT, 0u,
     "assets/audio/sfx/combat/dry_disabled_shot_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_DRY_SHOT, 1u,
     "assets/audio/sfx/combat/dry_disabled_shot_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_DRY_SHOT, 2u,
     "assets/audio/sfx/combat/dry_disabled_shot_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_VITALITY, 0u,
     "assets/audio/sfx/pickup/vitality_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_VITALITY, 1u,
     "assets/audio/sfx/pickup/vitality_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_VITALITY, 2u,
     "assets/audio/sfx/pickup/vitality_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_CHARGE, 0u,
     "assets/audio/sfx/pickup/charge_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_CHARGE, 1u,
     "assets/audio/sfx/pickup/charge_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_CHARGE, 2u,
     "assets/audio/sfx/pickup/charge_03.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_CHARGE, 3u,
     "assets/audio/sfx/pickup/charge_04.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_RELAY_SIGIL, 0u,
     "assets/audio/sfx/pickup/relay_sigil.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_BEACON_CORE, 0u,
     "assets/audio/sfx/pickup/beacon_core.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_HEARTH_CORE, 0u,
     "assets/audio/sfx/pickup/hearth_core.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_CORE_FRAGMENT, 0u,
     "assets/audio/sfx/pickup/core_fragment_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_CORE_FRAGMENT, 1u,
     "assets/audio/sfx/pickup/core_fragment_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_CAPACITOR_SHARD, 0u,
     "assets/audio/sfx/pickup/capacitor_shard_01.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_CAPACITOR_SHARD, 1u,
     "assets/audio/sfx/pickup/capacitor_shard_02.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_SITE_SCHEMATIC, 0u,
     "assets/audio/sfx/pickup/site_schematic.wav", 1.0f, 1.0f, false},
    {LOK_AUDIO_PICKUP_PULSE_LOCATOR, 0u,
     "assets/audio/sfx/pickup/pulse_locator.wav", 1.0f, 1.0f, false}
};

static const kilix_game_music_scene_spec LOK_MUSIC_SCENES[] = {
    {LOK_MUSIC_SCENE_TITLE, LOK_AUDIO_MUSIC_TITLE, 0u, 0.58f, true},
    {LOK_MUSIC_SCENE_OVERWORLD, LOK_AUDIO_MUSIC_OVERWORLD, 0u, 0.62f, true},
    {LOK_MUSIC_SCENE_SETTLEMENT, LOK_AUDIO_MUSIC_SETTLEMENT, 0u, 0.58f, true},
    {LOK_MUSIC_SCENE_LAIR, LOK_AUDIO_MUSIC_LAIR, 0u, 0.60f, true},
    {LOK_MUSIC_SCENE_BOSS, LOK_AUDIO_MUSIC_BOSS, 0u, 0.66f, true},
    {LOK_MUSIC_SCENE_ECHO, LOK_AUDIO_MUSIC_ECHO, 0u, 0.60f, true},
    {LOK_MUSIC_SCENE_MINIGAME,
     LOK_AUDIO_MUSIC_MINIGAME, 0u, 0.62f, true},
    {LOK_MUSIC_SCENE_DEFEAT,
     LOK_AUDIO_MUSIC_DEFEAT, 0u, 0.66f, false},
    {LOK_MUSIC_SCENE_VICTORY,
     LOK_AUDIO_MUSIC_VICTORY, 0u, 0.66f, false}};

/*
 * Partition the one authored spec table across the two banks. Keeping a
 * single table means cues are declared once, in one readable place, and the
 * split stays an implementation detail rather than something an author has
 * to remember.
 */
static size_t lok_audio_partition(kilix_game_audio_cue_spec *out,
                                  size_t capacity, bool overflow)
{
    size_t total = sizeof LOK_AUDIO_SPECS / sizeof LOK_AUDIO_SPECS[0];
    size_t count = 0u;
    size_t index;

    for (index = 0u; index < total && count < capacity; ++index) {
        uint32_t cue = LOK_AUDIO_SPECS[index].cue;
        bool beyond = cue >= (uint32_t)LOK_AUDIO_BANK_SPLIT;
        if (beyond != overflow) {
            continue;
        }
        out[count] = LOK_AUDIO_SPECS[index];
        if (overflow) {
            out[count].cue = cue - (uint32_t)LOK_AUDIO_BANK_SPLIT;
        }
        count += 1u;
    }
    return count;
}

bool lok_audio_init(lok_audio *audio, bool live)
{
    kilix_game_audio_options options;
    kilix_game_audio_cue_spec specs[
        sizeof LOK_AUDIO_SPECS / sizeof LOK_AUDIO_SPECS[0]];
    char error[160];
    size_t spec_count;
    bool ready;
    if (!audio) return false;
    (void)memset(audio, 0, sizeof *audio);

    spec_count = lok_audio_partition(specs, sizeof specs / sizeof specs[0],
                                     false);
    kilix_game_audio_options_init(&options);
    options.cue_count =
        LOK_AUDIO_CUE_COUNT < LOK_AUDIO_BANK_SPLIT ?
        (uint32_t)LOK_AUDIO_CUE_COUNT : (uint32_t)LOK_AUDIO_BANK_SPLIT;
    options.random_seed = UINT32_C(0x10ca710);
    options.data.environment_variable = "LOK_ASSET_ROOT";
    options.data.local_root = ".";
    options.cues = specs;
    options.cue_spec_count = spec_count;
    options.scenes = LOK_MUSIC_SCENES;
    options.scene_count =
        sizeof LOK_MUSIC_SCENES / sizeof LOK_MUSIC_SCENES[0];
    options.mixer.output_channels = 2u;
    options.mixer.offline = !live;
    options.require_mixer = !live;
    error[0] = '\0';
    ready = kilix_game_audio_init(&audio->runtime, &options,
                                  error, sizeof error);
    if (!ready) {
        (void)fprintf(stderr,
                      "legend-of-kilix: audio bank did not load: %s\n",
                      error[0] != '\0' ? error : "no reason given");
        return false;
    }
    if (LOK_AUDIO_CUE_COUNT <= LOK_AUDIO_BANK_SPLIT) {
        return true;
    }

    spec_count = lok_audio_partition(specs, sizeof specs / sizeof specs[0],
                                     true);
    kilix_game_audio_options_init(&options);
    options.cue_count =
        (uint32_t)(LOK_AUDIO_CUE_COUNT - LOK_AUDIO_BANK_SPLIT);
    options.random_seed = UINT32_C(0x10ca711);
    options.data.environment_variable = "LOK_ASSET_ROOT";
    options.data.local_root = ".";
    options.cues = specs;
    options.cue_spec_count = spec_count;
    /* No scenes: music lives entirely in the first bank. */
    options.scenes = NULL;
    options.scene_count = 0u;
    options.mixer.output_channels = 2u;
    options.mixer.offline = !live;
    options.require_mixer = !live;
    error[0] = '\0';
    audio->overflow_ready = kilix_game_audio_init(
        &audio->overflow, &options, error, sizeof error);
    if (!audio->overflow_ready) {
        (void)fprintf(
            stderr,
            "legend-of-kilix: second audio bank did not load: %s\n",
            error[0] != '\0' ? error : "no reason given");
        if (LOK_AUDIO_CUE_COUNT - LOK_AUDIO_BANK_SPLIT >
            PCMMIX_BANK_CUES_MAX) {
            (void)fprintf(
                stderr,
                "legend-of-kilix: %d cues past the split, but a bank holds "
                "%u\n",
                (int)(LOK_AUDIO_CUE_COUNT - LOK_AUDIO_BANK_SPLIT),
                (unsigned)PCMMIX_BANK_CUES_MAX);
        }
    }
    return true;
}

/* The bank a cue lives in, and its index inside that bank. */
static kilix_game_audio *lok_audio_bank(lok_audio *audio, lok_audio_cue cue,
                                        uint32_t *local)
{
    if (cue < LOK_AUDIO_BANK_SPLIT) {
        if (local != NULL) *local = (uint32_t)cue;
        return &audio->runtime;
    }
    if (!audio->overflow_ready) {
        return NULL;
    }
    if (local != NULL) {
        *local = (uint32_t)cue - (uint32_t)LOK_AUDIO_BANK_SPLIT;
    }
    return &audio->overflow;
}

void lok_audio_play_pan(lok_audio *audio, lok_audio_cue cue, float pan)
{
    kilix_game_audio_bus bus = KILIX_GAME_AUDIO_BUS_SFX;
    kilix_game_audio *bank;
    uint32_t local = 0u;
    if (!audio || cue < LOK_AUDIO_RIFLE_BUTT ||
        cue >= LOK_AUDIO_CUE_COUNT)
        return;
    if (cue >= LOK_AUDIO_UI_CONFIRM &&
        cue <= LOK_AUDIO_UI_SAVE)
        bus = KILIX_GAME_AUDIO_BUS_UI;
    else if (cue == LOK_AUDIO_OBJECTIVE)
        bus = KILIX_GAME_AUDIO_BUS_UI;
    else if (cue >= LOK_AUDIO_MUSIC_TITLE &&
             cue <= LOK_AUDIO_MUSIC_VICTORY)
        bus = KILIX_GAME_AUDIO_BUS_MUSIC;
    else if (cue >= LOK_AUDIO_AMBIENCE_EMBERCROSS &&
             cue < LOK_AUDIO_MUSIC_TITLE)
        bus = KILIX_GAME_AUDIO_BUS_AMBIENCE;
    bank = lok_audio_bank(audio, cue, &local);
    if (bank == NULL) return;
    (void)kilix_game_audio_play_pan(bank, local, bus, 1.0f, 1.0f, pan);
}

void lok_audio_play(lok_audio *audio, lok_audio_cue cue)
{
    lok_audio_play_pan(audio, cue, 0.0f);
}

/*
 * Region ambience. One bed loops at a time and only restarts when the region
 * actually changes, so walking between rooms of the same place does not
 * retrigger the loop under the player.
 */
void lok_audio_set_ambience(lok_audio *audio, lok_audio_cue cue)
{
    if (audio == NULL || cue < LOK_AUDIO_AMBIENCE_EMBERCROSS ||
        cue >= LOK_AUDIO_MUSIC_TITLE) {
        return;
    }
    if (audio->ambience == cue) {
        return;
    }
    {
        uint32_t local = 0u;
        kilix_game_audio *bank = lok_audio_bank(audio, cue, &local);
        if (bank == NULL) return;
        audio->ambience = cue;
        (void)kilix_game_audio_loop(bank, local,
                                    KILIX_GAME_AUDIO_BUS_AMBIENCE,
                                    1.0f, 1.0f);
    }
}

bool lok_audio_set_scene(lok_audio *audio, lok_music_scene scene)
{
    return audio != NULL && scene >= LOK_MUSIC_SCENE_TITLE &&
           scene < LOK_MUSIC_SCENE_COUNT &&
           kilix_game_audio_set_scene(
               &audio->runtime, (uint32_t)scene);
}

void lok_audio_set_muted(lok_audio *audio, bool muted)
{
    if (audio == NULL) return;
    audio->muted = muted;
    kilix_game_audio_set_bus(
        &audio->runtime, KILIX_GAME_AUDIO_BUS_MASTER,
        muted ? 0.0f : 1.0f);
    /* Muting has to reach both banks or half the game stays audible. */
    if (audio->overflow_ready)
        kilix_game_audio_set_bus(
            &audio->overflow, KILIX_GAME_AUDIO_BUS_MASTER,
            muted ? 0.0f : 1.0f);
}

void lok_audio_set_volumes(lok_audio *audio, float music, float effects,
                           float ambience)
{
    kilix_game_audio *banks[2];
    size_t bank;
    if (audio == NULL) return;
    banks[0] = &audio->runtime;
    banks[1] = audio->overflow_ready ? &audio->overflow : NULL;
    for (bank = 0u; bank < 2u; ++bank) {
        if (banks[bank] == NULL) continue;
        kilix_game_audio_set_bus(banks[bank], KILIX_GAME_AUDIO_BUS_MUSIC,
                                 music);
        kilix_game_audio_set_bus(banks[bank], KILIX_GAME_AUDIO_BUS_SFX,
                                 effects);
        kilix_game_audio_set_bus(banks[bank], KILIX_GAME_AUDIO_BUS_UI,
                                 effects);
        kilix_game_audio_set_bus(banks[bank], KILIX_GAME_AUDIO_BUS_AMBIENCE,
                                 ambience);
    }
}

bool lok_audio_is_muted(const lok_audio *audio)
{
    return audio != NULL && audio->muted;
}

void lok_audio_update(lok_audio *audio, float seconds)
{
    if (!audio) return;
    kilix_game_audio_update(&audio->runtime, seconds);
    if (audio->overflow_ready)
        kilix_game_audio_update(&audio->overflow, seconds);
}

void lok_audio_shutdown(lok_audio *audio)
{
    if (!audio) return;
    kilix_game_audio_shutdown(&audio->runtime);
    if (audio->overflow_ready) {
        kilix_game_audio_shutdown(&audio->overflow);
        audio->overflow_ready = false;
    }
    (void)memset(audio, 0, sizeof *audio);
}

bool lok_audio_selftest(size_t *loaded_cues, size_t *loaded_variants)
{
    lok_audio audio;
    enum { frames = 8192 };
    int16_t output[frames * 2];
    size_t index;
    bool nonzero = false;
    uint32_t cue;
    if (loaded_cues) *loaded_cues = 0u;
    if (loaded_variants) *loaded_variants = 0u;
    if (!lok_audio_init(&audio, false)) return false;
    {
        size_t want_cues = LOK_AUDIO_CUE_COUNT;
        size_t want_variants =
            sizeof LOK_AUDIO_SPECS / sizeof LOK_AUDIO_SPECS[0];
        size_t got_cues = audio.runtime.loaded_cues;
        size_t got_variants = audio.runtime.loaded_variants;
        if (audio.overflow_ready) {
            got_cues += audio.overflow.loaded_cues;
            got_variants += audio.overflow.loaded_variants;
        }
        if (got_cues != want_cues || got_variants != want_variants) {
            (void)fprintf(
                stderr,
                "legend-of-kilix: banks loaded %zu cues and %zu variants, "
                "expected %zu and %zu\n",
                got_cues, got_variants, want_cues, want_variants);
            lok_audio_shutdown(&audio);
            return false;
        }
        if (loaded_cues) *loaded_cues = got_cues;
        if (loaded_variants) *loaded_variants = got_variants;
    }
    lok_audio_play_pan(&audio, LOK_AUDIO_ENEMY_ATTACK, 1.0f);
    pcmmix_mix_block(&audio.runtime.mixer, output, frames);
    double left = 0, right = 0;
    for (index = 0; index < frames; ++index) {
        left += (double)output[index * 2] * output[index * 2];
        right += (double)output[index * 2 + 1] * output[index * 2 + 1];
    }
    if (right <= left) {
        lok_audio_shutdown(&audio);
        return false;
    }
    for (cue = 0u; cue < LOK_AUDIO_CUE_COUNT; ++cue)
        lok_audio_play(&audio, (lok_audio_cue)cue);
    (void)memset(output, 0, sizeof output);
    pcmmix_mix_block(&audio.runtime.mixer, output, frames);
    for (index = 0u; index < sizeof output / sizeof output[0]; ++index)
        if (output[index] != 0) nonzero = true;
    if (audio.overflow_ready) {
        (void)memset(output, 0, sizeof output);
        pcmmix_mix_block(&audio.overflow.mixer, output, frames);
    }
    for (index = 0u; index < sizeof output / sizeof output[0]; ++index)
        if (output[index] != 0) nonzero = true;
    lok_audio_shutdown(&audio);
    return nonzero;
}
