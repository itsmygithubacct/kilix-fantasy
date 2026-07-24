# Test assets

`fixtures/v1.hex` and `fixtures/v2.hex` are direct byte goldens for the two
previously shipped save payloads. `--fixture-test` decodes the text hex, checks
the exact payload sizes, migrates both through the production decoder, and
asserts version-2 inventory/currency semantics.

The in-process genre test also constructs both formats field by field, rejects
unknown versions, oversized formations, duplicate actor IDs, invalid boss
phases, malformed tactical state, impossible bestiary discovery, inactive
condition durations, invalid log entries, and nonzero reserves. It directly
migrates versions 3–6 and round-trips every version-7 campaign, cinematic,
ATB, formation, objective, condition, bestiary, and battle-log subsystem in
the 4 KiB envelope.

The Phase 2 interaction matrices cover every target mode and retarget policy,
all five formations, all eight elements plus non-elemental damage, equipment
affinities, split power, rows, guard, variance, criticals, caps, every
condition, all effect kinds, all four objective kinds, transformations,
spawned adds, scan persistence, and the bounded reaction priority chain.
ATB checks cover fixed timing vectors, five speed profiles, Active/Wait
policies, pause/focus boundaries, multiple ready allies, reverse-order
selection, action phases, formation- and speed-sensitive escape, autopilot
fallback, and exact mid-action continuation. Cinematic checks cover
stable-node save/resume, skip equivalence, dialogue skip equivalence,
idempotent postconditions, and replay without story mutation. The 24,000-tick
campaign test validates state after every fixed update and enforces its final
save CRC.

The graphics test decodes all six runtime PNG atlases, four PNG backdrops, and
eleven cinematic PNGs, checks semantic edge cells, and renders world,
equipment, dialogue, shop, battle, cinematic, high-contrast cinematic, and
Chronicle states. It verifies both world and cinematic missing-asset fallbacks
and enforces one aggregate scene CRC. Standalone render goldens cover the
high-contrast multipart boss and the Crown Unbound presentation.

`test_profiles.py` verifies the exact 95-requirement inventory, honest
completion claims, safe evidence, Active/Wait semantics, stable namespaces,
campaign index bindings, and save/runtime constant agreement.
`test_campaign_compiler.py` and `test_cinematic_compiler.py` cover schema
rejection, semantic trigger parity, localized text completeness, derivative
integrity, and atomic deterministic generation. The release gate also rejects
checksum tampering and traversal entries, builds the archive twice
byte-for-byte, and runs its version, simulation, campaign, audio,
graphics-decoder, and both render-golden checks from an extracted package
root.
