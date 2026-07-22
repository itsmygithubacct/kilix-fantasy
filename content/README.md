# Campaign authoring

`campaign.json` is the sole authoritative source for the Crystal Road chapter.
`tools/compile_campaign.py` validates and compiles it into
`build/generated_campaign.h` during every build.

The version-1 schema requires:

- exactly 20-by-12 zone tile maps using the documented runtime tile alphabet;
- unique zone IDs and unique event positions;
- bounded event dialogue, explicit requirement/reward flags, and valid
  transition destinations or boss references, with the matching map symbol at
  each event anchor or an adjacent tile;
- enemy definitions with combat stats, elemental metadata, AI patterns, and
  rewards;
- one-to-three-member encounter formations; and
- one-to-four shop entries granting exactly one in-range item stack or gear
  unlock.

Run `make test-content` after editing. The compiler rejects unknown tiles,
blocked event positions, duplicate events, dangling encounter/enemy references,
invalid flags and malformed formation sizes before C compilation begins.
Nine negative/determinism tests exercise malformed scalar types, coordinates,
reachability, flag-gating cycles, AI domains, rewards, and boolean confusion.
Generated headers are written to a same-directory temporary file and atomically
replaced only after validation and durable flushes succeed.

The schema intentionally stays game-local. The pinned `kilix-content` project
validates installation metadata only and is not modified by campaign work.
