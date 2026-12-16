# Tests and evidence

Run `make test` from the project root. It builds the runtime and renderer-layout
harness, runs headless integration audits, validates authored content and media,
runs the Python tests, and checks linkage to the shared SDK. These are automated
regression checks; they do not qualify real input/audio devices, elapsed-time
endurance, or artwork by themselves.

For a focused Python suite:

```sh
make
python3 -m unittest discover -s tests -p 'test_campaign_routes.py' -v
```

`make test-clang` repeats the suite with strict compiler warnings;
`make sanitize` repeats it under ASan/UBSan. Both clean the build first.
`make release-gate` also validates shared libraries and packaging, and therefore
stops at the graphics approval gate while required assets remain unapproved.
Save captures outside `build/` before running these clean-build targets.

## Coverage map

| Area | Tests and important invariants |
| --- | --- |
| Campaign | `test_campaign_routes.py`, `test_world_graph.py`, `test_world_transform.py`: five route profiles, three worlds/endings, persistent postgame convergence, safe recovery, optional-route independence and save continuation |
| Authoring | `test_campaign_compiler.py`, `test_compiler_negative.py`, `test_content_scale.py`: schema rejection, cross-record references, stable IDs, real content bindings and deterministic atomic generation |
| Dungeon/town/encounters | `test_dungeon_kit.py`, `test_town_services.py`, `test_encounter_kits.py`, `test_interiors.py`, `test_boss_catalog.py`: paired routes, collision, transaction rounding, equipment protection, role coverage and resumable battles |
| Optional content | `test_character_stories.py`, `test_optional_world.py`, `test_air_travel.py`: discovery, recruitment, full/skip convergence, optional paths, safe flight/landing and persistence |
| Battle execution | `test_action_lifecycle.py`, `test_resolution_priority.py`, `test_row_rules.py`, `test_cadence.py`: timeline interruption, revival, effect/reaction ordering, row rules and rendering-independent simulation |
| Battle policy | `test_enemy_ai.py`, `test_battle_settings.py`, `test_special_sequences.py`, `test_battle_rewards.py`, `test_battle_explanations.py`: weighted AI, Active/Wait behavior, protected/timed objectives, repeat rewards and truthful feedback |
| Party progression | `test_equipment_eligibility.py`, `test_loadout_safety.py`, `test_party_information.py`, `test_magic_contract.py`, `test_protected_goods.py`: compatibility, item conservation, rollback, learning sources, catalog views and protected inventory |
| Events and saves | `test_save_boundaries.py`, `test_event_boundaries.py`, `test_event_state_contract.py`: byte-identical continuation, all stable modes, event full/skip semantics, manual slots, autosave rotation, recovery and healing |
| Input/settings | `test_input.py`, `test_settings.py`: keyboard/controller semantic equivalence, repeat, remapping, disconnect release, navigation and persistent preferences |
| Text | `test_localization.py`: exact catalog coverage, variables/plurals, source drift rejection, unsupported glyph rejection and expanded-locale layout |
| Graphics | `test_native_graphics.py`, `test_native_cinematics.py`, `test_cinematic_compiler.py`, `test_render_goldens.py`, `test_presentation_capture.py`: atlas/source consistency, scene staging, floor bounds, focused capture coverage, review metadata and approval invalidation |
| Importers | `test_painted_cast_pipeline.py`, `test_painted_enemy_pipeline.py`: alpha, body scale, per-row pose gutters, movement preservation and deterministic packing |
| Runtime operation | `test_performance.py`, `test_production.py`, `test_telemetry.py`: resource ceilings, save-preserving renders, private user-data layout, crash recovery and bounded local diagnostics |
| Release policy | `test_release_clean.py`: exact declared-media coverage, hashes, source provenance, dependency/licence mappings and rejection of forbidden content |

## Runtime fixtures and source boundaries

Most gameplay fixtures are internal audits in `src/game.c`, exposed by named
command-line modes in `src/main.c`. Their Python wrappers require deterministic
reports and reject extra arguments. Expected hashes live in the runtime and
tests; this document deliberately does not duplicate them. The detailed
[gameplay inventory](../docs/GAMEPLAY.md) maps features to runtime audit names.

Field Guide runtime behavior is in `src/field_guide.c`; its integrated campaign
and discovery audit remains in the core. Shared flag operations live in
`src/story_state.c`. Storage handles, autosave snapshots and startup recovery
live in `src/save_system.c`; their end-to-end audits exercise the same module
used by interactive play. The profile validator reads the runtime modules
together rather than assuming every implementation is in `game.c`.

`fixtures/v1.hex` and `fixtures/v2.hex` are byte goldens for earlier save
payloads. `--fixture-test` migrates them through the production decoder.
The internal fixtures also construct and migrate subsequent versions and check
current save bytes, invalid actor identities, impossible battle state,
unrecognized versions, reserved bytes and state continuation. Never replace
the legacy goldens just because the current codec changes.

The release-clean suite compares two complete scans and requires exact media
and provenance coverage. The count of ordinary source/documentation files is
not a frozen compatibility requirement. Adding a module must not require
editing an unrelated file-count snapshot.

## Rendering and visual approval

The current runtime has nine resident PNG atlases and bounded streaming slots
for painted field and battle/story plates. The three retired actor/enemy banks
and sixty legacy backdrop reductions are validated but not decoded by the
runtime. `--graphics-test` covers actual decoded assets and scene bindings.
An isolated asset-root test runs that audit without legacy backdrop files.
Missing bindings and unreadable required paintings must fail startup or render;
failed captures must not publish a candidate manifest. A legacy manifest sync
must preserve painted bindings, approvals, retirement flags and source lineage.
`tests/render_layout.c` checks every encounter in every formation on both
canvases, including map edges, actor bounds, resting face separation for mixed
combat rows and render state purity.

The normal layout is 480×270; large text uses a distinct 384×216 layout.
`--presentation-render-test DIR` captures 37 states. The twelve proving scenes
produce 62 captures through `--proving-slice-capture DIR`; the wider campaign
capture includes field variants, stages, story pages, cast, NPCs and all enemy
poses. `make review` and `make review-campaign` build their browsing galleries.
`--cinematic-presentation-capture SCENE_ID DIR` captures all pages of one
cinematic in the same campaign format. Its tests check page coverage, variant
dimensions and invalid arguments; staging tests require all five Lantern Cut
cast members on every page.
`--battle-presentation-capture BACKDROP_ID DIR` captures one battle stage in
the same format. Tests cover core, regional and boss IDs, all display variants,
and rejection of unknown IDs or cinematic IDs before creating output.
`--cast-presentation-capture DIR` isolates the sixteen party-group views. Its
integration test requires every group, pose fixture and display variant, and
checks that captures remain unapproved candidates.
`--field-presentation-capture DIR` isolates every registered painted field and
its five display variants. Tests compare coverage with the registry and reject
an unreadable bound field instead of silently publishing an incomplete set.

The owner has authorized assistant visual review. `test_native_graphics.py`
checks checksum-bound per-asset approvals, their recorded reviewer kind,
repack invalidation, exact painted-master crops and the distinction between
visual and human approval. Release-scope tests verify runtime membership
and exclude retired and reference records; an empty scope cannot claim
approval.
An automatic validator is not an accepted reviewer. The completion-pass
[review record](../assets/graphics/reviews/2026-10-21.json) describes the actual
inspected images and decisions.

The separate scene ledger in `content/render-goldens.json` stays unfrozen until
each complete scene is visually approved. Asset approval alone does not freeze
its scenes. A render checksum identifies pixels and catches changes; it does
not establish that those pixels look good.

## Production and release limits

Performance checks cover all battle actors, effect/log capacities, cinematics,
several render rates, and a low-resource profile. Rendering must preserve the
canonical save payload; timing and memory ceilings remain enforced even though
wall-clock measurements are excluded from deterministic report hashes.

The production audit checks a private linked data home and rejects links at
the game directory, relative roots and non-sticky group-writable roots.
It starts with isolated user-data roots, checks permissions,
terminates an owned process, corrupts its autosave and verifies recovery. The
logical soak workload is not a literal elapsed-time soak. The 12-hour runner,
physical terminal/controller/audio checks, extracted-package checks and exact
artifact qualification remain in the
[release checklist](../docs/RELEASE_CHECKLIST.md).
