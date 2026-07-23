#include "legend_of_kilix.h"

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
     "assets/audio/sfx/pickup/charge_refill_02.wav", 1.0f, 1.0f, false}
};

bool lok_audio_init(lok_audio *audio, bool live)
{
    kilix_game_audio_options options;
    char error[160];
    if (!audio) return false;
    (void)memset(audio, 0, sizeof *audio);
    kilix_game_audio_options_init(&options);
    options.cue_count = LOK_AUDIO_CUE_COUNT;
    options.random_seed = UINT32_C(0x10ca710);
    options.data.environment_variable = "LOK_ASSET_ROOT";
    options.data.local_root = ".";
    options.cues = LOK_AUDIO_SPECS;
    options.cue_spec_count =
        sizeof LOK_AUDIO_SPECS / sizeof LOK_AUDIO_SPECS[0];
    options.mixer.offline = !live;
    options.require_mixer = !live;
    return kilix_game_audio_init(&audio->runtime, &options,
                                 error, sizeof error);
}

void lok_audio_play(lok_audio *audio, lok_audio_cue cue)
{
    if (!audio || cue < LOK_AUDIO_RIFLE_BUTT ||
        cue >= LOK_AUDIO_CUE_COUNT)
        return;
    (void)kilix_game_audio_play(&audio->runtime, (uint32_t)cue,
                                KILIX_GAME_AUDIO_BUS_SFX, 1.0f, 1.0f);
}

void lok_audio_update(lok_audio *audio, float seconds)
{
    if (audio) kilix_game_audio_update(&audio->runtime, seconds);
}

void lok_audio_shutdown(lok_audio *audio)
{
    if (!audio) return;
    kilix_game_audio_shutdown(&audio->runtime);
    (void)memset(audio, 0, sizeof *audio);
}

bool lok_audio_selftest(size_t *loaded_cues, size_t *loaded_variants)
{
    lok_audio audio;
    int16_t output[8192];
    size_t index;
    bool nonzero = false;
    uint32_t cue;
    if (loaded_cues) *loaded_cues = 0u;
    if (loaded_variants) *loaded_variants = 0u;
    if (!lok_audio_init(&audio, false)) return false;
    if (audio.runtime.loaded_cues != LOK_AUDIO_CUE_COUNT ||
        audio.runtime.loaded_variants !=
            sizeof LOK_AUDIO_SPECS / sizeof LOK_AUDIO_SPECS[0]) {
        lok_audio_shutdown(&audio);
        return false;
    }
    for (cue = 0u; cue < LOK_AUDIO_CUE_COUNT; ++cue)
        lok_audio_play(&audio, (lok_audio_cue)cue);
    (void)memset(output, 0, sizeof output);
    pcmmix_mix_block(&audio.runtime.mixer, output,
                     sizeof output / sizeof output[0]);
    for (index = 0u; index < sizeof output / sizeof output[0]; ++index)
        if (output[index] != 0) nonzero = true;
    if (loaded_cues) *loaded_cues = audio.runtime.loaded_cues;
    if (loaded_variants) *loaded_variants = audio.runtime.loaded_variants;
    lok_audio_shutdown(&audio);
    return nonzero;
}
