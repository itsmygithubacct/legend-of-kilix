# Legend of Kilix audio library

This is the mastered production bank for Legend of Kilix. It contains 153
logical cues, 381 WAV variations and 29 measured seamless loops. Source WAVs
use mono, 44,100 Hz, signed 16-bit PCM. The SDK mixes stereo output.

## Coverage

The bank covers:

- menus, map/inventory, saving, dialogue voices, and NPC reactions;
- grass, dirt, stone, wood, metal, gravel, snow, water, landings, and gear;
- rifle-butt swings and material hits, laser launch and impacts, denied shots,
  Kilix damage/defeat, enemies, encounters, elites, and boss phases;
- Sparks, charge, vitality, lair keys/maps/locators, progression tokens,
  canisters, chests, secrets, the Beam Emitter, and tool acquisition;
- Echo Scanner, Cinder Charges, Forge Paws, Magline, Hearth Prism, Arcstep,
  Phase Dial, Tuner Whistle, and beacon transit;
- doors, switches, plates, heavy objects, brittle seams, puzzles, hazards,
  shops, rest, and quests;
- common medal/result feedback plus dedicated Ember Range, Relay Run, and
  Circuit Weave interactions;
- the six regions, Echo Layer, settlements, lairs, boss arenas, and beacon
  hearths as seamless ambience beds;
- title, overworld, settlement, lair, boss, Echo, and minigame score loops,
  plus defeat and victory stings.

The adaptive score is cut from an original four-minute MiniMax Music
`music-2.5+` instrumental suite generated from the project-authored Common
Roads prompt. It contains no supplied reference audio, vocals, lyrics, or
quoted commercial melody. Phrase-aligned sections become distinct title,
settlement, Echo, lair, overworld, boss, and minigame loops with measured
sample-continuous joins. An original struck-metal accompaniment changes its
phrase offset for each scene. One-shot mastering matches the active section
of each cue against its action-specific level target. Enemy attack cues use
the SDK stereo pan according to the attacker’s horizontal distance.

## Runtime contract

`manifest.json` is the canonical cue index. Each logical cue has one or more
relative WAV paths plus mixer-ready bus, gain, priority, concurrency, cooldown,
and looping metadata. Each artifact also records its source providers,
generator cue names, stable-v2 seeds, render options, checksum, duration, peak,
RMS, exact recording sources, and—where applicable—measured seam metrics.
The game maps 48 semantic runtime cues to 112 of these mastered variations;
the larger bank remains available for future event-specific mappings.

The intended runtime flow is:

1. Load each `cues.<id>.files` path into a `pcmmix_bank` variation slot.
2. Apply the cue's gain and concurrency/cooldown policy at the game event layer.
3. Use `pcmmix_bank_play` for events and `pcmmix_bank_loop` for entries marked
   `loop: true`.
4. Route music, ambience, and SFX through their named buses so user settings can
   mute or scale them independently. Audio initialization failure remains a
   silent, playable fallback.

## Rebuild and verification

From the game root:

```sh
make audio
make verify-audio
```

`make audio` expects `ffmpeg`, the retained
`source/minimax/common-roads.mp3`, and the workspace checkout at
`../../kilix-apps/python-sound-generator`. Set
`SOUND_GENERATOR_DIR=/path/to/python-sound-generator` to override the latter.
The project-owned cue map and score-window mastering live in
`tools/generate_audio.py`; the generator repository is not modified.

Generation is deterministic by cue, layer, and variation. The base seed is
stored in the manifest, while the exact generator Git revision pins the source
definitions and source banks. The retained score suite is separately
checksum-pinned with its model and exact prompt. The verifier uses only
Python's standard library to reopen every shipped WAV, enforce the mixer
format, recompute hashes and levels, measure loop seams from PCM, reconcile
every cue/file/source count, and audit the embedded source licenses.

## Licensing and provenance

`provenance.json` is the distributable source record. It embeds the exact
subset of authoritative `python_sound_generator` ledgers used by this bank and
maps every consumed recording to its SHA-256, byte count, storage owner, author,
license, and source page.

The generator code is MIT licensed. Its provider-defined procedural output
follows the generator author's CC0 dedication to the extent applicable. The
Common Roads suite was generated under the production account's applicable
MiniMax terms from the exact original prompt recorded in the provenance
ledger. Hybrid procedural files use only the listed CC0/public-domain
recordings. No additional Freesound acquisition was needed for this game.
