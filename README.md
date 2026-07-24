# Kilix Fantasy

Kilix Fantasy is an original, data-driven party RPG campaign foundation built
on the Kilix shared terminal-game stack. Version 0.3.0 contains a coherent
Crystal Road chapter from the Verdant March through Lumen Village, Rootglass
Hollow, the Sky Archive, and the multipart Crowned Wyrm finale.

## Implemented campaign and RPG systems

- Five authored overworld, town, dungeon, and interior zones with collision,
  gated transitions, encounter regions, a shallow-water skiff, event triggers,
  shops, treasure, save points, checkpoints, dialogue, and cutscenes.
- Persistent quests and world flags that unlock routes, spells, equipment,
  formation commands, boss encounters, and changed event presentation.
- Arden, Mira, and Sol have distinct jobs, rows, equipment slots, owned gear,
  inventories, spell-learning masks, HP/MP/XP growth, and five conditions.
- Target-selectable three-enemy formations, front/back-row modifiers,
  elemental weakness and resistance, patterned enemy AI, defend/item/escape
  consequences, and multi-part bosses with phase changes and area attacks.
- An original graphics pack with party animation, nine enemy families,
  thirty-two environment tiles, items/spells/statuses, portraits, interface
  components, and four encounter backdrops. Grid-exact PNG atlases and
  320x180 PNG backdrops live under `assets/graphics/`, with P6-PPM compatibility
  exports retained for tooling. `kilix-assets` validates the versioned manifest,
  owns the shared PNG cache, and slices atlas cells used for world actors,
  animated battles, target/spell cues, inventory icons, equipment portraits,
  and dialogue portraits. World heroes are foot-anchored; downward walking
  preserves the idle upper body byte-for-byte while alternately lifting the
  straight frontal legs, keeping Arden centered and forward-facing. Upward
  steps likewise keep equipment stable. Programmatic rendering remains the
  deterministic missing-asset fallback, including high-contrast and
  reduced-motion presentation.
- Crash-safe 512-byte version-3 saves preserve the complete campaign state and
  explicitly migrate the shipped 160-byte version-2 and 40-byte version-1
  formats through the shared bounded dispatcher. Golden fixtures exercise both
  migrations.

The authoritative campaign is [content/campaign.json](content/campaign.json).
The game-local compiler validates its schema and cross-references, then emits a
deterministic header under `build/`; generated output is never checked in.
`kilix-content` remains responsible only for immutable distribution metadata,
not game logic or campaign schemas.

## Shared stack

- `kilix-top-down-engine`: viewport fitting, camera shake, framebuffer, and
  transformed software-rendering primitives plus visible-cell culling.
- `kilix-world`: projection-independent grid rules and the top-down cell
  layout adapter used by movement and rendering.
- `kilix-game-kit`: fixed-step clock and pinned Kitty terminal/input,
  soft-raster, PCM mixer/bank, and kilix-state libraries.
- `kilix-assets`: manifest-driven PNG ownership, portable roots, cache limits,
  and grid atlas regions.
- `kilix-ui`: shared panels, dialogue/portrait layout, menus, meters, and
  prompts plus the live reusable shop composite.
- `kilix-story`: transactional world/event flag progression.
- `kilix-content`: validates the pinned launch/catalog fragment.
- `kilix-game-tools`: shared catalog, audio, and graphics release validation.
- `python_sound_generator`: external authoring provider for the approved
  fantasy bank. The runtime and portable release gate validate all 64 bundled
  WAVs and their CC0 provenance without requiring the generator checkout.

## Build, test, and package

```sh
git submodule update --init --recursive
make
make test
make release-gate
make package
./kilix-fantasy
```

`make release-gate` runs campaign compilation, local and shared-library tests,
the 24,000-tick deterministic campaign, save fixtures, enforced render/state
goldens, strict Clang, ASan/UBSan, schema-negative tests, checksum/traversal
rejection, byte-reproducible packaging, and extracted-package smoke tests.
`make authoring-gate` additionally audits the external sound provider when its
pinned sibling checkout is available at `../../python_sound_generator`.
`make test-graphics` independently verifies atlas dimensions, alpha contracts,
semantic grids, provenance, safe paths, and SHA-256 checksums. The headless
runtime test additionally decodes all manifest-selected PNG resources, renders five
screen modes plus the missing-asset fallback, and enforces their aggregate
golden. Packages include the cleaned runtime graphics and omit the larger
generated source masters.

## Controls

- World: WASD/arrows move, Enter/Space interacts, `1` makes Arden complete a
  visible Bronze Blade practice swing anywhere, `I` opens party equipment,
  `H` cycles standard/high-contrast/reduced-motion presentation, `B` starts
  a local encounter, F5 saves, F9 loads, Escape backs out, and `Q` quits.
- Battle: `T` or left/right selects targets, `R` cycles learned spells,
  `1` attacks, `2` casts/uses the selected job art, `3` uses a context-sensitive
  item on the selected ally, `4` defends, and `5` changes row once unlocked.
- Shop/menu: number keys purchase listed stock, arrows select party members,
  Enter equips the next compatible owned item, and Escape closes the panel.

The terminal must support Kitty graphics for interactive play. Every automated
test is headless.
