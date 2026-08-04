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
| Props | `atlases/world-props.png`, 6×6 cells at 64×64 | 36 procedurally authored top-down doors, beacons, shops, natural props, machines, and venue devices; each is a 32×32 base cell enlarged 2×, small props (12–20)×(12–24) base and landmarks 24–28 base, all anchored on the `[32, 60]` foot offset |
| Effects | `effects/vfx.png`, 8×6 cells at 64×64 | 48 rifle, fire, scanner, tool, traversal, layer, and status effects |
| Portraits | `portraits/dialogue-portraits.png`, 4×3 cells at 96×96 | Kilix expressions and ten recurring residents |
| Circuit pieces | `atlases/minigames/circuit-pieces.png`, 4×4 cells at 48×48 | 16 rotatable, hot, blocked, node, and empty pieces |
| Construction kits | three 32×18 atlases at 32×32 per cell | 1728 cells: 96 per region for Hearthside and Echo, 64 per interior/lair theme |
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

Every construction-kit cell is authored procedurally on a 16×16 base canvas and
enlarged exactly 2× with nearest-neighbour sampling, so a gameplay pixel is
always a 2×2 logical block. The 36 world props are authored the same way on a
32×32 base canvas — the base form of their 64×64 atlas cell — from the same
primitive set, with one authored prop palette shared by every region. They use
one orthographic top-down projection: a dominant top surface, at most a shallow
south-facing vertical face, light from the upper left, a darkest-step contour,
and one compact hard-edged contact row. `atlases/world-props-master.png` is a
retained three-quarter concept plate and is no longer the pixel source for any
runtime cell. Each region's palette is derived from its retained overhead
master under `source/backgrounds/playable/hearthside/`, which is kept as
colour-derivation and concept material and is not a runtime asset. Echo
palettes are authored cold ramps with their own cell geometry rather than a
recolour of the Hearthside cells. Rooms are composed from these cells through
the authored per-room layers in `content/world.json`; there is no full-room
background substituting for tile construction. RGBA runtime sheets use binary
straight alpha with transparent RGB cleared to black.

`manifest.json` records every runtime and retained source image, the renderer
bundle, roles, dimensions, modes, SHA-256, and the scope-level content totals.
`cinematics/index.json` records scene order, stable story triggers, and story
beats. The verifier decodes every PNG, recomputes every hash, checks exact
dimensions and alpha, validates all atlas and cinematic indices, proves that
all 128 player cells are populated, and proves that every prop is an exact 2×
base expansion whose base sits on the renderer's foot row and whose silhouette
stays inside its declared scale class.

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
1280×800. Manual release review also covered animation at 1× and 2×, full-room
surface art at 640×400, inventory icon gutters, regional map legibility, and
cinematic text-safe areas.
The high-resolution masters remain available for future art-direction polish
without becoming a runtime dependency.

See `PROVENANCE.md` for generation inputs, prompt families, processing, and the
clean-room boundary.
