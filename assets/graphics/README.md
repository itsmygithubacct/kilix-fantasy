# Kilix Fantasy graphics pack

This directory contains the first original production graphics pack for Kilix Fantasy. It was generated on 2026-07-22 with OpenAI's built-in image generator exclusively from original Kilix Fantasy descriptions and visual direction. The resulting pack contains original setting, character, interface, and environment designs.

`source/` preserves immutable generated masters, including magenta chroma sheets. `atlases/` contains chroma-cleaned, despilled PNGs normalized to exact cell grids. `bitmaps/backdrops/` contains each battle scene as both a 320×180 PNG and a P6 PPM. The runtime decodes the six functional PNG atlases through its bounded zlib loader, loads the four PPM battle scenes through soft-raster, and falls back to code-native graphics when an optional runtime file is unavailable. The larger backdrop atlas remains the immutable source for the four runtime-sized scenes.

The machine-readable contract is in `manifest.json`. Cell coordinates are zero-based: `x = column * cell_width`, `y = row * cell_height`. Transparent sheets use straight RGBA; environment and backdrop sheets are opaque. Use nearest-neighbor sampling for pixel art.

Run `make test-graphics` after changing any generated file or grid metadata, then run `make test-headless` to update or verify the runtime render goldens. This provenance record documents the workflow; it is not a legal opinion about any particular distribution.
