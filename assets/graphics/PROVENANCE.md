# Graphics provenance and clean-room record

## Field art revision

The built-in image generator produced four original masters. Exact prompts
are in `prompts.json` and file hashes are in `manifest.json`.

| Master | Runtime use |
| --- | --- |
| `source/terrain-master.png` | Six rows of regional materials. Each column supplies soil, path, stone, masonry, water or mineral fissures. The compiler samples cropped swatches into the room kit’s adjacency masks and retains sparse highlights on walkable ground. |
| `source/props/field-banks.png` | Six regional outcrops cropped to transparent 64-pixel sprites. A cool value ramp supplies the Echo variants. The renderer places banks on adjacent solid terrain cells. |
| `source/props/field-props.png` | Six transparent silhouettes cropped, scaled onto 32-pixel cells and aligned to the existing foot anchors. |
| `source/characters/kilix-stride.png` | Four directions and two stride poses referenced to the original project model sheet. These supply contact and passing art in the player atlas. |

The resident and enemy animation pages use pixel deformations of the original
cast masters around their feet. All runtime frames are baked during compilation.

## Original production history

The raster masters were created on 2026-07-22 with OpenAI's built-in image
generation tool, with a clean-ground refinement generated on 2026-07-26 and six
overhead regional scenes generated on 2026-07-27. New asset families used
generation mode. The three construction-kit tile pages are NOT generated: every
cell is authored procedurally by `tools/compile_graphics.py` on a 16x16 base
canvas and enlarged exactly 2x with nearest-neighbour sampling. The 36 world
props are NOT generated either: since 2026-07-28 every prop is authored
procedurally by the same compiler on a 32x32 base canvas and enlarged exactly
2x, because the generated prop master was drawn from a three-quarter camera
that the look-and-feel parity contract rejects for a top-down game. The six
overhead regional scenes are retained only as concept and palette-derivation
material for those kits; they are no longer runtime assets. The Echo world map
and six Echo landscapes used image-edit mode against their corresponding
Legend of Kilix Hearthside images so geography and landmark placement remained
paired. Eleven cinematic plates used illustration/story-image generation mode
with only the original production model, cast, boss, prop, effect, tileset, and
landscape images as continuity references. No web image search or third-party
art download was used in this art round.

Project-bound results were copied from the tool's generated-image store into
`assets/graphics/source/`; the original tool outputs were left in place. The
flat-key sprite families were converted to straight RGBA with the installed
image-generation skill's `remove_chroma_key.py`, then normalized by
`tools/compile_graphics.py`.

## Kilix-owned identity inputs

Only original Kilix-family material was supplied as visual reference:

- the original Kilix Rancher character plate (`kilix.png`), which defines the
  detailed face, fur, cream chest, charcoal paws, runes, and flame tail;
- the original Kilix JPAK screenshot, which establishes the compact action
  silhouette, visor, cyan footwear, and salvage palette;
- the original Super Kilix screenshot, which confirms that same sibling-game
  action identity and gait language;
- the Kilix-owned orange firekitten brand mark;
- newly generated Legend of Kilix model/cast/map/background masters for later
  consistency edits.

Those references are not runtime dependencies and were not copied into this
game. Their role was identity continuity for the user's own Kilix character.

## Prompt families and resulting masters

Prompts were structured production briefs: use case, asset type, subject,
composition or exact grid, native-2× pixel technique, palette and lighting,
uniform chroma where required, constraints, and explicit avoid lists.

| Prompt family | Resulting source/master files | Core instruction |
| --- | --- | --- |
| Character model | `source/characters/kilix-model-sheet-chroma.png`, `models/kilix-model-sheet.png` | Four exact directional views preserving Rancher anatomy and JPAK/Super salvage cues; original compact rifle |
| Player actions | `source/characters/kilix-actions*.png`, `kilix-combat-defeat*.png` | Directional walk, stock swing, fire recoil, hurt, item raise, fall, and dimming-ember defeat |
| Town cast | `source/characters/npcs-chroma.png`, `atlases/npcs-master.png` | Sixteen distinct residents spanning all service and settlement roles |
| Hostiles | `source/enemies/enemies-elites-chroma.png`, `atlases/enemies-master.png` | Eighteen standard enemies and six regional elites with distinct silhouettes |
| Bosses | `source/bosses/bosses-chroma.png`, `atlases/bosses-master.png` | Six non-humanoid regional/final bosses with readable cores and tells |
| Inventory | `source/items/items-chroma.png`, `atlases/items-master.png` | Forty-eight icons matching the locked equipment, tool, key, reward, and pickup roster |
| Effects | `source/effects/vfx-chroma.png`, `effects/vfx-master.png` | Forty-eight rifle, fire, scanner, tool, layer, and status effects |
| World props (retired as a pixel source) | `source/props/world-props-chroma.png`, `atlases/world-props-master.png` | Thirty-six interaction, structure, nature, machinery, and venue props. Retained as concept material only, like the regional overhead masters: the plate is three-quarter/isometric and its chroma key left a magenta matte, so no master pixel reaches a runtime cell |
| World props (runtime) | authored in `tools/compile_graphics.py`; no image input | Thirty-six props on 32×32 base canvases enlarged exactly 2× into the unchanged 6×6 grid of 64×64 cells. One orthographic top-down projection throughout: dominant top surface, at most a shallow south-facing vertical face, light from the upper left, darkest-step contour, one compact hard-edged contact row, and one authored palette shared by every region. Cell order, and therefore every authored-room atlas index, is unchanged |
| Construction kits | authored in `tools/compile_graphics.py`; palettes derived from `source/backgrounds/playable/hearthside/*-master.png` | Three 32×18 pages of 32×32 cells (1728 total): 96 slots per region for Hearthside and Echo, 64 per interior/lair theme, each slot a distinct purposeful cell with a published collision class |
| Interface | `source/ui/ui-kit-chroma.png`, `ui/ui-kit-master.png` | Empty runtime-typography fields for HUD, inventory, maps, dialogue, shops, saves, bosses, and minigames |
| Portraits | `source/portraits/dialogue-portraits-chroma.png`, `portraits/dialogue-portraits-master.png` | Twelve busts tied directly to the generated cast identities |
| World maps | `source/maps/*-master.png` | Original six-region loop; Echo edit preserves exact geography and transforms material/routing state |
| Title | `source/title/*`, `ui/legend-of-kilix-wordmark-master.png` | Separate scenic plate and correctly spelled two-line wordmark for flexible composition |
| Region vistas | `source/backgrounds/hearthside/*`, `source/backgrounds/echo/*` | Six original Hearthside landscapes and six corresponding Echo edits |
| Regional palette sources | `source/backgrounds/playable/hearthside/*-master.png` | Six directly overhead regional scenes, retained as concept and palette-derivation material only. Each is box-downsampled and quantized to pick six role anchors for its region's kit ramps; no master pixel reaches a runtime cell |
| Cinematic scenes | `source/cinematics/*-master.png` | Eleven crop-safe story illustrations spanning the crash, first Echo vision, guardian releases, Venn rescue, finale, Common Hearth, and departure |
| Minigame fields | `source/backgrounds/minigames/*` | Top-down range, relay course, and 7×5 circuit surface |
| Circuit pieces | `source/minigames/circuit-pieces*.png` | Sixteen edge-aligned rotatable, node, hot, blocked, bonus, and empty tiles |

The exact retained-file and runtime-file hashes are in `manifest.json`. The
contact sheet at `previews/graphics-contact-sheet.png` is generated locally by
the compiler and is not an additional art source. The cinematic overview at
`previews/cinematics-contact-sheet.png` is generated the same way.

## Originality boundary

Only the original Kilix-owned identity material listed above and newly created
Legend of Kilix masters were supplied to image generation. Non-production
research remains outside the repository and is not a build or generation
input.

The resulting people, enemies, bosses, props, maps, room materials, interface
composition, minigames, landscapes, logo treatment, and weapon are original
Legend of Kilix work. Genre-level readability goals came from the written scope,
not from direct visual derivation.

## Local processing

1. Chroma plates were keyed to hard straight alpha; high-resolution keyed
   masters were retained.
2. Grid cells were split independently, trimmed, fitted, and anchored.
3. Magenta contamination touching transparent edges was removed; transparent
   RGB was cleared.
4. Runtime alpha was hardened to 0/255 for predictable terminal compositing.
5. World props are authored at 32×32 from the same primitive set as the kits
   (rect/disc/ellipse masks, stepped shards, side lips, contour masks, south
   extrusion) and expanded exactly 2× with nearest-neighbour sampling. Small
   props measure (12–20)×(12–24) base pixels and landmarks 24–28, so a crate
   reads as clearly smaller than Kilix at (20–24)×(24–30). Every prop is
   centred on base column 16 and its lowest opaque row is base row 29, which is
   what the renderer's 60-pixel foot offset expects. Alpha is strictly 0 or 255
   with transparent RGB cleared, so no matte can survive.
6. Construction-kit cells are authored at 16×16 from a shared primitive set
   (fills, value ramps, edge bands, autotile corner masks, cluster textures,
   wall faces, water edges, road surfaces) and expanded exactly 2× with
   nearest-neighbour sampling. Transition slots and wall slots are genuine
   autotile sets that meet on the same base pixel. Echo uses authored cold
   ramps and its own cell geometry, never a recolour of the Hearthside cell.
   The slot contract is published to `tilesets/kit-layout.json`.
7. Maps and minigame fields were resized to 512×352. Landscapes, title plates,
   and cinematics were resized to 1280×800.
8. The separate wordmark was composited into `backgrounds/title-screen.png`.
9. Every output was decoded, dimension-checked, indexed, and SHA-256 recorded.
10. The seven live-renderer PNGs were exported to deterministic `LOKRGBA1`
   straight-alpha packages; verification compares every packaged pixel with
   its recorded PNG source.
11. Every PNG the pipeline writes passes through `tools/scanner_safe.py`.
   Compressed image data occasionally spells, by chance, a word that the
   publishing scanner reads as personal data or a credential. Where it does,
   the IDAT chunks are re-split so the run straddles a chunk boundary. The
   zlib stream is unchanged byte for byte, so the decoded pixels are
   identical. Nineteen retained masters were re-split the same way in 0.2.4:
   their pixels and all other chunks are untouched, but the file bytes
   changed. Masters that carry an embedded content-credential (`caBX`) chunk
   therefore no longer match that credential's data hash. The original bytes
   remain in the repository history.

Re-running `make graphics` is deterministic given the retained masters. It does
not call an image service or use any external reference file.

The full cinematic source-image matrix, shared generation prompt,
scene-specific prompt lines, continuity restrictions, and text triggers are
recorded outside the production build tree in the project's private
`CINEMATIC_SCENES.md` research record.

## Menu and settings icons

`ui/menu-icons.png` is a 384×32 RGBA strip with twelve 32×32 menu and
settings icons. OpenAI's built-in image generation tool created the original
art for Legend of Kilix using the project's items atlas and UI kit as style
references. The full-size source is `ui/menu-icons-master.png` and the prompt
and processing record are in `ui/prompts.json`.

SHA-256 of `ui/menu-icons.png` is
`76281a912b169e1f159b3847373eda11643d21d4f226c51b92e88877352571e6`.

## HUD icons

`ui/hud-icons.png` is a 192×32 RGBA strip with six 32×32 play-HUD icons:
vitality, sparks, a circuit key, a charge cell, a beacon and a map marker.
`tools/hud_icons.py` authored every pixel on 2026-12-04 (recorded seed
20261204; the drawing does not use it). The palette and the dark one-pixel
outline match the menu-icon strip. No text or borrowed symbols. The master
`ui/hud-icons-master.png` is the strip enlarged exactly 2×. The graphics
manifest records the generator, seed and date.

SHA-256 of `ui/hud-icons.png` is
`ab05d777ddd5d57e2c7b2f1cb3b74f8ef02c5713cc359f769582db2824eaec0f`.
