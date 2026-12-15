# Legend of Kilix

An original top-down action-adventure that runs inside your terminal. Kilix,
a firekitten salvager with a laser rifle, crash-lands in Hearthside and has to
relight its five regional beacons: explore an overworld and its mirrored Echo
layer, clear lairs with the tools you find there, out-think six guardians, and
reach the Common Hearth.

Written in C11 and drawn with the Kitty graphics protocol, so it plays in
Kitty, Ghostty, WezTerm, Kilix and other terminals that implement it.

| | |
| --- | --- |
| ![Title screen](docs/screenshots/title.png) | ![Field combat](docs/screenshots/combat.png) |
| ![A guardian arena](docs/screenshots/guardian.png) | ![Mosswire Square](docs/screenshots/settlement.png) |
| ![The Echo layer](docs/screenshots/echo.png) | ![Settings](docs/screenshots/settings.png) |

## Features

- **A full campaign.** 212 authored rooms across six regions and a paired
  Echo layer, five eight-room lairs, a nine-room finale, four settlements with
  shops and changing dialogue, and 11 illustrated story cinematics.
- **Tools that open the world.** Echo Scanner, Cinder Charges, Forge Paws,
  Magline, Hearth Prism and Arcstep Soles each solve puzzles, open routes and
  change fights.
- **Encounters that come to you.** Enemies notice Kilix when he gets close.
  Melee enemies close in, ranged ones hold a firing band and strafe, and
  guardians fight from their arenas in phases. Each enemy shows a readable
  wind-up before it attacks.
- **Three difficulties.** *Story* softens guardian blows, slows enemies and
  heals on every cleared room. *Normal* is the campaign as designed. *Hard*
  speeds enemies up, hits harder and costs sparks when you go down.
- **Juice without clutter.** Hit sparks, damage numbers, death bursts, room
  slide transitions, region banners, a boss bar with lagging damage, low-health
  pulse, footstep dust, ambient particles per region, screen shake and adaptive
  music. Shake, flashes, motion and damage numbers can each be switched off.
- **A real front end.** Title menu, three save slots with summaries, settings,
  controls, records, a pause menu with the current objective, and an attract
  demo that plays a tour of the game when the title sits idle.
- **Keyboard, mouse and gamepad.** Every menu is clickable. In play, clicking
  aims and attacks, the right button uses the tool and the wheel cycles tools.
  Linux gamepads work out of the box. DualSense, DualShock 4, Switch Pro
  and 8BitDo pads are matched by device name into the same button slots as
  an Xbox pad; any other name uses that Xbox layout.
- **Three minigames** with records and practice modes: Ember Range, Circuit
  Weave and Relay Run.

## Requirements

- A terminal that implements the Kitty graphics protocol, at least 640×400
  pixels. The game scales to the window up to 1600×1000 (configurable).
- Linux or another POSIX system, a C11 compiler (GCC or Clang), `make` and
  zlib.
- Audio plays through `pw-play`, `pacat` or `aplay`, whichever is installed.
  The game runs silently without them.
- `make test` also needs Python 3 with Pillow and NumPy.

## Build and run

```sh
git clone --recursive https://github.com/itsmygithubacct/legend-of-kilix.git
cd legend-of-kilix
make
./legend-of-kilix
```

If you cloned without `--recursive`, run
`git submodule update --init --recursive` first.

From the [Kilix](https://github.com/itsmygithubacct/kilix) launcher, `kilix games play legend-of-kilix` builds and starts
it.

## Controls

| Action | Keyboard | Mouse | Gamepad |
| --- | --- | --- | --- |
| Move, menus | Arrows / WASD | hover | Left stick / D-pad |
| Laser or rifle strike | Space / Z | Left click (aims) | A |
| Use equipped tool | E | Right click (aims) | X |
| Cycle tools | `[` / `]` | Wheel | LB / RB |
| Talk, buy, confirm | Enter / X | Click an NPC, middle click | B |
| Field Kit (tools, canisters) | Tab / I | Click the HUD | Y |
| Field map (Left/Right: layer) | M | | Back |
| Pause menu | P / Esc | | Start |
| Controls screen | H / `?` | | |
| Mute | V | | |
| Cinematic gallery | C | | |
| Save and quit | Q | | |

The laser fires once the Beam Emitter is installed, at full vitality, with
charge left. Otherwise the same button swings the rifle butt.

Letter keys can be rebound through environment variables (`LOK_BIND_UP`,
`LOK_BIND_DOWN`, `LOK_BIND_LEFT`, `LOK_BIND_RIGHT`, `LOK_BIND_ATTACK`,
`LOK_BIND_INTERACT`, `LOK_BIND_TOOL`, `LOK_BIND_INVENTORY`, `LOK_BIND_MAP`,
`LOK_BIND_HELP`, `LOK_BIND_PAUSE`, `LOK_BIND_GALLERY`, `LOK_BIND_MUTE`,
`LOK_BIND_QUIT`, `LOK_BIND_SKIP`), each set to one printable character:

```sh
LOK_BIND_ATTACK=f LOK_BIND_TOOL=r ./legend-of-kilix
```

Hold two directions to move diagonally. Kilix accelerates to the same speed in
all eight directions and brakes on release. A free axis slides along walls.

Arrows, Space, Enter, Tab and Escape always keep working.

Cinematics: Space/Enter/Right advance, Left goes back, hold S to skip, M
toggles reduced motion, and C or Escape closes the gallery.

## Settings, saves and records

Everything in **Settings** is saved as soon as it changes:

- music, effects and ambience volume;
- difficulty;
- screen shake, hit flashes, reduced motion, damage numbers and control
  hints;
- the maximum resolution and the frame transport (automatic, shared memory or
  inline). These two apply on the next launch.

Files live in the user data directory, `$XDG_DATA_HOME/legend-of-kilix`
(normally `~/.local/share/legend-of-kilix`):

- `settings.cfg` is plain `key = value` text and safe to edit by hand.
- `slot-1.sav` to `slot-3.sav` hold the three campaign saves. Each is
  CRC-checked and written atomically with private permissions.

Progress autosaves whenever it changes; **Save now** in the pause menu forces
a save. **Records** shows each slot's play time, completion, beacons, tools,
guardians and minigame bests. Cinematic completion is kept in
`$XDG_STATE_HOME/legend-of-kilix` (set `LOK_CINEMATIC_STATE=off` for a
stateless session).

Environment overrides:

| Variable | Effect |
| --- | --- |
| `KILIX_MAX_W`, `KILIX_MAX_H` | Cap the framebuffer size (beats the setting) |
| `KITTYFB_TRANSPORT` | `shm` or `inline` frame transport (beats the setting) |
| `KILIX_SKIP_PROBE=1` | Skip the graphics capability probe |
| `LOK_NO_MOUSE=1`, `LOK_NO_GAMEPAD=1` | Disable mouse reporting or gamepads |
| `LOK_ASSET_ROOT` | Load assets from another project or package root |

Esc opens the pause menu during play. Ctrl+C leaves the game running.
Q saves and quits. Normal exit and fatal signals restore the terminal.

## Testing

```sh
make test
```

This builds the game and runs:

- the campaign suite (`build/test-game`): combat, every tool, lairs, layers,
  transit, minigames, bosses, story triggers, saves and the render corpus;
- the overhaul suite (`build/test-overhaul`): settings parsing and
  persistence, difficulty, enemy AI, menu flows, effects, the demo pilot,
  mouse hit testing, front-end layout at 640×400, and every clickable row
  on screen at thirteen window sizes;
- the deterministic self-test, a route test over all 212 rooms, a layout test
  across seven window sizes, and a smoke test;
- the world, content catalog, audio, graphics, provenance, dependency-pin and
  link audits.

Run `make test-mouse` for the title menu and quit dialog alone. The test
runs on a private terminal at two sizes with shared memory and inline
frames. Set `GAMES_LAUNCH_SMOKE` to the path of Kilix's
`scripts/games-launch-smoke.py` to check the same interactions with the
launcher's terminal emulator.

`make sanitize` repeats the suites under ASan and UBSan. `make release` adds
warning-as-error Clang builds and a frame-time benchmark.

### Headless modes

These render production frames without opening a terminal:

```sh
./legend-of-kilix --selftest              # every screen twice, byte for byte
./legend-of-kilix --demo-test             # the attract tour, twice
./legend-of-kilix --screen-snapshot title build/title.ppm
./legend-of-kilix --room-snapshot mosswire-square build/mosswire.ppm
mkdir -p build/rooms
./legend-of-kilix --room-gallery build/rooms   # one production frame per room
./legend-of-kilix --cinematic-snapshot opening-crash build/opening.ppm
./legend-of-kilix --smoke-test | --route-test | --layout-test
```

`--screen-snapshot` accepts: `title`, `slots`, `new`, `settings`, `controls`,
`records`, `pause`, `confirm`, `play`, `town`, `lair`, `boss`, `echo` and
`demo`. `LOK_SNAPSHOT_SIZE=WIDTHxHEIGHT` picks the window size. The
screenshots above were made this way. `--render-test` is an alias for
`--selftest`. The older `--snapshot`, `--title-snapshot`, `--map-snapshot`,
`--inventory-snapshot`, `--audio-test`, `--performance-test`,
`--cinematic-test` and `--cinematic [SCENE|all]` modes still work.

## Content pipelines

The campaign is generated, then compiled to C:

```sh
make world          # content/vertical_slice.json -> content/world.json -> src/generated_world.c
make verify-world
```

`tools/build_campaign.py` expands the hand-written prologue into the full
campaign. `tools/author_rooms.py` lays out every room's tiles, props and
actors. `tools/compile_world.py` validates topology, exits, progression,
paired layers and reachability before writing `src/generated_world.c`.

`make graphics` and `make audio` rebuild the asset packages deterministically.
Neither calls an image or sound generation service.

## Assets and originality

Legend of Kilix is an original game. Its characters, world, names, art,
music, sounds and map layouts were made for it. It borrows genre conventions,
not material from any existing game or franchise.

- [Graphics provenance](assets/graphics/PROVENANCE.md) records how every image
  was made, with hashes. The new terrain, outcrop, prop and stride prompts are in
  [the field art prompt set](assets/graphics/prompts.json). The front-end icon prompts are in
  [assets/graphics/ui/prompts.json](assets/graphics/ui/prompts.json).
  The play HUD draws a six-cell strip from that same file (`ui/hud-icons.png`,
  written by `tools/hud_icons.py`): vitality, sparks, keys, the charge cell,
  the current map room and the map marker. Inventory item art is unchanged.
- [Audio provenance](assets/audio/provenance.json) does the same for the
  mastered sound bank.
- [ASSET-NOTICE.md](ASSET-NOTICE.md) describes the production boundary.

## Dependencies

There are two pinned submodules under `third_party/`:

- `kilix-game-sdk` (v0.7.0) provides the fixed-step clock, terminal session,
  framebuffer, keyboard, mouse and gamepad input, software raster, PCM mixer,
  state codecs, top-down engine, world queries, asset loading, UI kit and
  validation tools. The terminal session reports where it placed the frame,
  which the game subtracts from pixel mouse reports.
- `kilix-content` is the content-catalog contract for the Kilix launcher.

`third_party/kilix-game-kit`, `kilix-top-down-engine`, `kilix-world`,
`kilix-assets`, `kilix-ui` and `kilix-game-tools` are compatibility symlinks
into the SDK. `tools/check-dependencies.sh` verifies the pins.

## Layout

```text
src/        simulation (game.c), world, saves, renderer (render.c, render_ui.c),
            effects (fx.c), front end (shell.c, settings.c, app.c), attract
            demo (demo.c), headless showcase (showcase.c), audio, terminal
tests/      campaign suite and overhaul suite
content/    campaign sources and the generated world
assets/     graphics and audio packages with manifests and provenance
tools/      builders, validators and release gates
docs/       screenshots
packaging/  Kilix launcher catalog entry
```

## License

MIT. See [LICENSE](LICENSE). The bundled assets carry the provenance noted
above.
