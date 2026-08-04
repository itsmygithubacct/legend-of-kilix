# Common Roads source suite

`common-roads.mp3` is the original source suite for the adaptive Legend of
Kilix score. It was generated on 2026-07-26 with MiniMax Music `music-2.5+` in
instrumental mode at 44,100 Hz and 256 kb/s. No reference audio, lyrics,
vocals, or commercial melody was supplied.

The project-authored generation prompt was:

> Original instrumental video-game exploration theme for an offbeat
> post-industrial cat wanderer called Kilix. Warm adventurous psychedelic
> folk-electronica with a memorable four-note rising spark motif, plucked
> dulcimer and guitar, hand percussion, woody bass, luminous analog
> synthesizers, and occasional restrained brass. Cinematic but playful, rich
> organic studio production, moderate 104 BPM in D minor with hopeful modal
> shifts. Designed as seamless background music: immediate musical opening,
> steady energy, no long intro, no finale or fade, no vocals, no lyrics, and no
> sound effects. A cohesive soundtrack suite with distinct exploration, town,
> mystery, and action passages.

`tools/generate_audio.py` decodes phrase-aligned sections, folds the material
after each boundary over its opening phrase, downmixes to the runtime's mono
PCM contract, and masters the title, settlement, Echo, lair, overworld, boss,
and minigame loops. The exact source hash and byte count are pinned in
`assets/audio/provenance.json`.
