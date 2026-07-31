# Kilix Fantasy graphics pack

This directory contains the first original production graphics pack for Kilix Fantasy. It was generated on 2026-07-22 with OpenAI's built-in image generator exclusively from original Kilix Fantasy descriptions and visual direction. The resulting pack contains original setting, character, interface, and environment designs.

`source/` preserves immutable atlas masters, including magenta chroma sheets;
new roster revisions use sibling masters rather than rewriting earlier source
generations.
`atlases/` contains chroma-cleaned, despilled PNGs normalized to exact cell
grids. The retained transparent character master is converted into native
16×24 field sprites and native 32×32 battle/menu sprites, both with binary
alpha, bottom-center anchors, and a 15-color-per-cell budget. The first sixteen
rows cover all twelve permanent members, three named guests, and Mira's
Stormwritten form. Another forty complete rows cover 24 civilian, eight civic,
and eight hostile/controlled roles across age, build, profession, and region;
twelve final rows cover the named supporting cast. Every row has
deterministic, identity-specific palette, silhouette, prop, travel, action,
and hurt treatment. The opaque
environment board is deliberately converted into native 16×16 runtime tiles
with an eight-color-per-cell budget, and the native 48×40 vehicle atlas has
binary alpha, bottom-center anchors, and a 24-color-per-cell budget. The enemy
atlas is component-repacked from its retained transparent master, converted
to binary-alpha native pixels, and palette-limited so detached particles
remain with their monster without crossing a row boundary. Runtime drawing
crops every pose to its own native bounds without resampling. Each packed
enemy pose is also mirrored to face left toward the party from its battle
position; the immutable source master remains unchanged.
Interface motifs are packed at 8×8, item/effect cells at 24×24 with native
16×16 icons and 22×22 effects, and dialogue portraits at 40×40. The portrait
sheet supplies neutral, concern, resolve, and injured cells for all fifteen
permanent/guest identities and twelve named supporting characters. These
atlases also use binary alpha and declared palette limits. Together the eight
functional atlases contain 7,243 native cells, as counted by
`tools/validate_native_graphics.py`.
`bitmaps/backdrops/` contains each battle scene as both a native 256×152 PNG
and a P6 PPM. All sixty backdrops use accepted OpenAI-generated high-resolution
sources and the exact 256×152, 128-color reductions selected during the
2026-07-30–31 visual review. Both layers and their prompts, hashes, and lineage
are retained under `source/generated-backdrops/`. These reductions remain
`scaffold` assets: selection during this review does not turn reduced
high-resolution art into native-grid redraws or formal release approval.
The backdrop builder now requires reviewed generated-source coverage for every
battle backdrop and reproduces each accepted native candidate exactly.
`cinematics/` contains eleven 640×360 composition references,
matching 320×180 review derivatives, a semantic scene index, a
deterministic derivative ledger, and `native-scenes.json`: the integer-only
native staging program used by the game. The larger composition masters are
not packaged here.

No asset in this pack has been visually approved. `manifest.json` records the
lifecycle state of all 79 records: 68 runtime-loaded records are `scaffold`
and the eleven cinematic composition references are `concept`. There are no
`candidate` and no `approved` records, and `visual_approval.human_approved`
is `false`. Passing `make test-graphics` is technical validation only;
`visual_approval.technical_validation_is_approval` is `false` by contract.

The runtime decodes the eight functional PNG atlases and sixty native PNG
backdrops through its bounded shared image cache. Cinematics are rendered directly from
native atlas cells, backdrop pixels, primitive overlays, integer camera
tracks, and page masks; the composition references and review derivatives are
never decoded at runtime. Encounter and cinematic renderers retain native
fallback presentation when an optional backdrop is unavailable. P6 PPM files
remain compatibility exports for validation and external tooling.

The runtime graphics contract is in `manifest.json`; `source-manifest.json`
hashes all one hundred thirty-five retained graphics inputs and records each
lineage edge to a current source or runtime atlas. Cinematic semantics and
localized string IDs are in `cinematics/index.json`. Cell
coordinates are zero-based: `x = column * cell_width`,
`y = row * cell_height`. Transparent sheets use straight RGBA; environment,
backdrop, and cinematic sheets are opaque. Use nearest-neighbor sampling for
grid-authored atlases. Cinematic masters use the recorded centered 1664×936
crop and a Lanczos downsample before runtime pixel scaling.

Run `make character-atlases` after intentionally changing the retained
transparent character master, and `make ui-atlases` after changing retained
interface, item/effect, or portrait masters. Run `make battle-backdrops` after
changing the retained backdrop board or an accepted generated candidate.
Generated candidate changes must also update
`source/generated-backdrops/provenance.json`. Run `make environment-atlas`
after intentionally
changing the retained environment board. Run `make enemy-atlas` after
intentionally changing the retained transparent enemy master. Run
`make vehicle-atlas` after
intentionally changing the retained vehicle source sheet. Run
`make test-graphics` after changing any generated file,
scene index, native scene program, or grid metadata, then run
`make test-headless` to update or verify runtime render goldens. The native
scene compiler checks the 256×224 canvas, 256×152 stage, 60 Hz timing,
integer-keyframed motion, atlas bounds, page masks, reduced-motion frames, and
source hashes before generating the runtime table. Review derivative
sets can be rebuilt with
`make cinematic-assets CINEMATIC_SOURCE_INDEX=... CINEMATIC_SOURCE_ROOT=...`;
`CINEMATIC_SOURCE_ROOT` is the base directory against which the index's
relative image paths resolve. The build verifies source checksums before
replacing derivatives. This provenance record documents the workflow; it is
not a legal opinion about any particular distribution.
