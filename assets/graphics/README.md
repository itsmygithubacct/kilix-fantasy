# Graphics and authoring

Kilix Fantasy renders original painted characters and environments on a
480×270 canvas, with a separate 384×216 large-text layout. See
[the presentation report](../../PRESENTATION.md) for the current rollout and
[the release checklist](../../docs/RELEASE_CHECKLIST.md) for qualification.

## Runtime assets

`manifest.json` is the asset registry; `source-manifest.json` records source
hashes and derivation. Run `make status` from the project root for current
counts and approval states.

The runtime loads eight atlases. Four contain the painted field cast,
battle cast, enemies and effects. Four contain native environment tiles,
interface cells, item icons and vehicles. The original `characters`,
`party-battle`, `enemies` and `portraits` sheets remain in the source
and validation inventory. Dialogue uses the field cast and name tabs.

- Painted field and battle actors use 92×92 source cells with soft alpha.
  All sixteen cast identities and 52 NPCs have 24 field poses. The sixteen
  battle identities have twelve poses. Field actors are drawn at the map's
  smaller authored scale, independently of their source-cell resolution.
- The painted enemy bank has 125 identities, each with idle, attack, and
  defeated drawings, in 204×112 cells. It includes ordinary creatures, boss
  visuals, and the explicit missing-identity sprite.
- Painted effects have eight elemental families and six frames per family.
- The masks and palettes in `tools/native_*.py` define the native sheets.
  The matching repackers check each drawing against its cell size and palette.
  The registry records the source hashes as well as the packed PNG hash.
  The original reductions are reference material for the grid dimensions.
- Seven Crowned fields pair existing plate samples with the eight surfaces
  in `painted.crossings`. The renderer follows the gameplay cells at every
  corner of the water or terrain boundary. It leaves room below each foot.

The revised cast sheets use flat saturated keys. Recreate a revised row with
`tools/painted_cast_pipeline.py`, the source named in its row derivation,
`--flat-key`, and either `--battle` or `--field-complete`. Supply the recorded
field body height, an output directory and `--check` to compare the result.
`tools/repack_cave_materials.py` packs four original paintings into the
streamed Rootglass sheet, including aligned foot contacts for the fixtures.

Painted plates stream through one field slot and one battle/story slot. All
sixty battle stages require painted bindings. The sixty older 256×152 reductions
remain validated authoring artifacts and are not decoded by the runtime.
Required actor banks must load successfully; missing actors are not replaced
with geometric figures. A missing or unreadable required stage fails rendering.
Peak decoded memory is bounded by the 128 MiB cache budget.

`cinematics/native-scenes.json` defines the runtime staging: actors, page masks,
camera tracks, overlays, and floor areas. The eleven composition references
and their review derivatives are not the runtime scene renderer. Where present,
painted story plates supply the environment while the scene program stages
individual actors. Scenes without a dedicated painting use their declared
painted battle setting. An unreadable bound story painting reports failure.
PNG and PPM forms are retained for the declared consumers.
The Lantern Cut bridge landing and revised Lumen Village paving have separate
masters and prompts in `source/painted/`; their preceding source art is retained
in the provenance chain. The village runtime filenames remain stable.
Rootglass Hollow's revised slate floor likewise retains its original master
and a separate revision prompt. Its runtime bitmap is an exact full-image crop
of the new master.
The Crowned Verdant March revision retains five generated stages and their
prompts, plus three technical placement guides. Its runtime image is the exact
v6 master. The guides locate collision cells and standing contacts; they are
authoring inputs, not runtime art. The collision map and capture positions
remain unchanged.
Overprinted March retains nine generated stages and seven technical contact,
layout and water-footprint guides. The exact v10 master restores the missing
deep ponds and exposed-root terrain; PNG and PPM contain identical RGB pixels.
Its source chain also records the Crowned v6 master used for material reference.
Manyroad March's v4 master restores its stepped deep-water channel and rough
root patches. Three generated stages, their prompts and three layout/correction
guides are retained; the original plate and Overprint v10 are recorded inputs.
Both March revisions preserve the campaign's terrain and capture positions.
Sky Archive's v3 master lowers the interior shelves and foreground balustrade,
shortens shelf faces, and aligns its reading stands with their interaction row.
Both generated revisions and their prompts are retained. Eight additional
standing-position captures checked the previously obstructed corridors.
Mallow & Steel's v5 master places low counters and side fixtures on their
collision cells and clears the southern walking row. Four generated revisions,
their prompts and two technical guides are retained. The PNG is the exact
master; its PPM has identical RGB pixels. Review includes the center-field and
proving positions in four display variants, ten additional standing positions,
and an entry, approach and purchase probe with Mallow's named service actor.
Orrery Reach's v6 master restores both raised enclosures, reduces its fixtures
and lowers the foreground rail. The runtime draws the crystal above a plain
painted plinth. Five revisions, five prompts and three technical guides retain
the correction history. Four display variants and fourteen standing positions
were reviewed against the unchanged terrain map.
Last Atlas's v4 master adds the missing six-cell rubble barrier and offsets
the interior walls to clear neighboring standing contacts. Three generated
revisions, their prompts and three technical guides are retained. The exact
master was reviewed in four display variants and fifteen extra positions;
the collision map and character anchors remain unchanged.

## Review and approval

The owner has authorized assistant visual review. Approval records identify
that reviewer kind and bind to the exact asset checksum and inspected scenes;
they do not claim a human observed the result. See the [October review](reviews/2026-10-21.json) and the
[December cast and Hollow review](reviews/2026-12-03.json). The
[remaining runtime review](reviews/2026-12-14.json) covers the four native
sheets, field cast, enemies, effects, title and field materials. Run
`make review-details` to reproduce the supplemental views.

The release gate requires approval for runtime-loaded default-profile assets.
Retired atlases, legacy backdrop reductions and cinematic composition references
remain in the validated catalog with their actual authoring states. They do not
block runtime approval. The validator checks runtime membership before applying
that scope.

Technical validation, a unique checksum, or deterministic regeneration does
not approve artwork. Approval requires actual inspection at the authored scale,
in context, in grayscale, and in the accessibility layouts. Animated assets
also require pose/anchor review. A repack invalidates stale approval. A partial
asset approval does not freeze the separate scene-golden ledger or qualify a
release. Palette-limited legacy reductions retain their scaffold classification.
The source audit corrected stale reduction labels on four Verdant plates and
seven field plates after proving exact pixel identity with their painted
masters. Their recorded crops are checked against both PNG and PPM derivatives.

## Editing and validation

Preserve original masters and prompts in `source/`; add a new master for a
revision instead of overwriting a source used by existing provenance. Update
`source-manifest.json` and the relevant derivation metadata with the result.

Battle floors must support the whole rendered formation, including the near
corners in back attacks and pincers. The party's diagonal spans rows 134–176
on the 480×180 battlefield; a platform that ends at row 150 leaves the nearest
fighter beyond its edge. Keep the foreground contact area clear of drops,
water, raised props and vertical platform faces. Inspect enlarged contact-area
crops as well as the complete scene. Include alternating front/back rows: the
renderer reserves horizontal space between neighboring faces even when their
combat ranks differ. The bitmap `ground_y` value is an authoring marker; it does not move the runtime party or enemy formation.

Painted importers are `tools/painted_cast_pipeline.py` and
`tools/painted_enemy_pipeline.py`. Their complete authoring audit requires the
chroma-key utility, Pillow, NumPy and SciPy described in PRESENTATION.md.
`make test-painted-enemy-sources` reconstructs and compares the installed bank.
Battle sheets are split at empty gutters, with separate column boundaries for
each row when weapon extents differ. A pose crossing an equal-cell line must
remain whole. The importer rejects overlapping drawings without a clear gutter
and records its cuts, shared scale and alpha threshold for reproducibility.

Legacy repackers are exposed through `make character-atlases`, `ui-atlases`,
`environment-atlas`, `enemy-atlas`, `vehicle-atlas`, and `battle-backdrops`.
These commands maintain their own retained assets; they do not replace the
painted bank or approve the result. Generated-backdrop lineage is recorded in
`source/generated-backdrops/provenance.json`.

After changing assets or staging, run `make test-graphics` and
`make test-headless`, then inspect `make review` and the affected campaign
scenes. Do not refresh expected render checksums merely to silence a failure;
first identify the intended pixel change and review the result.

Use `--cinematic-presentation-capture SCENE_ID DIR` to capture one cinematic's
pages and accessibility variants without regenerating the whole campaign.
Use `--battle-presentation-capture BACKDROP_ID DIR` for one battle stage;
the backdrop ID is its manifest ID without the `painted.` prefix, such as
`battle-region.lantern-manyroad` or `battle-boss-08`. Each command writes all
five display variants as review candidates.
`--cast-presentation-capture DIR` captures the four party groups in ready,
action, critical and victory states, with the same five variants.
`--npc-presentation-capture DIR` captures each of the 52 NPC placements.
`--field-presentation-capture DIR` captures every registered painted field,
including its authored world variants. A bound plate that cannot load fails
the capture so missing artwork cannot disappear from the review set.
The [presentation report](../../PRESENTATION.md) includes a gallery example.
