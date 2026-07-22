# Test assets

`fixtures/v1.hex` and `fixtures/v2.hex` are direct byte goldens for the two
previously shipped save payloads. `--fixture-test` decodes the text hex, checks
the exact payload sizes, migrates both through the production decoder, and
asserts version-2 inventory/currency semantics.

The in-process genre test also constructs both formats field by field, rejects
unknown versions, oversized formations, invalid boss phases, and nonzero
reserves, then round-trips every version-3 campaign subsystem. The 24,000-tick
campaign test validates state after every fixed update and enforces its final
save CRC.

`test_campaign_compiler.py` covers schema rejection and atomic deterministic
generation. The release gate also rejects checksum tampering and traversal
entries, builds the archive twice byte-for-byte, and runs its version,
simulation, campaign, and audio checks from an extracted package root.
