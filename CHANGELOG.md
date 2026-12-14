# Changelog

All notable changes to Kilix Fantasy. Versions follow the `RELEASE_VERSION`
in the Makefile and the string printed by `kilix-fantasy --version`.

## Unreleased

### Art

- Repainted field and battle animation sheets. Sprites retain fine detail at
  larger terminal sizes and share their foot anchors across movement, action,
  dialogue and menu views.
- Added painted cave floors, shale ridges, root-bound walls, crystal
  outcrops and interactive fixtures throughout the Rootglass relay chambers
  and the later-world Hollow layouts.

### Fixed

- The game can load and save progress when `~/.local/share` is a symlink.

- Starting in a terminal that is still opening its tab no longer fails:
  the graphics probe waits three seconds and runs once more when the
  reply comes late, so `kilix games play` reaches the title screen.
- A build started from any working directory finds its graphics beside the
  executable instead of stopping with "could not load required graphics
  assets".

## 0.9.0

### Added

- Title screen with painted key art and crest, an animated logo, a menu
  (Continue, New Journey, Load Game, Settings, Controls, Quit), and an intro
  reveal that respects reduced motion.
- Attract mode: after 30 idle seconds the title plays a scripted demo of the
  real simulation (village, overworld, an automatic battle, and an Act II
  story scene). Any input returns to the title.
- Difficulty: Story, Standard, and Veteran scale enemy health and the damage
  enemies deal to the party. Rewards and party damage never change. Chosen at
  New Journey, adjustable from Settings, and saved in the existing settings
  word of the v12 save, so older saves load as Standard.
- Mouse support: wheel navigation, left-click confirm, right-click back, and
  hover/click selection on the title.
- `--skip-title`, `--title-test`, `--title-capture DIR`, and
  `--difficulty-test` command-line modes, with tests.
- README screenshots, this changelog, asset provenance
  (`assets/PROVENANCE.md`), and a CI workflow that runs `make test` on a
  recursive checkout.

### Changed

- Interface windows use an original deep-teal and brass skin with a warm gold
  accent.
- Original names replace genre-borrowed ones: the currency is Marks, and the
  items and spells are Greater Potion, Grand Potion, Mana Draught, Frost, and
  Purify. The early slime foe is the Bogjelly Knight, and the battle tutorial
  is "Readiness Battle".
- Help draws its key and action columns separately, and lists mouse input.
- Painted bosses, regions, fields, and the Lantern Cut cinematic were revised
  after a staging review. Save, story-flag, and field-guide code moved out of
  `game.c` into their own modules.
- Performance budgets measure process CPU time, so a busy build host cannot
  fail them.
- The packaging release gate became a manually triggered workflow.

## 0.8.0

- Complete campaign from the Verdant March through three changing worlds, the
  Last Atlas, three endings, and the postgame.
- Twelve permanent heroes, four-member battles with readiness gauges, rows,
  equipment, magic, summons, and signature commands.
- Painted 480×270 presentation with a 384×216 large-text layout, illustrated
  cinematics, and a full painted cast, NPC, and enemy roster.
- Three manual save slots plus autosave and recovery, atomic writes, and
  deterministic runtime audits for every major system.
