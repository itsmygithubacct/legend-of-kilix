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
- a complete first-pass production graphics library with exact runtime atlases,
  paired world maps/landscapes, tiles, UI, portraits, effects, title art, and
  minigame playfields;
- a complete generated production-audio bank with deterministic variations,
  regional ambience, and an original adaptive scene-score motif;
- a headless smoke test, render snapshot command, unit tests, dependency-pin
  checks, and single-raster linkage verification.

The runtime renderer now loads a deterministic seven-image straight-alpha RGBA
bundle derived byte-for-byte from the production PNGs. Rendering performs no
image decoding or allocation per frame. Expanded gameplay content, audio
playback wiring, saves, world loading, actor simulation, lairs, minigame rules,
and menus remain future production work.

## Dependencies

Four pinned Git submodules live under `third_party/`:

| Project | Pinned commit | Provides |
| --- | --- | --- |
| `kilix-game-kit` | `b35adba067a46f6c75cb84b8e84b08928aec17f7` | Fixed-step clock, terminal session, framebuffer, input/keyboard, software raster, audio mixer, state, runtime, and audio services |
| `kilix-top-down-engine` | `b4f4d06fe0454febd9c43dae362e574b816b32dc` | Logical view fitting, owned renderer, deterministic shake, primitives, atlases, layers, and RGBA sprite paths |
| `kilix-assets` | `860297bd198a19c43e035b2bceb6bf15a8680af5` | Validated PNG/raw-RGBA loading, asset roots, manifests, image caching, atlas regions, and animation clips |
| `kilix-ui` | `0b6c56122f8158f7a513d2556a941e352b4881e0` | Reusable navigation, menus, panels, dialogue, meters, prompts, and atlas-backed UI drawing |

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
shared-library symbols.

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
./legend-of-kilix --snapshot build/skeleton.ppm
make test-deps
```

The snapshot command writes a PPM from the production-asset renderer without
opening a terminal. `make test-deps` runs the upstream shared-library suites in
addition to the normal game tests.

## Run

Run in Kitty, Kilix, Ghostty, WezTerm, or another terminal that implements the
Kitty graphics protocol:

```sh
./legend-of-kilix
```

Controls in the skeleton:

- Arrow keys or WASD: move.
- Space or Z: attack.
- H: toggle between full and damaged vitality to demonstrate laser fallback.
- E: toggle the Beam Emitter for development testing.
- R: refill vitality and rifle charge.
- Q or Escape: quit.

Set `KILIX_MAX_W` and `KILIX_MAX_H` to cap framebuffer dimensions. Set
`KILIX_SKIP_PROBE=1` only when intentionally bypassing the graphics capability
probe. The game loads `assets/graphics/runtime` relative to its working
directory by default; set `LOK_GRAPHICS_RUNTIME_DIR` to an alternate packaged
graphics directory.

## Production layout

```text
legend-of-kilix/
  assets/audio/           44.1 kHz mono PCM16 cue bank and provenance
  assets/graphics/        source masters, runtime atlases/scenes, indexes, provenance
    runtime/              seven directly loadable straight-alpha RGBA packages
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
- a modular HUD/menu/minigame kit, separate wordmark, title background, and
  composited title screen.

The live room renderer consumes seven `LOKRGBA1` packages under
`assets/graphics/runtime/`: player, Hearthside terrain, props, NPCs, enemies,
items, and effects. Each file has a fixed 16-byte header followed by tight
straight-alpha RGBA8 pixels. `runtime/index.json` records dimensions, source
PNGs, byte counts, and hashes; the graphics verifier proves every packaged
pixel matches its PNG source.

The high-resolution image-generation masters remain in `assets/graphics/source/`
or as `*-master.png`; deterministic runtime derivatives use the short filenames.
See [`assets/graphics/README.md`](assets/graphics/README.md) for layout and
review notes, [`assets/graphics/PROVENANCE.md`](assets/graphics/PROVENANCE.md)
for prompt families and the clean-room record, and
[`assets/graphics/manifest.json`](assets/graphics/manifest.json) for exact
dimensions and hashes. The overview contact sheet is
[`assets/graphics/previews/graphics-contact-sheet.png`](assets/graphics/previews/graphics-contact-sheet.png).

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
