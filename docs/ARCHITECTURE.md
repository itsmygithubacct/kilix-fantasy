# Architecture and maintenance

The C runtime consumes compiled, validated campaign data. Python tools author,
compile and validate that data; Python is not part of the gameplay loop.

## Source ownership

| Module | Responsibility |
| --- | --- |
| `src/main.c` | Terminal lifetime, fixed-step loop, command dispatch and integration audits |
| `src/game.c` | Campaign and combat state transitions, event VM, inventory, save codec and internal gameplay audits |
| `src/story_state.c` | Story-flag word layout, reads, transactional writes and mask predicates |
| `src/field_guide.c` | Leads, history, bestiary privacy, tutorial discovery and guide navigation |
| `src/save_system.c` | Open save-store handles, manual slots, previews, autosave rotation and recovery |
| `src/input.c` | Semantic keyboard/controller actions, mappings, repeat and focus handling |
| `src/render.c` | Field, battle, menu and cinematic composition |
| `src/crossings.c` | Paint channel edges and banks from campaign collision cells |
| `src/graphics.c` | Asset ownership, atlas validation and bounded painted-scene streaming |
| `src/cinematics.c` | Compiled cinematic catalog lookup |
| `src/audio.c` | Semantic audio state, scene transitions and mixer routing |
| `src/localization.c` | Catalog lookup, formatting and wrapping |
| `src/performance.c`, `src/production.c` | Workload audits and user-data/log lifecycle |

`game.h` declares the shared state and public gameplay operations.
`game_internal.h` is a narrow implementation interface for messages and story
flags, rather than an invitation to expose every static combat helper.
`save_system.h` owns the storage handle type and lifecycle. Close an initialized
save system before reusing it. Autosave snapshots normalize transient overlays
on a copy; they must not mutate the live game.

The core is still large: combat, events, inventory and codec internals share
private helpers, and many behavioral audits deliberately exercise those
helpers in the same translation unit. Further extraction should follow a real
state/API boundary. Moving text into an included file would not remove that
coupling. Do not expose private state broadly merely to shorten `game.c`.

## Content and builds

Campaign, field-map, localization and cinematic inputs live under `content/`
and `assets/graphics/cinematics/`. Compilers write headers under `build/`;
edit the authored inputs, not those headers. The Makefile declares generated
inputs before consumers can compile, and compiler-generated `.d` files track
ordinary header dependencies, including the internal module headers.

Named service actors come from an event's optional `field_speaker` binding.
The compiler validates the identity, world scope and exact map anchor. Field
rendering and movement share `game_field_npc_present`, so a visible shopkeeper
occupies the same cell that collision blocks. Sprite selection gives an exact
service binding priority over nearby dialogue. Keep these identities in
campaign data rather than adding zone-specific branches to the renderer.
Interior zone kinds suppress automatic outdoor weather. Explicit weather
cells in an authored field map can still supply indoor ambient effects.

The shared libraries are pinned through `third_party/kilix-game-sdk` and
`third_party/kilix-content`. Compatibility symlinks select SDK components.
Keep submodule pins and library changes separate from a gameplay refactor.

## Verification by change

- For gameplay, guide, story or storage changes, run `make test`. Its runtime
  fixtures check canonical save bytes, campaign-route convergence, discovery
  rules and recovery as well as reports from the internal audits.
- For module extraction, also run `make test-clang` and `make sanitize`.
  Preserve existing gameplay and render checksums when behavior is unchanged.
- For art or staging changes, run the graphics and renderer tests and inspect
  the affected review captures. Technical checks do not supply visual approval.
- For documentation updates, use `make status` for current inventory. Avoid
  copying asset totals and runtime hashes into multiple prose documents.
- For a release, follow [RELEASE_CHECKLIST.md](RELEASE_CHECKLIST.md), including
  package, elapsed-time soak and physical-device evidence.

Clean-build targets remove the entire `build/` directory. Put durable review
evidence outside it. Use an isolated absolute user-data directory for storage
tests, and never use a player's live saves as test fixtures.
