# Kilix Fantasy

Kilix Fantasy is a runnable skeleton for an original party-based high-fantasy
RPG. It currently demonstrates exploration, a deterministic encounter seam,
headless simulation, rendering, audio-bank hooks, and crash-safe saves. The
map, battle rules, story, and art are deliberately small placeholders.

## Shared stack

- `kilix-top-down-engine`: viewport fitting, camera shake, framebuffer, and
  transformed primitives.
- `kilix-game-kit`: fixed-step clock plus pinned Kitty terminal/input,
  soft-raster, PCM mixer/bank, and kilix-state libraries.
- `kilix-content`: validates the local launch/catalog fragment; it is not part
  of the in-game runtime.
- `python_sound_generator`: external authoring tool selected through `make
  audio`; generated manifests retain deterministic and CC0 Foley provenance.

## Build and run

```sh
git submodule update --init --recursive
make
make test
./kilix-fantasy
```

Controls: WASD or arrows move, Enter/Space acts, B opens the encounter demo,
Escape withdraws, F5 saves, F9 loads, and Q quits. The game requires a Kitty
graphics-capable terminal for interactive play; every test is headless.

`make release-gate` additionally runs all shared-library suites and checks the
audio provider. `make audio` renders the `rpg/core/fantasy` sound bank from the
workspace sound generator.
