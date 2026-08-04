# Legend of Kilix

Legend of Kilix is an original C11 top-down action-adventure built for
terminals that support the Kitty graphics protocol. Kilix is a firekitten
salvager carrying a laser rifle: a cardinal laser fires only when the Beam
Emitter is installed, vitality is full, and charge remains. Every other valid
attack becomes a useful short rifle-butt strike.

This is the complete v1 production game tree. Research material and commercial
reference captures are deliberately kept outside the repository and are never
build inputs.

## The campaign

The shipped campaign follows Kilix from the Cold Spark crash through five
regional guardian lairs, the paired Echo Layer, the Null Hearth, and a
two-scene Common Hearth ending. The deterministic world contains:

- 212 authored rooms and 450 directed, validated exits;
- 88 reachable Hearthside surface coordinates across six visual regions;
- 48 traversable Echo coordinates, including more than 32 changed routes;
- four settlements, 20 caves/interiors, five eight-room main lairs, the
  nine-room final complex, and the eight-room Cold Spark prologue site;
- 18 standard enemy archetypes, six regional elites, six guardian bosses, and
  the prologue Signal Knot;
- 88 pickups and six selectable tools: Echo Scanner, Cinder Charges, Forge
  Paws, Magline, Hearth Prism, and Arcstep Soles;
- local Circuit Keys, Site Schematics, Pulse Locators, Relay Sigils, Beacon
  Cores, the Echo Stabilizer, Phase Dial, Tuner Whistle, Currentproof,
  Focusing Coils, Emberguard Plates, and three reusable Field Canisters;
- a six-stop beacon transit network that opens after two Relay Sigils;
- Ember Range, Circuit Weave, and Relay Run, each with briefing, play, result,
  retry, exit, deterministic scoring, records, one-time rewards, and untimed
  practice;
- 11 illustrated, trigger-driven story cinematics with fades, captions,
  reduced motion, hold-to-skip, gallery playback, and completion persistence.

Four reactive settlements provide NPC guidance, shops, optional activities,
and changed dialogue after regional restoration. The map keeps separate
Hearthside and Echo views, confirmed routes, inspected blockers, named
landmarks, restored beacons, current objectives, lair schematics, and
boss/cache locator marks. Three independent CRC-framed save slots preserve the
full campaign, records, map memory, local doors, canisters, and story state
through atomic private writes.

## Build and release gates

Initialize the pinned dependencies and build:

```sh
git submodule update --init --recursive
make
```

The executable is `./legend-of-kilix`.

Run the normal deterministic suite:

```sh
make test
```

It exercises combat, progression, all tools, local-key lairs, both world
layers, beacon transit, all three minigames, seven bosses, story triggers,
three-slot persistence, a full 1280×800 render corpus, semantic audio, all 11
cinematics, generated content, assets, provenance, dependency pins, and final
linkage.

The complete local release gate is:

```sh
make release
```

That additionally runs the top-down engine suite, fresh ASan/UBSan builds,
warning-as-error Clang builds, and the 1280×800 render-plus-pack benchmark. The
performance gate uses 120 measured frames after warmup and requires the 95th
percentile to remain under 16 ms on the development machine.

Useful individual gates:

```sh
make verify-world
make verify-graphics
make verify-audio
make verify-catalog
make release-audit
make sanitize
make compiler-check
make performance
make test-top-down
make test-deps
```

`make release-audit` rejects research-only filenames and known hashes, private
absolute paths, credential-like text, and missing provenance records.
`make test-deps` runs every direct shared-library suite, not only the libraries
needed by the normal game gate.

## Deterministic content pipelines

The hand-maintained Cold Spark source is expanded into the full campaign and
then compiled to C:

```sh
make world
make verify-world
```

`content/vertical_slice.json` remains the locked prologue source.
`tools/build_campaign.py` deterministically produces `content/world.json`;
`tools/compile_world.py` validates topology, reciprocal exits, progression,
tool teaching/callbacks, paired layers, lair graphs, towns, secrets, growth,
enemy breadth, and route reachability before producing
`src/generated_world.c`.

Rebuild or validate graphics:

```sh
make graphics
make verify-graphics
```

Graphics compilation is deterministic and local. It does not call an image
generation service.

The mastered audio bank is checked in, so ordinary builds do not require its
generator. To regenerate it from the workspace
`kilix-apps/python-sound-generator` checkout:

```sh
make audio
make verify-audio
```

Override `SOUND_GENERATOR_DIR` when the generator lives elsewhere.

## Headless tools

```sh
./legend-of-kilix --smoke-test
./legend-of-kilix --route-test
./legend-of-kilix --audio-test
./legend-of-kilix --performance-test
./legend-of-kilix --cinematic-test
./legend-of-kilix --snapshot build/campaign.ppm
./legend-of-kilix --title-snapshot build/title.ppm
./legend-of-kilix --map-snapshot build/map.ppm
./legend-of-kilix --inventory-snapshot build/inventory.ppm
./legend-of-kilix --room-snapshot mosswire-square build/mosswire.ppm
./legend-of-kilix --cinematic-snapshot opening-crash build/opening.ppm
```

`--route-test` proves every campaign room reachable from a fresh legal state.
`--room-snapshot` enters any campaign room by id from a fresh legal state and
renders it, so authored rooms can be reviewed without playing to them.
`--cinematic-test` decodes, renders, hashes, and releases all 11 plates without
changing completion state. Snapshot commands render production assets without
opening a terminal.

The interactive cinematic gallery is also available:

```sh
./legend-of-kilix --cinematic
./legend-of-kilix --cinematic opening-crash
```

## Run and controls

Run in Kitty, Kilix, Ghostty, WezTerm, or another terminal implementing the
Kitty graphics protocol:

```sh
./legend-of-kilix
```

Default controls:

- Arrow keys or WASD: move and navigate menus.
- Space or Z: laser at full vitality with an installed emitter and available
  charge; rifle butt otherwise.
- Enter or X: talk, shop, use a beacon, start an activity, or confirm.
- E: use the equipped Field Tool.
- Tab or I: open the Field Kit, equip tools, or use canisters.
- M: open the map; Left/Right switches Hearthside and Echo.
- H or `?`: open the in-game field manual.
- P: pause; Enter on the pause screen saves to the active slot.
- V: mute or restore all audio.
- C: open the ordered cinematic gallery.
- Q: save and quit.
- Escape: close the active dialogue, shop, inventory, transit screen, map,
  help, cinematic, or pause screen.

At an active Hearthside beacon, Enter opens transit after two Relay Sigils.
The first transit choice shifts layers once the Phase Dial and Echo Stabilizer
are available; the other six choices travel only to previously visited stops.

During a minigame, I switches the current run to untimed practice, P pauses,
and Escape ends the run safely. Practice does not replace records or award
one-time medals.

Cinematic controls:

- Space, Z, Enter, or Right: complete the current scene and advance.
- Left: return to the previous gallery scene.
- Hold S for 0.75 seconds: skip while committing normal completion.
- M: toggle reduced motion.
- C or Escape: close without completing the current scene.

### Keyboard rebinding

Any default letter binding can be replaced with a single printable ASCII
character through these environment variables:

```text
LOK_BIND_UP          LOK_BIND_DOWN       LOK_BIND_LEFT
LOK_BIND_RIGHT       LOK_BIND_ATTACK     LOK_BIND_INTERACT
LOK_BIND_TOOL        LOK_BIND_INVENTORY  LOK_BIND_MAP
LOK_BIND_HELP        LOK_BIND_PAUSE      LOK_BIND_GALLERY
LOK_BIND_MUTE        LOK_BIND_QUIT       LOK_BIND_SKIP
```

For example:

```sh
LOK_BIND_ATTACK=f LOK_BIND_TOOL=r ./legend-of-kilix
```

Arrow keys, Space, Enter, Tab, and Escape remain safety aliases. Bindings
should be unique; when two actions share a key, the earlier contextual action
wins.

## Runtime settings and state

`KILIX_MAX_W` and `KILIX_MAX_H` cap framebuffer dimensions.
`KILIX_SKIP_PROBE=1` deliberately bypasses the graphics-capability probe.
`LOK_ASSET_ROOT` selects an alternate project/package root.

The three campaign slots live under the platform state directory:
`$XDG_STATE_HOME/legend-of-kilix` or
`$HOME/.local/state/legend-of-kilix`. Cinematic completion uses the same
private state area. `LOK_CINEMATIC_STATE` selects another cinematic state file;
set it to `off` for a stateless gallery session.

Normal quit, Ctrl-C, fatal-signal, and startup-error paths restore terminal
state through the shared terminal-session runtime.

## Production assets

The graphics package contains 45 runtime images, 64 retained source masters,
11 validated PNG atlases, 128 directional player frames, 1728 construction-kit
cells, 12 paired regional landscapes, three minigame fields, two world maps, and
11 cinematic plates. The three construction-kit pages carry 96 authored cells
per region for Hearthside and Echo and 64 per interior or lair theme; every cell
is authored at 16×16 and enlarged exactly 2× with nearest-neighbour sampling, so
a gameplay pixel is always a 2×2 logical block. The renderer loads atlases for
Kilix, the three kit pages, props, NPCs, enemies, bosses, items, effects, and
portraits.

Each room's ground, structure and low decoration are composed once into a
one-frame room background cache, so steady-state rendering costs a single blit
and the per-frame work is limited to shadows, foot-sorted actors, effects,
overhead decoration and the HUD. Camera shake reuses that cache at a whole-pixel
offset rather than recomposing the layers.

See [graphics notes](assets/graphics/README.md),
[graphics provenance](assets/graphics/PROVENANCE.md), and the
[graphics manifest](assets/graphics/manifest.json).

The audio library contains 153 logical source-bank cues and 381 mastered WAV
files. The game maps 48 semantic runtime cues to 112 variants, including all
six tools, phase and beacon transit, combat, doors, pickups, UI, minigames,
adaptive area music, Echo, defeat, and victory.

See [audio notes](assets/audio/README.md), the
[audio manifest](assets/audio/manifest.json), and the embedded
[audio provenance ledger](assets/audio/provenance.json).

[ASSET-NOTICE.md](ASSET-NOTICE.md) records the production boundary and license
chain. Every shipped runtime asset has an exact hash and compatible provenance.

## Dependencies

Seven pinned Git submodules live under `third_party/`:

| Project | Pinned commit | Provides |
| --- | --- | --- |
| `kilix-game-kit` | `1bcd352a73c075ce4b4e667a6cdfd3cbae568608` | Fixed-step clock, terminal session, framebuffer, input, raster, audio, state codecs, and runtime services |
| `kilix-top-down-engine` | `3340f91eb35688350fd3fb85752f84e3c01f205c` | Views, culling, deterministic shake, primitives, atlases, sprites, and software rendering |
| `kilix-world` | `eea5854490b5f7eeac02977a612d7caf22660f62` | Room grids, navigation queries, and top-down mapping |
| `kilix-assets` | `db347356644ac4e403d2df6993a2a2998e7cb51f` | Validated PNG loading, caches, manifests, atlas regions, and clips |
| `kilix-ui` | `9bb17ff683c6dfe765965b9aeaec2aea6c422dd8` | Menus, panels, dialogue, meters, prompts, and RPG composites |
| `kilix-content` | `014456a4c5a36dcd1384334b3b4605bf73e8b9b9` | Immutable content-catalog and installation contract |
| `kilix-game-tools` | `b2457b97e43ea92617ca08c08a85c41d42f1b9b8` | Shared graphics and catalog validation |

Game-kit recursively pins the terminal, keyboard, framebuffer, raster, mixer,
and state projects. The final link audit proves the executable contains one
copy of each runtime and one raster implementation.

## Repository layout

```text
legend-of-kilix/
  assets/audio/             mastered bank, manifest, provenance
  assets/graphics/          source masters, atlases, scenes, indexes
  content/vertical_slice.json
  content/world.json        generated, validated full campaign
  packaging/                installable content catalog
  src/                      simulation, world, save, renderer, audio, terminal
  tests/                    deterministic campaign and render tests
  tools/                    builders, validators, release gates
  third_party/              recursively pinned shared libraries
```

Production documentation stays beside the code it governs. Research
documentation intentionally does not live in this tree.
