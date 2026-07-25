# Legend of Kilix

Legend of Kilix is an original C11 top-down action-adventure for terminals
that support the Kitty graphics protocol. The player is the Kilix firekitten,
carrying a laser rifle that fires only when the Beam Emitter is unlocked,
vitality is full, and rifle charge is available. Every other attack falls back
to a short rifle-butt strike.

This repository is the production game tree. Non-production research remains
outside the repository and is never a build input.

## Current playable slice

The current build delivers the Cold Spark first-playable slice:

- a validated 15-room route with six Embercross overworld rooms, Hearthmarket,
  Cold Spark cave, and a seven-room lair;
- reciprocal exits, visited-room memory, Scanner and Circuit Key gates,
  persistent encounter clears, three enemy archetypes, and the Signal Knot
  boss;
- held cardinal movement and the complete Beam Emitter/full-vitality/charge
  attack decision table;
- directional idle, walk, rifle-butt, rifle-fire, hurt, item-raise, and defeat
  animation from Kilix's 128-cell atlas;
- state-aware NPC dialogue, Purl's shop, Sparks, a permanent vitality upgrade,
  charge refills, pickups, and a portrait dialogue layer;
- a title screen with one save slot, private CRC-framed atomic saves,
  corruption rejection, automatic checkpoints, pause/save, and continue;
- a map that reveals visited rooms and distinguishes the current and cleared
  rooms;
- adaptive title, overworld, settlement, lair, and boss music plus semantic
  combat, pickup, dialogue, shop, save, and menu cues;
- eleven illustrated cinematic plates with deterministic fades, captions,
  reduced motion, hold-to-skip, and completion persistence;
- headless smoke and complete-route audits, deterministic gameplay/title/map
  snapshots, resize coverage, unit tests, dependency-pin checks, and
  single-raster linkage verification.

The runtime renderer resolves ten production PNG atlases and three presentation
bitmaps through a bounded `kilix-assets` cache. The cinematic player owns only
the active 1280×800 plate and releases it on advance or return to gameplay.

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
./legend-of-kilix --route-test
./legend-of-kilix --audio-test
./legend-of-kilix --cinematic-test
./legend-of-kilix --cinematic
./legend-of-kilix --cinematic opening-crash
./legend-of-kilix --cinematic-snapshot opening-crash build/opening.ppm
./legend-of-kilix --snapshot build/skeleton.ppm
./legend-of-kilix --title-snapshot build/title.ppm
./legend-of-kilix --map-snapshot build/map.ppm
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

Controls:

- Arrow keys or WASD: move.
- Space or Z: fire a cardinal laser when the Beam Emitter is unlocked,
  vitality is full, and charge is available; otherwise swing the rifle butt.
- Enemy warning lines lock to Kilix's current position; move clear before the
  projectile or strike lands to dodge it.
- Enter: talk, shop, confirm, or purchase.
- M: open or close the visited-room map.
- P or Escape: pause; Enter saves and resumes.
- V: mute or restore all audio.
- C: open or close the ordered cinematic gallery.
- Q: save and quit. Escape closes dialogue, shops, cinematics, maps, or pause.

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
