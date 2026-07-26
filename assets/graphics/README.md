# Legend of Kilix graphics library

This directory contains the complete first-pass visual library for the current
Legend of Kilix scope. It covers the player, cast, enemies, bosses, inventory,
effects, props, terrain, interiors, UI, portraits, maps, title presentation,
minigames, the six regions in both world layers, and eleven illustrated
cinematic scenes.

## Runtime contract

| Family | Runtime contract | Coverage |
| --- | --- | --- |
| Kilix | `atlases/player.png`, 1024×512, 16×8 cells at 64×64 | 128 cells; down/left/right/up idle, walk, rifle-butt, rifle-fire, hurt, item-raise, defeat, and spare polish frames |
| NPCs | `atlases/npcs.png`, 4×4 cells at 64×64 | 16 frontier residents and service roles |
| Enemies | `atlases/enemies.png`, 6×4 cells at 64×64 | 18 standard archetypes and six regional elites |
| Bosses | `atlases/bosses.png`, 3×2 cells at 192×192 | Six main-complex bosses |
| Items | `atlases/items.png`, 8×6 cells at 32×32 | 48 equipment, tool, key, reward, and pickup icons |
| Props | `atlases/world-props.png`, 6×6 cells at 64×64 | 36 doors, beacons, shops, natural props, machines, and minigame devices |
| Effects | `effects/vfx.png`, 8×6 cells at 64×64 | 48 rifle, fire, scanner, tool, traversal, layer, and status effects |
| Portraits | `portraits/dialogue-portraits.png`, 4×3 cells at 96×96 | Kilix expressions and ten recurring residents |
| Circuit pieces | `atlases/minigames/circuit-pieces.png`, 4×4 cells at 48×48 | 16 rotatable, hot, blocked, node, and empty pieces |
| Terrain | three 8×8 atlases at 32×32 per tile | 192 Hearthside, Echo, interior, and lair tiles |
| Maps | two 512×352 maps | Corresponding Hearthside and Echo geography |
| Minigames | three 512×352 playfields | Ember Range, Relay Run, and Circuit Weave |
| Landscapes | twelve 1280×800 backgrounds | Six matched Hearthside/Echo region pairs |
| Cinematics | eleven 1280×800 RGB plates plus `cinematics/index.json` | Opening, first Echo vision, five guardian releases, Venn rescue, final confrontation, Common Hearth, and departure |
| Title/UI | 1280×800 title plates and RGBA component sheets | Separate wordmark, title background, composited title, HUD/menu/minigame kit |

Runtime atlas names and indices are in `atlases/index.json`. Player clips,
durations, direction rows, and the nominal `[32, 60]` foot anchor are in
`atlases/player.json`. The authored walk cells depict variations of one stride,
so runtime walking inserts the planted idle contact between steps and derives
the missing opposite footfall from the authored step's lower-body pixels.
Rendering normalizes every frame to its lowest opaque foot pixel so trim and
stride differences cannot make Kilix float. Simulation and collision must not
derive state from sprite pixels.

## Live renderer inputs

The C renderer resolves these production PNGs from `manifest.json` through
`kilix-assets`:

- `atlases/player.png`
- `tilesets/hearthside-overworld.png`
- `tilesets/echo-overworld.png`
- `tilesets/interiors-lairs.png`
- `atlases/world-props.png`
- `atlases/npcs.png`
- `atlases/enemies.png`
- `atlases/bosses.png`
- `atlases/items.png`
- `effects/vfx.png`
- `portraits/dialogue-portraits.png`
- `backgrounds/title-screen.png`
- `maps/hearthside-world-map.png` and `maps/echo-world-map.png`
- the three `backgrounds/minigames/*.png` playfields

PNG decoding and allocation happen once during renderer initialization; frames
borrow stable cache-owned pixels and atlas regions. Set `LOK_ASSET_ROOT` when
the manifest and its project-relative PNG paths are installed under another
root.

The native cinematic player separately reads `cinematics/index.json` and
decodes only its current 1280×800 PNG. Advancing, skipping, closing, or
destroying the player releases that image before another plate is loaded.
The renderer preserves 16:10 with opaque letterbox bars and draws story text,
progress, and controls as independent software-raster UI, so no presentation
text is baked into the illustration.

`runtime/` remains an optional deterministic interoperability export.
`LOKRGBA1` uses an eight-byte magic value, little-endian 32-bit width and
height, then tightly packed straight-alpha RGBA8 pixels. `runtime/index.json`
records each export and its source PNG, and the verifier compares every
packaged pixel with a fresh decode. The live game does not depend on these
exports.

## Source and compiled assets

`source/` retains the original high-resolution image-generation outputs,
including flat chroma plates and the 1586×992 cinematic masters. Files ending
in `-master.png` are keyed or otherwise prepared high-resolution authoring
masters. The shorter filenames in `atlases/`, `effects/`, `portraits/`,
`tilesets/`, `maps/`, `backgrounds/`, `cinematics/`, and `ui/` are
deterministic runtime outputs.

Recompile and verify them with:

```sh
make graphics
make verify-graphics
```

The compiler crops each source grid independently. This matters for the tile
masters: image generation returned visually correct 8×8 grids on a 3:2 canvas,
so each source cell is normalized separately to a square 32×32 tile instead of
distorting or resampling across adjacent cells. RGBA runtime sheets use binary
straight alpha with transparent RGB cleared to black.

`manifest.json` records every runtime and retained source image, the renderer
bundle, roles, dimensions, modes, SHA-256, and the scope-level content totals.
`cinematics/index.json` records scene order, stable story triggers, and story
beats. The verifier decodes every PNG, recomputes every hash, checks exact
dimensions and alpha, validates all atlas and cinematic indices, and proves
that all 128 player cells are populated.

## Visual identity

Kilix combines the established sibling-game identity rather than replacing it:

- Kilix Rancher supplies the expressive amber eyes, cream muzzle/chest,
  charcoal ear tips and paws, ember runes, and flame-tail anatomy.
- Kilix JPAK and Super Kilix establish the compact action silhouette, dark-teal
  visor with cyan glint, cyan-soled salvage gear, and charcoal harness language.
- Legend of Kilix adapts those traits into a small upright feline adventurer
  with a short original gunmetal rifle, broad padded stock, cyan emitter, and
  ember vents. Kilix remains kitten-shaped rather than human-shaped.

The world uses warm orange civilization against charcoal machinery and cold
cyan signal geometry. Hearthside regions are inhabited and materially varied;
Echo scenes preserve recognizable geography while changing routes, hazards,
materials, and light rather than applying a single palette swap.

## Review status

These assets are the reviewed production baseline. The full render corpus
exercises every Kilix clip and direction, both world layers, interiors, shops,
bosses, inventory, maps, minigames, title, cinematics, defeat, and victory at
1280×800. Manual release review also covered animation at 1× and 2×, authored
tile seams, 640×400 UI contrast, map legibility, and cinematic text-safe areas.
The high-resolution masters remain available for future art-direction polish
without becoming a runtime dependency.

See `PROVENANCE.md` for generation inputs, prompt families, processing, and the
clean-room boundary.
