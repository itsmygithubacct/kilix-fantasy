# Kilix Fantasy graphics pack

This directory contains the first original production graphics pack for Kilix Fantasy. It was generated on 2026-07-22 with OpenAI's built-in image generator exclusively from original Kilix Fantasy descriptions and visual direction. The resulting pack contains original setting, character, interface, and environment designs.

`source/` preserves immutable atlas masters, including magenta chroma sheets;
new roster revisions use sibling masters rather than rewriting earlier source
generations.
`atlases/` contains chroma-cleaned, despilled PNGs normalized to exact cell
grids. The enemy atlas is component-repacked from its retained transparent
master so detached particles remain with their monster without crossing a
row boundary. `bitmaps/backdrops/` contains each battle scene as both a 320×180 PNG
and a P6 PPM. `cinematics/` contains eleven approved 640×360 PNGs, matching
320×180 PNG/P6-PPM runtime derivatives, a semantic scene index, and a
deterministic derivative ledger. The larger cinematic source masters are not
packaged here.

The runtime decodes the six functional PNG atlases, four PNG battle scenes,
and available cinematic PNGs through its bounded shared image cache.
Encounter and cinematic renderers fall back to code-native presentation when
an optional image is unavailable. P6 PPM files remain compatibility exports
for validation and external tooling.

The runtime graphics contract is in `manifest.json`; `source-manifest.json`
hashes all ten retained atlas inputs and records each lineage edge to a
current source or runtime atlas. Cinematic semantics and localized string IDs
are in `cinematics/index.json`. Cell
coordinates are zero-based: `x = column * cell_width`,
`y = row * cell_height`. Transparent sheets use straight RGBA; environment,
backdrop, and cinematic sheets are opaque. Use nearest-neighbor sampling for
grid-authored atlases. Cinematic masters use the recorded centered 1664×936
crop and a Lanczos downsample before runtime pixel scaling.

Run `make enemy-atlas` after intentionally changing the retained transparent
enemy master. Run `make test-graphics` after changing any generated file,
scene index, or grid metadata, then run `make test-headless` to update or verify runtime
render goldens. Approved source sets can be rebuilt with
`make cinematic-assets CINEMATIC_SOURCE_INDEX=... CINEMATIC_SOURCE_ROOT=...`;
`CINEMATIC_SOURCE_ROOT` is the base directory against which the index's
relative image paths resolve. The build verifies source checksums before
replacing derivatives. This provenance record documents the workflow; it is
not a legal opinion about any particular distribution.
