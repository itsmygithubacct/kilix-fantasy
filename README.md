# Kilix Fantasy

*Roads of the Last Atlas*: an original party RPG for Kitty-graphics
terminals, written in C11 on the shared Kilix game SDK.

![Title screen](docs/screenshots/title.png)

A survey crew from Lumen Village follows a buried crown through the Verdant
March, three changing worlds, and the Last Atlas. Twelve permanent heroes
fight in four-member side-view battles driven by readiness gauges, with
equipment, rows, magic, summons, and character-specific signature commands.
The campaign has three endings and an explorable postgame.

| | |
| --- | --- |
| ![A boss battle](docs/screenshots/battle.png) | ![A fire spell](docs/screenshots/spell.png) |
| ![The party menu](docs/screenshots/menu.png) | ![Field dialogue](docs/screenshots/field.png) |
| ![Rootglass Hollow](docs/screenshots/cave.png) | ![The Verdant March](docs/screenshots/overworld.png) |
| ![The difficulty picker](docs/screenshots/difficulty.png) | ![An illustrated story scene](docs/screenshots/story.png) |

The game uses a 480×270 logical canvas and a separate 384×216 large-text
layout. Painted scenes and character sprites sample their source art at the
terminal framebuffer resolution.

## Features

- A title screen with painted key art, Continue/New Journey/Load/Settings/
  Controls, and an attract demo that plays exploration, a battle, and a story
  scene after 30 idle seconds.
- Three difficulties. Story softens foes, Veteran sharpens them, and rewards
  never change. Pick one when starting a journey and change it any time in
  Settings.
- Settings for presentation (standard, high contrast, reduced motion, large
  text), flashes, encounter rate, view scale, color cues, battle and message
  speed, independent music/effects/ambience volume, and difficulty.
- Active or Wait battles, pause, battle speed, and command/cursor memory.
- Three manual save slots, an autosave, and a recovery slot, written
  atomically to the platform user-data directory.
- Keyboard, mouse, and gamepad, with remappable bindings in `controls.cfg`.

## Requirements

- A terminal that supports the Kitty graphics and keyboard protocols, such as
  kitty, WezTerm, or Ghostty. Use a terminal area of at least 640×400 pixels.
  Mouse reporting is optional.
- To build: a C11 compiler (GCC or Clang), GNU Make, Python 3, and zlib
  development headers (`zlib1g-dev` on Debian/Ubuntu).
- The graphics checks in `make test` use Pillow, NumPy and SciPy.
  Install them with `python3 -m pip install Pillow==11.1.0 numpy==2.2.4 scipy==1.15.3`.
  Review videos also need FFmpeg.

## Build and play

The SDK and content repositories are git submodules, so clone recursively:

```sh
git clone --recursive https://github.com/itsmygithubacct/kilix-fantasy.git
cd kilix-fantasy
make
./kilix-fantasy
```

In an existing checkout, run `git submodule update --init --recursive`
first. Inside the [Kilix](https://github.com/itsmygithubacct/kilix) launcher the game also starts with
`kilix games play kilix-fantasy`.

Useful flags:

| Flag | Effect |
| --- | --- |
| `--skip-title` | Start (or resume) play without the title screen |
| `--controls FILE` | Require a custom control mapping |
| `--version` | Print the version |
| `--title-capture DIR` | Write the title and attract frames as PPM images |

Saves and diagnostic logs live in `$XDG_DATA_HOME/kilix-fantasy`
(`~/.local/share/kilix-fantasy` by default), never in the install directory.

## Controls

| Action | Keyboard | Gamepad | Mouse |
| --- | --- | --- | --- |
| Move / choose | Arrows or WASD | D-pad or left stick | Wheel |
| Confirm / interact | Enter or Space | A | Left click |
| Back / system menu | Escape | B | Right click |
| Party and equipment | I | Menu | |
| Formation / context | F or E | Y | |
| Chronicle / vehicle | C or V | View or R3 | |
| Accessibility presentation | H | Home | |
| Quick save / load | F5 / F9 | | |
| Attempt withdrawal in battle | Backspace | B | |
| Quit | Q or Quit in the system menu | | |

Escape opens the system menu on the map. In a battle it opens the battle
settings menu and stops the gauges until you return. Ctrl+C leaves the game
running.

In battle, the number keys `1`–`8` pick Attack, Magic, Item, Defend, Row,
Scan, Signature, and Summon; `M` toggles Active/Wait and `P` pauses. The full
reference, including controller battle controls and remapping, is in
[docs/CONTROLS.md](docs/CONTROLS.md). In game, press Escape and then `R`
(controller: B, then X) for the Help page.

## Tests

```sh
make test         # Gameplay, content, rendering, asset and link checks
make status       # Counts and approval state from the current manifests
make review       # Proving scenes, variants, and two review videos
make review-campaign  # Full campaign gallery
make review-details   # Title, vehicle, camera and tile captures
make test-render-goldens  # Compare the reviewed frames against the renderer
```

Every test is headless and deterministic. `--selftest` and the other audit
modes freeze their hashes, so a behavior change shows up as a hash change.
`make test-clang` and `make sanitize` run the strict Clang and ASan/UBSan
suites from a clean tree. CI runs `make test` on a recursive checkout.

The [visual review](assets/graphics/reviews/2026-12-14.json) records assistant
decisions for the remaining runtime artwork. The [release checklist](docs/RELEASE_CHECKLIST.md)
tracks separate device, human play and elapsed-time requirements.

## Project map

- [Gameplay inventory](docs/GAMEPLAY.md): campaign, combat, items, events, and
  the named runtime audits for each system.
- [Controls](docs/CONTROLS.md), [save format](docs/SAVE_FORMAT.md),
  [localization](docs/LOCALIZATION.md), and
  [performance](docs/PERFORMANCE.md): runtime contracts.
- [Architecture](docs/ARCHITECTURE.md): source ownership, generated content,
  persistence, and the checks to run after changes.
- [Presentation](PRESENTATION.md): painted assets, staging, and review
  galleries.
- [Content authoring](content/README.md) and
  [graphics authoring](assets/graphics/README.md): source inputs and
  derivation.
- [Asset provenance](assets/PROVENANCE.md): where every image and sound came
  from.
- [Release checklist](docs/RELEASE_CHECKLIST.md) and
  [test guide](tests/README.md).

The shared SDK provides terminal sessions and input, raster drawing, the
fixed-step clock, audio mixing, asset loading, UI focus, world geometry, story
flags, and atomic storage. Campaign rules and presentation belong to this
repository.

## License

MIT; see [LICENSE](LICENSE). Every name, character, story, image, and sound
is original to this project or CC0; see [assets/PROVENANCE.md](assets/PROVENANCE.md).
