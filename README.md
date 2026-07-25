# Legend of Kilix

Legend of Kilix is an original C11 top-down action-adventure for terminals
that support the Kitty graphics protocol. The player is the Kilix firekitten,
carrying a laser rifle that fires only when the Beam Emitter is unlocked,
vitality is full, and rifle charge is available. Every other attack falls back
to a short rifle-butt strike.

This repository is the production game tree. Non-production research remains
outside the repository and is never a build input.

## Current runtime baseline

The current baseline establishes:

- the 512×352 logical room and 32×32 tile contract;
- a fixed 60 Hz simulation and 30 Hz presentation path;
- one deterministic Hearthmarket room composed from the production terrain,
  prop, NPC, enemy, item, player, and effects atlases through
  `kilix-top-down-engine`;
- held cardinal movement, attack press edges, terminal resize, and safe
  terminal lifecycle through `kilix-game-kit`;
- the complete Beam Emitter/full-vitality/charge attack decision table;
- directional idle, walk, rifle-butt, rifle-fire, hurt, and defeat selection
  from Kilix's 128-cell player atlas;
- authored item icons in the HUD and authored muzzle, stock-swing, and laser
  effects in the playfield;
- active room enemies that can be damaged and defeated by cardinal lasers or
  rifle-butt strikes, retaliate with readable target locks and dodgeable
  windups, and reset cleanly after a knockout;
- a complete first-pass production graphics library with exact runtime atlases,
  paired world maps/landscapes, tiles, UI, portraits, effects, title art, and
  minigame playfields;
- eleven 1280×800 illustrated cinematic plates covering the opening, regional
  releases, midpoint rescue, finale, and departure;
- an indexed native cinematic player with trigger lookup, lazy one-plate
  decoding, 16:10 letterboxing, separate caption/prompt UI, deterministic
  fades, reduced motion, deliberate hold-to-skip, and completion persistence;
- a complete generated production-audio bank with deterministic variations,
  regional ambience, and an original adaptive scene-score motif;
- semantic runtime playback for rifle-butt, laser, hurt, emitter, and refill
  events through the shared game audio buses;
- a headless smoke test, render snapshot command, unit tests, dependency-pin
  checks, and single-raster linkage verification.

The runtime renderer resolves seven production PNG atlases through the
versioned graphics manifest and a bounded `kilix-assets` cache. Atlas decoding
and allocation happen once during renderer initialization. The cinematic
player reads its separate versioned index and owns only the active plate,
releasing it on advance or return to gameplay; the peak decoded cinematic
allocation is 4,096,000 bytes. Expanded gameplay content, full campaign saves,
world loading, actor simulation, lairs, minigame rules, and menus remain future
production work.

## Dependencies

Seven pinned Git submodules live under `third_party/`:

| Project | Pinned commit | Provides |
| --- | --- | --- |
| `kilix-game-kit` | `1bcd352a73c075ce4b4e667a6cdfd3cbae568608` | Fixed-step clock, terminal session, framebuffer, input/keyboard, software raster, audio mixer, state codecs, runtime, and audio services |
| `kilix-top-down-engine` | `3340f91eb35688350fd3fb85752f84e3c01f205c` | Logical and inverse view transforms, visible-cell culling, owned renderer, deterministic shake, primitives, atlases, layers, and RGBA sprite paths |
| `kilix-world` | `eea5854490b5f7eeac02977a612d7caf22660f62` | Projection-independent room grids, navigation queries, and rectangular top-down cell mapping |
| `kilix-assets` | `db347356644ac4e403d2df6993a2a2998e7cb51f` | Validated PNG/raw-RGBA loading, stable cached image handles, asset roots, manifests, atlas regions, and animation clips |
| `kilix-ui` | `9bb17ff683c6dfe765965b9aeaec2aea6c422dd8` | Reusable navigation, menus, panels, dialogue, meters, prompts, RPG composites, and atlas-backed UI drawing |
| `kilix-content` | `014456a4c5a36dcd1384334b3b4605bf73e8b9b9` | Validated immutable content-catalog and unprivileged installation contract |
| `kilix-game-tools` | `b2457b97e43ea92617ca08c08a85c41d42f1b9b8` | Shared graphics and content-catalog validation used by release gates |

Game-kit recursively pins the terminal, input, keyboard, framebuffer,
`soft-raster`, `pcm-mixer`, and `kilix-state` projects. Kilix UI recursively
pins the top-down engine for standalone testing. The game Makefile includes
game-kit first and points its top-down adapter at game-kit's `soft-raster`, so
the executable links exactly one raster implementation.

Initialize an existing checkout with:

```sh
git submodule update --init --recursive
```

## Build and test

```sh
make
make test
```

The resulting executable is `./legend-of-kilix`. `make test` runs the local
simulation/render tests, validates the production JSON, verifies every
recursive submodule and its locked commit, and checks the final executable's
shared-library symbols. The release gate also validates
`packaging/kilix-content.json` through the authoritative content model and
cross-checks the production graphics manifest with `kilix-game-tools`.

`make test` also audits every shipped WAV, cue mapping, checksum, loop seam,
and embedded CC0/public-domain provenance ledger. It decodes and hashes every
graphics master/runtime PNG, validates exact atlas dimensions and alpha, checks
the renderer's RGBA packages against their source PNG pixels, checks all index
files, and proves that all 128 player cells are populated. To rebuild
the audio from a sibling `python_sound_generator` checkout or audit it alone:

```sh
make audio
make verify-audio
```

Override `SOUND_GENERATOR_DIR` if the generator is elsewhere. Audio generation
is not required for ordinary compilation because the mastered production WAVs
and their manifest are checked into the game tree.

To deterministically rebuild the runtime PNGs from the retained graphics
masters or verify them alone:

```sh
make graphics
make verify-graphics
```

Graphics compilation is local and does not call an image-generation service.

Optional commands:

```sh
./legend-of-kilix --smoke-test
./legend-of-kilix --audio-test
./legend-of-kilix --cinematic-test
./legend-of-kilix --cinematic
./legend-of-kilix --cinematic opening-crash
./legend-of-kilix --cinematic-snapshot opening-crash build/opening.ppm
./legend-of-kilix --snapshot build/skeleton.ppm
make test-deps
```

The snapshot command writes a PPM from the production-asset renderer without
opening a terminal. The cinematic test decodes, renders, hashes, and releases
all eleven plates without writing completion state. `--cinematic` opens the
complete ordered gallery; passing a stable scene ID opens only that scene.
The cinematic snapshot command writes a full 1280×800 composited runtime frame
without opening a terminal.
`make test-deps` runs the upstream shared-library suites in addition to the
normal game tests.

## Run

Run in Kitty, Kilix, Ghostty, WezTerm, or another terminal that implements the
Kitty graphics protocol:

```sh
./legend-of-kilix
```

Controls in the skeleton:

- Arrow keys or WASD: move.
- Space or Z: fire a cardinal laser when the Beam Emitter is unlocked,
  vitality is full, and charge is available; otherwise swing the rifle butt.
- Enemy warning lines lock to Kilix's current position; move clear before the
  projectile or strike lands to dodge it.
- H: toggle between full and damaged vitality to demonstrate laser fallback.
- E: toggle the Beam Emitter for development testing.
- R: refill vitality and rifle charge.
- C: open or close the ordered cinematic gallery.
- Q: quit. Escape closes an active cinematic or quits from normal gameplay.

Cinematic controls:

- Space, Z, Enter, or Right: complete the current scene and advance.
- Left: return to the previous gallery scene.
- Hold S for 0.75 seconds: deliberately skip while committing the same
  completion flag as normal advance.
- M: toggle reduced motion; transitions become immediate.
- C or Escape: close without marking the current scene complete.

Set `KILIX_MAX_W` and `KILIX_MAX_H` to cap framebuffer dimensions. Set
`KILIX_SKIP_PROBE=1` only when intentionally bypassing the graphics capability
probe. The game resolves `assets/graphics/manifest.json` and its PNG paths
relative to the working directory by default; set `LOK_ASSET_ROOT` to an
alternate project/package root. Cinematic completion IDs are stored under the
platform state directory (`$XDG_STATE_HOME/legend-of-kilix` or
`$HOME/.local/state/legend-of-kilix`). `LOK_CINEMATIC_STATE` can select an
alternate file; set it to `off` for a stateless session.

## Production layout

```text
legend-of-kilix/
  assets/audio/           44.1 kHz mono PCM16 cue bank and provenance
  assets/graphics/        source masters, runtime atlases/scenes, indexes, provenance
    runtime/              optional verified LOKRGBA1 interoperability exports
  content/world.json      initial world/schema contract
  src/                    game, renderer, terminal, and entry point
  tests/                  deterministic local tests
  tools/                  dependency and linkage gates
  third_party/            recursively pinned Kilix shared libraries
```

Research documentation intentionally does not live in this tree. Production
documentation such as this build guide and asset provenance notice remains
beside the code it governs.

## Graphics library

The graphics library currently contains:

- a 1024×512 Kilix atlas with 128 named 64×64 cells and four directions;
- 16 NPCs, 18 standard enemies, six elites, six bosses, 48 items, 48 effects,
  36 world props, 12 portraits, and 16 Circuit Weave pieces;
- three 64-tile terrain/interior/lair sheets at native 32×32 cells;
- two corresponding 512×352 world maps and three 512×352 minigame fields;
- six matched Hearthside/Echo regional landscape pairs at 1280×800;
- eleven 1280×800 cinematic plates with a stable story-trigger index and
  generated contact sheet;
- a modular HUD/menu/minigame kit, separate wordmark, title background, and
  composited title screen.

The live room renderer uses the shared schema in `manifest.json` to select
seven PNG atlases: player, Hearthside terrain, props, NPCs, enemies, items, and
effects. `kilix-assets` validates dimensions and grids, owns their decoded
straight-alpha RGBA8 pixels, and exposes atlas regions to the renderer.
The native cinematic state reads `cinematics/index.json`, resolves stable scene
and trigger IDs, and decodes one indexed 1280×800 PNG through `kilix-assets`.
It pauses the fixed-step actor update while active and resumes the unchanged
game state after the return fade.
`runtime/index.json` and the seven `LOKRGBA1` files remain deterministic,
verified interoperability exports; the game no longer depends on them.

The high-resolution image-generation masters remain in `assets/graphics/source/`
or as `*-master.png`; deterministic runtime derivatives use the short filenames.
See [`assets/graphics/README.md`](assets/graphics/README.md) for layout and
review notes, [`assets/graphics/PROVENANCE.md`](assets/graphics/PROVENANCE.md)
for prompt families and the clean-room record, and
[`assets/graphics/manifest.json`](assets/graphics/manifest.json) for exact
dimensions and hashes. The overview contact sheet is
[`assets/graphics/previews/graphics-contact-sheet.png`](assets/graphics/previews/graphics-contact-sheet.png).
The cinematic overview is
[`assets/graphics/previews/cinematics-contact-sheet.png`](assets/graphics/previews/cinematics-contact-sheet.png).

## Audio library

The current bank contains 153 logical cues and 381 mastered files. It covers
UI and dialogue, seven movement surfaces, the rifle-butt/laser decision paths,
player/enemy/boss combat, pickups and progression, all six tools, doors and
puzzles, town services, Ember Range, Relay Run, Circuit Weave, eleven regional
or state ambience beds, and the required title/overworld/settlement/lair/boss/
defeat/victory music scenes.

See [`assets/audio/README.md`](assets/audio/README.md) for the cue contract and
rebuild workflow. [`assets/audio/manifest.json`](assets/audio/manifest.json)
is the runtime-facing cue index; it includes bus gain, priority, concurrency,
cooldown, variants, source layers, deterministic seeds, hashes, and measured
loop seams. [`assets/audio/provenance.json`](assets/audio/provenance.json)
contains the exact recording inputs and their authoritative source ledgers.
