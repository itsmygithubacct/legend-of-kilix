# Changelog

## Unreleased

### Controls

- Ctrl+C leaves the game running. Esc opens the pause menu during play
  and Q saves and quits.

### Field art, movement and audio

- Regional terrain materials cover soil, paths, walls, water and hazards.
  Six illustrated field props, directional Kilix strides and animated cast
  atlases appear throughout the campaign. `--room-gallery DIRECTORY`
  renders all 212 rooms for review.
- Held keyboard and gamepad directions combine on both axes. Kilix
  accelerates, brakes and slides using a foot collider. The room camera
  eases through transitions with continuous acceleration.
- Remastered action cues use short resonances and matched active levels.
  Scene loops gain a tuned-metal accompaniment and enemy attacks pan
  across the stereo field according to their position.

### Fixed

- Normal exits no longer send redundant frame resets to Kitty. An
  interrupted frame still triggers terminal recovery.
- Starting in a terminal that is still opening its tab no longer fails:
  the graphics probe waits three seconds and runs once more when the
  reply comes late, so `kilix games play` reaches the title screen.
- Quitting restores the terminal reliably: the SDK now stops frame output
  before it leaves the alternate screen and pops the keyboard flags, so a
  frame still in flight can no longer swallow the restore.
- The title menu fits short windows. At 1000×650 the Quit row ran off the
  bottom, and at 1152×720 the save summary fell below the panel; the rows now
  close up to fit.

### Changed

- The SDK is advanced to kilix-game-sdk 9630a79. Saves work when the
  data directory is a symlink, mouse reports stay mapped with the frame
  origin the terminal session exports, and eight-way movement uses the
  engine's acceleration-limited steering.
- Choosing Quit on the title, with Enter or a click, asks first. Yes
  leaves; No stays. Q still quits immediately.
- The play HUD draws procedural icons for vitality, sparks, keys, the
  charge cell, the current map room and the map marker. `tools/hud_icons.py`
  authors them. Inventory item art is unchanged.
- Gamepad buttons and axes are stored in xpad order after a lookup by
  device name, so DualSense, DualShock 4, Switch Pro, 8BitDo and the
  original Xbox pad share the same confirm, tool and menu slots. An
  unknown name still uses the xpad table. Keyboard and stick movement
  are unchanged. Switch ZL and ZR stay buttons, so they do not cycle
  tools the way trigger axes do.
- The packaged catalog row (`packaging/kilix-content.json`) matches the
  Kilix content catalog: description, `make all`, dependency hint, and the
  `kitty-mouse` capability. The release audit checks the capabilities and
  the build command.
- The old title renderer is gone; tests and the layout check draw the real
  title screen.

## 0.2.4 — the overhaul

### Play

- Encounters wake up. Enemies notice Kilix within a short radius after a
  brief grace on entering a room. Melee enemies close the distance, ranged
  enemies hold a firing band and strafe, and nobody moves while winding up an
  attack, so every blow stays readable. Guardians wake when Kilix enters their
  arena and keep to it.
- Fields past the Embercross tutorial basin carry two or three enemies, and
  regional elites bring an escort.
- Three difficulty levels. Story slows enemies, softens guardian blows and
  heals one vitality per cleared room. Hard speeds enemies up, adds weight to
  guardian blows and costs a quarter of carried sparks on a knockout. Saves
  are shared across difficulties.
- Guardians now stand fully inside their arenas instead of half in the back
  wall, and no roof or canopy art is drawn across any enemy.
- Settlement residents keep two cells apart, so neighbours no longer merge
  into one sprite.
- The Null Hearth Sovereign has an epithet, like the other guardians.

### Feel

- A presentation effects layer: hit sparks, white hit flashes, damage numbers,
  defeat bursts, footstep dust, pickup glints, tool bursts, a ring on every
  cleared room, and a "GUARDIAN DOWN" flourish.
- Room changes slide between neighbouring rooms and fade between everything
  else. Each new site or region gets a banner.
- A guardian health bar with a phase readout and lagging damage, a red low
  vitality pulse, a knockout overlay, and region-specific ambient particles
  (embers, pollen, mist, grit, ash, snow, echo motes).
- Screen shake, flashes, motion and damage numbers can each be turned off.

### Front end

- A new title screen with icon menu, Continue, New Journey, Load Journey,
  Settings, Controls, Records, Cinematics and Quit. Overwriting a save or
  quitting asks first, and No is the default.
- Three save slots with summaries: area, play time, completion, beacons and
  tools.
- A settings screen for music, effects and ambience volume, difficulty,
  accessibility toggles, control hints, maximum resolution and frame
  transport. Settings persist in `settings.cfg` in the user data directory.
- A pause menu with Resume, Save Now, Field Map, Settings, Controls, Quit to
  Title and Save and Quit, beside the current area, play time and objective.
- A controls screen and a records screen with per-slot stats and minigame
  bests.
- An attract demo that starts when the title sits idle: an autopilot tours a
  field fight, a settlement, a lair, a guardian arena and the Echo layer, and
  any input returns to the title.
- A redesigned HUD: ember-heart vitality, a segmented charge bar with a
  laser-ready lamp, the equipped tool with its icon, sparks and keys, and a
  minimap of nearby rooms.

### Input

- Mouse support. Every menu row, settings arrow and back button is
  clickable. In play, left click aims and attacks (or talks to the resident
  under the pointer), right click aims and uses the tool, the wheel cycles
  tools, and clicking the HUD opens the Field Kit.
- Linux gamepads: stick or D-pad to move, A attack and confirm, B talk and
  back, X tool, Y Field Kit, Start pause, Back map, bumpers or triggers to
  cycle tools.
- `[` and `]` cycle tools from the keyboard, and held arrows repeat in menus.

### Engineering

- `--selftest` (alias `--render-test`) renders every front-end and gameplay
  showcase screen twice and compares the frames. `--demo-test` runs the
  attract tour twice and checks that it is deterministic and eventful.
  `--screen-snapshot SCREEN FILE` renders any showcase screen.
- New `test-overhaul` suite with over 2,000 checks, part of `make test` and
  `make sanitize`.
- `verify-graphics` checks the new front-end art (dimensions, alpha,
  retained master, prompt record and provenance hash).
- GitHub Actions CI runs `make test` on a recursive checkout.
- README rewritten with screenshots, controls, requirements and build steps.

## 0.2.3 and earlier

The full Hearthside and Echo campaign, authored rooms, six tools, seven
bosses, three minigames, 11 cinematics, three save slots and the mastered
audio bank. See the git history for details.
