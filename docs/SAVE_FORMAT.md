# Save compatibility contract

Kilix Fantasy stores state through `kilix-state`; the payload itself is an
explicit little-endian sequence of 32-bit fields followed by zeroed reserve
space.

- Version 3 (`KFTN`, 512 bytes) stores zone/checkpoint state, quest and event
  flags, complete inventory/equipment/spell state, party and encounter state,
  target/menu selections, vehicle state, and accessibility preferences.
- Version 2 (`KFTN`, 160 bytes) is decoded with its original ordered-party
  layout. Starter loadouts and spell masks are inferred, old enemy kind 2 maps
  to the Wyrm Core, and the old potion/contact fields map into version-3 state.
- Version 1 (`KRG1`, 40 bytes) maps its single-character HP/MP, currency,
  progress, step, and RNG fields into a fresh three-character campaign.

Decoders reject unknown versions, out-of-range fields, invalid formations,
blocked positions, inconsistent boss phases, impossible loadouts, and nonzero
reserved bytes before replacing live state. The validation bound for enemy
arrays is established before any formation iteration. New fields must consume
reserved version-3 space or introduce a new payload version with direct
fixtures for every retained migration path.
