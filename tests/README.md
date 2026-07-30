# Test assets

`fixtures/v1.hex` and `fixtures/v2.hex` are direct byte goldens for the two
previously shipped save payloads. `--fixture-test` decodes the text hex, checks
the exact payload sizes, migrates both through the production decoder, and
asserts version-2 inventory/currency semantics.

The in-process genre test also constructs both formats field by field, rejects
unknown versions, oversized formations, duplicate actor IDs, invalid boss
phases, malformed tactical state, impossible bestiary discovery, inactive
condition durations, foreign signature kits, malformed forms and roster
identities, invalid log entries, and nonzero reserves. It directly migrates
versions 3–11 and round-trips every version-12 campaign, cinematic, roster,
scenario-party, alternate-form, command, ATB, formation, objective,
condition, bestiary, battle-log, transformed-world, vehicle, party-location,
encounter-cadence, authored-event, 80-item, and 168-gear subsystem in the
8 KiB envelope.

`test_release_clean.py` freezes the release policy and scans the complete
264-file candidate public source inventory at CRC `6d73bec4`. Exactly 137 PNG,
PPM, and WAV files must be declared and SHA-256 matched through the audio, graphics,
graphics-source, and cinematic manifests; eight pinned submodules and sixteen
source licenses must resolve. Mutation tests prevent weakening blocked
formats, path classes, signatures, runtime options, dependency URLs, license
mappings, media hashes, or provenance. The packaged rejection matrix then
rebuilds nine checksum-consistent invalid archives and requires each path,
signature, undeclared-media, provenance, license, policy, or runtime-option
violation to remain release-blocking.

`test_save_boundaries.py` runs the atomic save matrix twice against CRC
`df7e689a`. It covers all twelve runtime modes, including ordinary inventory,
all seven action phases, and
seven nested authored-event resume forms, including an authored shop service.
Twenty-six required domains must
round-trip byte-identically, including nondefault roster/multi-party,
equipment, magic, RNG, transformed-world, vehicle, encounter, action, event
VM, story, checkpoint, settings, and settled air-travel markers; source and
restored states then advance through the next transition in lockstep.
The same module runs the five-entry storage matrix twice against CRC
`3eeace86`. It verifies three isolated manual slots and their previews,
valid-only autosave rotation, corrupt-autosave recovery and healing,
`campaign.save` migration, and preservation of the last committed entry when
the next write runs under simulated exhausted storage. Argument tests reject
missing, extra, and relative storage roots.

The in-process genre test audits all 80 goods, their exact eight-role and
three-policy distributions, 71 commercial bindings, field group recovery,
spell-teaching eligibility, protected scripted/key behavior, consumable and
reusable battle actions, escape cleanup, and byte-identical version-12
save/continuation/record/replay. The input walk reaches Items from the system
menu on both devices, and the standalone render golden includes the populated
inventory screen.

`test_event_boundaries.py` runs the storage-backed continuation matrix twice
against CRC `038159f8`. It freezes authored party-switch and map-transition
handoffs, resumes their next encounter identically after manual load, recovers
the last committed boundary after an uncommitted advance, and proves that a
quit/restart inside the Census of Rain Route Exchange returns to the same shop
and completes the event identically after the service closes.

`test_compiler_negative.py` freezes the 139-case malformed-content corpus at
CRC `69081f7d`. Every one of 35 campaign/cinematic record families, 88
cross-record relations, and 16 spell fields has a unique mutation and expected
rejection, including campaign-to-cinematic links, derivative asset integrity,
map reachability, and all authored battle, roster, event, service, vehicle,
magic, and equipment references.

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

`test_action_lifecycle.py` runs the committed-action matrix twice against CRC
`4a3f1cea`. It freezes selected, preparation, execution, resolution, recovery,
complete, and cancelled boundaries; exact phase durations; death interruption
and cancelled-state persistence; stable-ID retargeting; invalid-target
preflight; post-commit empty-side cost/fizzle; reflection and replacement
priority; and delayed leave/return behavior.

`test_resolution_priority.py` runs six atomic resolver vectors twice against
CRC `abe96612`. It freezes removal before revival and the terminal gate;
intercept, cover, reflection, replacement, and primary-effect log order;
counter before periodic effects; death suppression of ordinary counters;
final actions; and party-defeat precedence when the final enemy and party fall
in one committed resolution. The profile contract test separately rejects any
reordering of the public twelve-stage resolution list.

`test_enemy_ai.py` runs the enemy readiness and script soak twice against CRC
`abaa5620`. It compares party/enemy integer clock rates across every time
status and battle speed, covers every weighted branch in all five patterns,
and exercises conditions, phases, counters, pincer/side/multipart
coordination, scripted events, transformation, and spawned adds. It also
completes four validated actions for every one of the 100 catalog enemies
without an illegal action or stuck gauge.

`test_battle_rewards.py` runs the reward and defeat matrix twice against CRC
`e5545aa9`. It freezes configured XP, gil, item, magic-learning, and authored
event results; full active and half reserve growth; knocked-out, guest, and
transformed-member eligibility; defeated-enemy-only credit; capped item
stacks; reward suppression; and checkpoint recovery without a victory grant.

`test_battle_explanations.py` runs the causal usability audit twice against
CRC `ad0eaf4e`. It samples invalid targets, row scaling, element weakness,
absorb healing, reflection, condition resistance and miss, observed counters,
learning, and reward summaries through the same formatter used on screen. It
also proves that percentage flags no longer alter the reported element
outcome and that legacy version-11 battle logs still validate, round-trip, and
render without changing the save envelope.

`test_cadence.py` runs the fixed-step cadence matrix twice against CRC
`41376810`. Eight recorded actions remain identical through 400 combinations
of four render/animation sampling rates, five pause schedules, five message
speeds, and four presentation modes. Manual pause, focus loss, and settings
also freeze the complete serialized simulation state for sixteen host updates
without discarding the active command context. The same test module runs the
five-profile battle-speed matrix twice against CRC `d0c86d0d`: readiness
pressure must increase strictly, Relaxed/manual/Wait controls must slow or stop
it, and identical legal attacks plus XP, gil, item, active, reserve, and
spell-learning rewards must survive every profile unchanged.

`test_battle_settings.py` runs the five-entry settings matrix twice against
CRC `8d210e7c`. Controller input opens, navigates, adjusts, and closes the
panel in the field and during battle; combat remains hard-paused while the
panel is open. The matrix freezes Wait/Active mode, pause-on-ready,
per-roster command memory, target/ability/signature-input cursor memory,
optional double-confirm commitment, version-12 persistence, and the explicit
policy that auto battle is not offered.

`test_settings.py` runs the ten-entry game-settings matrix twice against CRC
`3bba86f7`. The report binds controller navigation, version-12 packed
persistence, four presentation choices (including paginated Large Text),
three flash and encounter choices, four viewport scales, text and
shape-plus-text cues, five battle and message speeds, hard-pause timing
assists, and independent five-level music, effects, and ambience targets. It
also proves that zero-valued legacy settings retain standard presentation,
automatic scaling, text cues, and full volume.

The Phase 3 matrices exercise recruit, reserve, unavailable, injured,
separated, active, guest, and departed transitions; required-member,
ordinary, invalid-candidate, row, and three-party formation controllers;
active/reserve/catch-up growth; all ten command behavior modules; observed
hostile-art learning; exactly-once creature control and delayed returns; an AI
guest; and a transformed command sequence saved between inputs.

The Phase 4 build matrix covers all six loadout slots, quantity-safe
equip/remove/optimize transitions, fixed-order stat and affinity stacking,
two-hand/dual-wield conflicts, command-replacing and command-adding relic
order, reduced MP costs, encounter modifiers, spell-source removal and
permanence, summon eligibility/invocation/learning/level growth, and exact
version-12 continuation. Physical, magical, support, speed, condition, and
hybrid builds each execute deterministic battle actions across roster and
save transitions.

`test_loadout_safety.py` runs the 96-byte management audit twice against CRC
`2ed167bd`. It covers optimize, remove all, exact comparison, complete-loadout
swap, authored/power/guard presets, and sorting through all twelve menu
focuses. Its 384 full-stack property cases preserve gear totals, ordinary
goods, protected records, stable roster identity, and personal progression;
separate fixtures prove atomic rejection, locked-guest departure release,
active/reserve/scenario-party switching, semantic input, and byte-identical
version-12 cursor persistence.

`test_party_information.py` runs the six-page presentation audit twice against
CRC `e2b44d99`. Its 96-byte report freezes source-explained stats and XP to next level,
elemental and condition affinities, every selected gear field, resolved
base/form/equipment signature kits, learned and in-progress spell details,
summon lesson rates and progress, level bonuses, semantic page navigation,
four ability orders, three exact filter semantics, visible-row focus, the
explicit empty state, compact source codes, complete wrapped ASCII
pseudolocale expansion,
legacy discovered/catalog defaults, and byte-identical version-12 browser
cursor persistence. The
catalog walk covers all 168 gear records, 32 spells, 18 summons, 29 signatures,
and ten command behaviors.

`test_magic_contract.py` runs the authored spell contract twice against CRC
`d659a0f4`. It freezes all 32 records, at least two records in each of twelve
retained categories, all 16 fields, MP cost, power, element,
targeting, accuracy hit and miss, condition application and removal,
reflection, group effects, five representative field actions, all 32 unique
animation indices, authored audio selection, highest-useful-value automatic
selection, one-tick instant versus four-tick ordinary execution, zero-tail
compatibility with earlier version-12 saves, and appended learning progress
through bit 31.

`test_event_state_contract.py` runs the authored event-state matrix twice
against CRC `a52be7a6`. It freezes all eight condition families, six inspection
kinds, all 31 event operations, stable boss-completion binding, four local
variables, and exact version-12 continuation of inventory, party ownership,
roster lifecycle, boss, world, objective, and event-local state.

`test_world_transform.py` runs the major transformation matrix twice against
CRC `044046b6`. It visits and walks all 291 world/zone variants, freezes
distinct topology, settlement, encounter, service, visual, and music
signatures, replays both authored transformations, retains eight meaningful
campaign domains, and checks current and version-10 transformed saves plus the
safe legacy-world default for version 9. It also binds encounter-region
backdrops and all eight authored music scenes to the runtime.

`test_audio_state.py` runs the 64-byte semantic audio trace twice against CRC
`4df74201`. It covers field, town, dungeon, vehicle, battle, boss, victory,
event, transformation, and UI states; all eight looping scenes; crossfades and
music/effects/ambience ducking; both timed transients; and save-version-12
restoration through the same state-derived routing used by the live runtime.

`test_interiors.py` walks the complete physical minor-interior catalog twice
against CRC `74d6176b`. Its 96-byte report covers all 80 maps and 240 world
variants, all 160 paired cross-zone routes, the exact 30 shop, 11 service,
six treasure, and 33 story role distribution, representative role execution,
treasure idempotence, and byte-identical version-12 continuation. The campaign
compiler and scale validator separately reject missing route pairs, duplicate
zone bindings, duplicate layouts, mismatched roles, and unreachable anchors.

`test_dungeon_kit.py` runs the Rootglass Relay audit twice against CRC
`80af7015`. Its 64-byte report covers all eight authored interaction kinds,
exactly-once treasure and secret rewards, hidden prompt policy, door collision,
switch and puzzle prerequisites, nonlethal hazards, locked and active one-way
travel, the waystone checkpoint, resumable scripted boss, reusable recovery
shortcut, and version-12 persistence. The compiler and world-graph suites
separately freeze template role coverage, binding integrity, interaction
reachability, and destination safety.

`test_town_services.py` runs the Lumen town/service audit twice against CRC
`ef67b625`. Its 144-byte report binds all five authored roles, all 30
world-specific inventories, their 30 physical interior counters, the complete
ten-hub/three-world coverage matrix, and all 239 uniquely partitioned
listings. It rejects the
formation desk before its semantic flag, freezes BUY/SELL rounding in two
regions, and checks affordability, stack capacity, protected-record
exclusion, ordinary-item sales, unequipped-gear sales, equipped-gear
protection, exact equipment previews, paid recovery, information, waystone
recovery, and byte-identical version-12 shop-mode and cursor persistence.

`test_encounter_kits.py` runs the Glassfin Shoals audit twice against CRC
`86c65d79`. Its 128-byte report freezes all five encounter roles and formation
families, exact region and event bindings, clue gating, optional-path
independence, full/skip reward convergence, resumable boss continuation,
checkpoint recovery, and all 100 explicit packaged enemy-atlas mappings.

`test_boss_catalog.py` runs the complete set-piece audit twice against CRC
`28e8147a`. Its 128-byte report freezes 24 unique bosses, 23 multipart designs,
all seven appended encounter definitions, their transformation and
final-action pairings, distinct formations, authored introductions, exactly
one resumable story binding apiece, runtime setup and victory, and
byte-identical version-12 continuation through the final encounter.

`test_character_stories.py` runs the permanent-roster story audit twice
against CRC `2d16c908`. Its 64-byte report covers all twelve member, event,
completion, and secondary-art bindings; exact-position discoverability;
prerequisite rejection; pre-completion art rejection; both response branches;
full/skip convergence; completed-scene idempotence; post-completion battle
execution; optional-path independence; and byte-identical version-12 choice
and art continuation.

`test_optional_world.py` runs the integrated optional-world audit twice
against CRC `3d9ac400`. Its 128-byte report composes the Field Guide, special
sequence, interior, dungeon, encounter, and character-story audits, then
plays the shared Ilex/Oru clue and both full/skip recruitments, seven civic
paths and their federation consequence, and ten secret discoveries. It
freezes the complete 40-flag optional state inventory, rejects any uncataloged
event or interaction dependency, proves all critical Field Guide leads remain
independent, and round-trips recruitment, civic, and secret state through
version-12 saves.

`test_air_travel.py` runs the Starling Kite audit twice against CRC
`c4ea9074`. Its 64-byte report covers the four authored destinations, locked
optional-route rejection, safe marked arrivals, unsafe local-landing
rejection, free-flight cancellation, parked-craft and active-party settlement,
and byte-identical version-12 persistence. The campaign compiler and
world-graph suites separately prove marker, terrain, adjacency, prerequisite,
and optional-event reachability contracts.

`test_equipment_eligibility.py` runs the explicit compatibility matrix twice
against CRC `995dac31`. It covers member and slot masks, a locked alternate
form, one-hand, two-hand/offhand clearing, dual-wield activation, ranged and
unarmed styles, invalid candidates, and exact agreement between the visible
next-choice stat preview and the gear committed on confirmation.

`test_protected_goods.py` runs the protected lifecycle twice against CRC
`74e4f6ed`. It fills every ordinary item stack before granting the three
principle keys and ten covenant leaves, proves duplicate grants are
idempotent, rejects every sell and drop attempt without changing flags or
currency, navigates the separate ledger through semantic input, and
round-trips its ownership and cursor through the version-12 save codec.

`test_row_rules.py` runs a consolidated battle-row matrix twice against CRC
`915b6adc`. It freezes outgoing melee scaling, full-strength ranged attacks,
row-independent magic, incoming physical protection, front/back target
eligibility, front-row cover eligibility, back-attack pressure, and both
formation-screen and in-battle row changes.

The Phase 5 fixture executes all 31 event operations, saves during a timed
camera move, scripted cinematic, party-selection service, and scripted battle,
compares full and skipped postconditions, switches and reunites all three parties, transforms
the world twice, exercises every service role, and boards, traverses, and lands
all four vehicles. `test_world_graph.py` independently proves all 291
world/zone variants, 250 events, 168 map interactions, four authored air
destinations, one air-accessible optional event, 32 encounter regions, every
recovery route, all three ending eligibility paths, and postgame reachability
from authored data; its negative cases reject a stranded traversal role,
missing finale, unsafe transformation checkpoint, unreachable one-way
destination, missing air marker, unsafe air landing, disconnected optional
air event, or divergent ending postcondition.

`test_telemetry.py` runs the fixed-seed local-session fixture twice and
requires byte-identical canonical JSON. It checks catalog array dimensions,
representative timing, command, build, learning, economy, progression, and
outcome counters, the enforced CRC, the explicit opt-in scope, and the absence
of network, wall-clock timestamps, free-text, path, and identity data. The
in-process fixture also proves that telemetry resets across a save/load
session boundary.

`test_special_sequences.py` replays five special-sequence families twice
against CRC `80a0543f`. The in-process fixture rejects an underfunded Open
Ledger stake, proves skip settles the exact net prize once, keeps three
spectators off the solo timeline, resumes protected-target and timed-survival
objectives through saves, switches and restores an authored scenario party,
and covers both scripted victory and checkpoint defeat. It also prevents
repeat prizes, exercises protected-target failure, and completes endurance on
exactly its sixth pulse.

`test_input.py` runs the semantic device matrix and the same field, system,
six-page party-information, formation, shop BUY/SELL, air-route, and ATB
action walk on
keyboard and controller. It enforces deterministic repeat, disconnect release,
runtime remapping, locked-route focus retention, free-flight cancellation,
last-device prompt switching, and ten paired prompt-render goldens, including
the dedicated ability browser, battle-settings panel, and Field Guide. It also validates the packaged controls file and
rejects malformed mappings or mappings that remove essential navigation.

`test_campaign_routes.py` runs five Phase 6 route fixtures twice against CRC
`835da8b9`. They traverse the authored Wyrm aftermath, Lantern Cut,
Open Margin, Census, missing-name, Quoin, Census Seal, Overprint, three
order-independent scenarios, Pale Orchard reunion, settlement covenants, Last
Atlas mechanisms, confrontation, and postgame as minimum-active-party,
ordinary-formation, alternate-party/choice, completionist, and
major-world-state profiles. They cover 10-, 11-, and 12-member rosters,
optional absences, injuries, temporary unavailability, and three-member split
parties. Five distinct formations each retain physical, magical, recovery, and
support capabilities, round-trip a version-12 prebattle save, and defeat the
authored final encounter through ordinary deterministic ATB actions without
overriding enemy health. The 256-byte trace also binds action histories, five
campaign saves per profile, all eleven cinematics, all three persistent worlds
and endings, convergent durable story state, and exactly one eligible ending.
The same module runs the Field Guide audit twice against CRC `16269890`.
It freezes four controller-accessible pages, all 45 authored lead bindings,
early and late non-linear branches, six-covenant progress, completed-route
history, hidden unseen bestiary records, scan-gated details, discovered
tutorials, transient save behavior, and a no-stale-critical-lead postgame.

`test_localization.py` validates exact coverage for 2,009 stable runtime
strings across dialogue, battle, equipment, and ability domains. Its negative
cases reject missing or unknown IDs, source drift, unsupported glyphs,
placeholder mismatch, insufficient plural coverage, and pseudolocale overflow.
The runtime audit freezes catalog lookup, formatting, complete wrapping, and
buffer-boundary behavior at CRC `b0754a33`; a separate four-frame raster audit
renders each domain's longest expanded value at CRC `90b77d7e`.

`test_performance.py` runs the release-blocking maximum-load audit. It covers
all seven battle actors, the 64-effect resolution and 16-entry battle-log
limits, four event actors, a Manyroad overworld, all eleven cinematics, and a
256x224 low-resource route. One fixed-step second is rendered at 15, 30, 60,
and 120 Hz for 225 scheduled frames; every render preserves a byte-identical
version-12 payload and every rate reaches the same final state. Fourteen scene
goldens and the frame/state digests feed a deterministic 128-byte report,
while decoded graphics, initialization, single-frame, and whole-audit
ceilings remain release blocking. Render goldens are not refreshed before
human visual approval, and no such approval has happened.

The Section 19 golden ledger in `content/render-goldens.json` is validated by
`tools/validate_render_goldens.py`. All twelve rows are `candidate`: none is
approved and none carries a frozen checksum, because spec 7.4 and the
`freeze_golden_before_human_approval: false` entry under
`presentation.evidence_policy` in `content/rules.json` forbid freezing a
render golden before visual approval. Candidate captures come from
`./kilix-fantasy --proving-slice-capture <dir>`, which writes 62 deterministic
P6 stills over the twelve scenes (exact-1x 256x224, integer-4x, grayscale,
high-contrast, large-text, plus reduced-flash and text-revealed variants)
next to a `candidates.json` index. Every `observed_crc32` in that index is
informational and stays in the generated directory; copying one into the
ledger would freeze an unreviewed frame and is prohibited.

`test_production.py` runs the fresh-install and abrupt-process audit against a
new temporary user-data root. It freezes XDG and HOME resolution, 0700/0600
permissions, relative/symlink rejection, bounded privacy-safe log rotation,
durable crash-state recovery, and current-autosave healing at CRC `b54abe1e`.
It also runs the one-logical-hour campaign/battle worker at CRC `f1ddf7f5`
and verifies that the wall-clock runner writes an atomic, checksum-bound
partial report without claiming full qualification. The extracted-package
suite repeats the production and soak modes after making the install tree
read-only.

The graphics test decodes all eight runtime PNG atlases and sixty native PNG
backdrops, checks semantic edge cells and all 100 enemy mappings, validates
the eleven-scene native cinematic program, and renders world,
equipment, formation, dialogue, shop, battle, cinematic, high-contrast
cinematic, Chronicle, Protected Ledger, timed authored-event,
scripted-cinematic, and
transformed-world states. It verifies both world and backdrop missing-asset
fallbacks and
enforces one 28-scene aggregate CRC, including named-NPC field/dialogue
coverage, the Field Guide, save-preview browser and all six
party-information pages,
active Fire and Blizzard animations, and the Starling Kite route panel.
Standalone render goldens cover the high-contrast multipart boss, the Phase 4
loadout compatibility preview, the populated ordinary inventory, and the Crown
Unbound presentation. A separate native-cinematic golden captures every scene
at opening, midpoint, closing, and reduced-motion frames.

`test_profiles.py` verifies the exact 158-requirement functional/presentation
inventory, honest completion claims, safe evidence, Active/Wait and
battle-settings semantics,
weighted AI features, special-sequence, reward, and battle-explanation
contracts, the comprehensive game-settings matrix, the party-information and
loadout-management audits, the maximum-load performance schedule and budgets,
the fresh-install/log/crash contract and soak duration,
stable
namespaces, campaign index bindings, and save/runtime constant agreement.
`test_campaign_compiler.py`, `test_world_graph.py`,
`test_cinematic_compiler.py`, and `test_content_scale.py` cover schema
rejection, semantic trigger parity, localized text completeness, derivative
integrity, exact production targets, anti-inflation bindings, the one-byte
event-continuation boundary, and atomic deterministic generation. The release gate also rejects
checksum tampering and traversal entries, builds the archive twice
byte-for-byte, compiles a discriminating executable in two differently named
build roots and requires identical stripped release archives, rejects leaked
build-root metadata, and runs its version, simulation, campaign, audio,
graphics-decoder, and all render-golden checks from an extracted package
root, including the semantic input/device matrix, packaged remap validation,
and telemetry privacy fixture.
