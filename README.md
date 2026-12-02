# Kilix Fantasy

Kilix Fantasy is an original party RPG for Kitty-graphics terminals, written
in C11 on the shared Kilix game SDK. Version 0.8.0 has a playable campaign from
the Verdant March through three changing worlds, the Last Atlas, three endings,
and an explorable postgame. Four-member active-time battles support twelve
permanent heroes, equipment, magic, summons, and character-specific commands.

The current build uses painted artwork on a 480×270 canvas, with a separate
384×216 large-text layout. The cast, NPCs, and enemy pose banks are populated;
field environments, some cinematic staging, portraits, and vehicle polish
still need work. The game is a completion candidate, not a qualified release.

## Build and play

The development build needs a C11 compiler, Make, Python 3, zlib development
headers, and the pinned submodules. Graphics validation and review galleries
also need Pillow; review videos need FFmpeg. The source-authoring audit has
additional dependencies described in [PRESENTATION.md](PRESENTATION.md).

```sh
git submodule update --init --recursive
make
./kilix-fantasy
```

Use a terminal supporting the Kitty graphics and keyboard protocols. Move with
WASD or arrows, interact with Enter/Space, open the system menu with Escape,
and quit with Q. Controller navigation and all keyboard shortcuts are listed
in [docs/CONTROLS.md](docs/CONTROLS.md). Saves and diagnostic logs belong in the
platform user-data directory, independently of the installation directory.

## Validate and review

```sh
make status              # Counts and approval state from the current manifests
make test                # Gameplay, content, rendering, asset and link checks
make review              # Twelve proving scenes, variants, and two videos
make review-campaign     # Campaign-wide field, battle, story and cast gallery
```

Open `build/review/index.html` or `build/campaign-review/index.html`. Captures
record the candidate pixels; rendering them does not approve them.

`make test-clang` runs the strict Clang suite, and `make sanitize` runs the
ASan/UBSan suite. Both rebuild from a clean tree. `make release-gate` additionally
runs shared-library checks and package validation; it reaches the same graphics
approval gate as `make package` and cannot currently complete. `make clean`
removes `build/`, the executable, and `dist/`; preserve review evidence elsewhere
before using a clean-build target.

The owner has authorized the assistant's visual review to satisfy graphics
approval. Approval must still describe the exact asset checksum and the scenes
reviewed, and must not be recorded as human observation. Remaining visual work,
external playtests, physical-device checks, and the literal 24-hour soak are
tracked in the [release checklist](docs/RELEASE_CHECKLIST.md).

## Project map

- [Gameplay inventory](docs/GAMEPLAY.md): campaign, combat, items, events, and
  the named runtime audits for each system.
- [Presentation](PRESENTATION.md): painted assets, staging, galleries, and
  outstanding visual work.
- [Architecture](docs/ARCHITECTURE.md): source ownership, generated content,
  persistence, and the checks to run after changes.
- [Content authoring](content/README.md) and
  [graphics authoring](assets/graphics/README.md): source inputs and derivation.
- [Save format](docs/SAVE_FORMAT.md), [localization](docs/LOCALIZATION.md), and
  [performance](docs/PERFORMANCE.md): runtime contracts.
- [Test guide](tests/README.md): deterministic regression coverage and its limits.

The shared SDK provides terminal sessions/input, raster drawing, the fixed-step
clock, audio mixing, asset loading, UI focus, world geometry, story flags, and
atomic storage. Campaign semantics and presentation remain project-owned.
Research notes, generated review captures, and machine-specific qualification
records stay outside published source.
