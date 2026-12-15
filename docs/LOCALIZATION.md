# Localization contract

Kilix Fantasy packages player-facing text separately from its rendered art.
The default `en-US` catalog has two parts:

- `content/locales/en-US/game.json` contains 2,050 stable strings used by
  dialogue and guide text, battle goods and enemies, equipment, abilities,
  and the interface labels listed in `INTERFACE_STRINGS`
  (`tools/compile_localization.py`) for battle commands, battle objectives,
  conditions, and the system menu.
- `content/locales/en-US/cinematics.json` contains 103 strings for the eleven
  illustrated scenes and their Chronicle entries.

The build validates both catalogs before compiling them into the executable.
Campaign data is overlaid with the validated runtime catalog, so the packaged
locale is an input to runtime content rather than an unused translation
worksheet.

## Stable IDs

Runtime string IDs are derived from stable content IDs and a semantic field.
Examples include:

```text
dialogue.event.ione-call.line-1
dialogue.script.overprint-awakening.program.step-001
dialogue.speaker.keeper-sen.name
battle.enemy.crowned-wyrm.name
equipment.gear.rootglass-coat.description
ability.spell.fire.name
```

Script step IDs follow the existing append-only program and skip ordering.
Removing, renaming, or adding an unrecognized ID fails the localization
compiler. The `en-US` value must also match its authored source, preventing
silent drift between the campaign and its default locale.

## Variables and plurals

Templates use named ASCII placeholders. `{count}` is reserved for plural
selection; other placeholders must exactly match the template's declared
variables. The runtime formatter rejects missing, duplicate, unknown, or
oversized arguments.

Four templates currently freeze the behavior for scene steps, battle hit
points, carried-goods counts, and ability MP costs. Both singular and plural
forms are required even where English uses the same wording.

## Glyph and layout policy

The current raster font contract is printable ASCII, bytes 32 through 126.
Unsupported glyphs are a build error.

The localization compiler expands every vowel with an ASCII marker and wraps
the complete result through the same algorithm used by runtime rendering. It
rejects any string that cannot fit these budgets:

| Domain | Columns | Lines | Overflow |
|---|---:|---:|---|
| Dialogue | 38 | 5 | Reject |
| Battle | 47 | 3 | Reject |
| Equipment | 38 | 3 | Reject |
| Ability | 47 | 3 | Reject |

The dialogue renderer uses the shared 38-column wrapper and a five-line panel.
Other wrapped runtime panels also use the shared implementation. There is no
silent pseudolocale truncation.

## Validation

Run the compiler and runtime audit with:

```sh
python3 tools/compile_localization.py \
  content/campaign.json content/rules.json \
  content/locales/en-US/game.json --check-only
./kilix-fantasy --localization-test
./kilix-fantasy --localization-render-test build/localization.ppm
```

The runtime audit checks all 2,050 catalog lookups, both plural paths, named
variable substitution, printable glyphs, full pseudolocale wrapping, negative
buffer boundaries, and a deterministic 96-byte report. The render audit draws
the longest pseudo-expanded value in every domain through the real raster text
path and freezes the combined four-frame result.

The compiler and archive verifier share `validate_localization`. It checks
the exact ID set and source strings against the campaign and rules, along
with layout, template and glyph constraints. A release check also changes
one archived string while preserving the count and rebuilding the file
hashes. The verifier must reject the substitution. The runtime CRCs live
in `src/localization.h` and the domain counts in `tests/test_localization.py`.

To rebuild the default catalog after an intentional authored-text change:

```sh
python3 tools/compile_localization.py \
  content/campaign.json content/rules.json \
  content/locales/en-US/game.json \
  content/locales/en-US/game.json --emit-template
```

Review the generated diff before committing it; changing a stable string ID is
a compatibility decision, not a formatting cleanup.
