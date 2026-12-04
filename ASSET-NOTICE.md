# Production asset notice

`src/render.c` draws the full Hearthside/Echo campaign, Kilix animation, HUD,
inventory, shops, beacon transit, maps, all three minigames, laser/rifle-butt
effects, props, residents, enemies, and bosses from the production graphics
library under `assets/graphics/`. The library also contains portraits, UI,
world maps, title art, three minigame fields, twelve regional landscapes, and
eleven illustrated story plates for the native cinematic player.

The raster masters were created with OpenAI's built-in image-generation tool.
Kilix identity continuity used only the user's original Kilix Rancher, Kilix
JPAK, Super Kilix, and Kilix brand material. Echo maps and landscapes were edited
from the new Legend of Kilix Hearthside art. Only the recorded original
Kilix-owned material and new Legend of Kilix masters were supplied to
generation. Chroma keying used the installed image-generation skill helper;
`tools/compile_graphics.py` performs deterministic local normalization and atlas
assembly. The retained clean-ground sheet supplies six low-contrast regional
surfaces; compilation turns each into phase-matched ground quadrants and
wrap-seamless path/plaza tiles for both Hearthside and Echo.

`assets/graphics/manifest.json` records dimensions, formats, roles, content
totals, and SHA-256 for 46 runtime images, the retained source masters, and the
twelve PNG atlases loaded through `kilix-assets`. Seven deterministic
`LOKRGBA1` interoperability exports are also retained and verified.
`assets/graphics/PROVENANCE.md` records visual inputs, prompt families,
processing, and the clean-room boundary. `tools/verify_graphics.py` validates
the records, exact alpha/dimensions, all atlas and cinematic indexes, every
player frame, and byte-for-byte parity between packaged RGBA pixels and their
source PNGs.

The production audio bank under `assets/audio/` was rendered with
`python-sound-generator` revision
`476ea448f9e60ac6a805a77c9d77806c6cf81280`. Its adaptive score comes from the
original Common Roads instrumental suite generated with MiniMax Music
`music-2.5+`; the exact prompt, model, source hash, and no-reference-audio
boundary are recorded in the production provenance ledger. The remaining bank
combines original procedural synthesis with the recording inputs already
bundled by the generator under CC0 1.0 or public-domain terms. No new Freesound
download was required. No account credential is retained in the repository.

The field mix adds an original tuned-metal part to each exploration and scene loop. Short reflections and active-signal level matching shape the one-shot bank.

Every artifact records its generator layers, deterministic seeds, exact input
recordings, checksum, level measurements, and loop measurements in
`assets/audio/manifest.json`. `assets/audio/provenance.json` embeds the relevant
authoritative ledgers, including author, source page, license, and source hashes.
Provider-defined procedural output follows the generator author's CC0
dedication to the extent applicable. The Common Roads source was generated
under the production account's applicable MiniMax terms from an original text
prompt without reference audio. Hybrid procedural renders contain only the
enumerated CC0/public-domain recordings. The generator's source code is MIT
licensed.

Future shipping assets must be original or carry a compatible, recorded
license. Non-production research remains excluded from this repository and
from all production asset-generation inputs.

The source dependencies under `third_party/` retain their own license files.
