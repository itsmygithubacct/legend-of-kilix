# Graphics provenance and clean-room record

## Generation mode

The raster masters were created on 2026-07-22 with OpenAI's built-in image
generation tool. New asset families used generation mode. The Echo world map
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
| World props | `source/props/world-props-chroma.png`, `atlases/world-props-master.png` | Thirty-six interaction, structure, nature, machinery, and minigame props |
| Terrain | `source/tilesets/*-master.png` | Three exact 8×8 visual grids for Hearthside, Echo, interiors, and all lairs |
| Interface | `source/ui/ui-kit-chroma.png`, `ui/ui-kit-master.png` | Empty runtime-typography fields for HUD, inventory, maps, dialogue, shops, saves, bosses, and minigames |
| Portraits | `source/portraits/dialogue-portraits-chroma.png`, `portraits/dialogue-portraits-master.png` | Twelve busts tied directly to the generated cast identities |
| World maps | `source/maps/*-master.png` | Original six-region loop; Echo edit preserves exact geography and transforms material/routing state |
| Title | `source/title/*`, `ui/legend-of-kilix-wordmark-master.png` | Separate scenic plate and correctly spelled two-line wordmark for flexible composition |
| Region vistas | `source/backgrounds/hearthside/*`, `source/backgrounds/echo/*` | Six original Hearthside landscapes and six corresponding Echo edits |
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
5. Tile cells were individually normalized to 32×32.
6. Maps and minigames were resized to 512×352; landscapes, title plates, and
   cinematics to 1280×800.
7. The separate wordmark was composited into `backgrounds/title-screen.png`.
8. Every output was decoded, dimension-checked, indexed, and SHA-256 recorded.
9. The seven live-renderer PNGs were exported to deterministic `LOKRGBA1`
   straight-alpha packages; verification compares every packaged pixel with
   its recorded PNG source.

Re-running `make graphics` is deterministic given the retained masters. It does
not call an image service or use any external reference file.

The full cinematic source-image matrix, shared generation prompt,
scene-specific prompt lines, continuity restrictions, and text triggers are
recorded outside the production build tree in the project's private
`CINEMATIC_SCENES.md` research record.
