# Kilix Fantasy

Kilix Fantasy is an original, data-driven party RPG campaign foundation built
on the Kilix shared terminal-game stack. Version 0.8.0 contains a coherent
critical spine from the Verdant March through Lumen Village, Rootglass Hollow,
the Sky Archive, and the multipart Crowned Wyrm, then through the Open Margin
and Census of Rain into three Manyroad scenarios, ten settlement covenants,
the Last Atlas confrontation, three eligibility-based endings, a traversable
postgame, and twelve optional character stories spanning the permanent roster.
All primary content-scale targets and secondary scale goals are met.

The completion candidate adds painted spell sequences and enemy poses, readable
battle formations, bounded scene streaming, a painted Lumen shop, and the two
roads in Crown Unbound. `make review` builds an image gallery at
`build/review/index.html` with all twelve proving scenes and accessibility
variants. See [PRESENTATION.md](PRESENTATION.md) for the current art and review
status. The primary campaign is playable; final presentation and production
qualification remain open.

## Implemented campaign and RPG systems

- Seventeen authored overworld, town, dungeon, and major interior zones plus
  80 physical minor interiors produce 97 zones and 291 Crowned, Overprint,
  and Manyroad variants. Collision, gated exits, 32 encounter regions,
  treasures, hazards, doors, shortcuts, landing markers, puzzles, 41 services,
  waystones, dialogue, and scripted battles all come from campaign data.
  The minor interiors provide 30 shops, 11 service and recovery rooms, six
  treasure rooms, and 33 story rooms, each with a unique map, content anchor,
  and paired entrance and exit. Thirty regional shop inventories cover all ten
  hubs in every world variant and uniquely partition 239 authored listings.
- The Rootglass Relay is the first reusable dungeon template: eight authored
  interaction roles bind a treasure, unprompted secret, switch, gated door,
  nonlethal floor hazard, one-way relay, prerequisite puzzle, and reusable
  return shortcut to an encounter region, scripted boss, checkpoint, and
  recovery route. Step and action semantics, persistence, collision changes,
  safe relocation, and save/load continuation are data-driven.
  `--dungeon-kit-test` freezes the 64-byte runtime audit at CRC `80af7015`.
- Lumen Crowned is the first reusable town template. Its five ordered roles
  bind a shop, paid inn, information board, progression-gated formation desk,
  and free waystone to authored map events and service records. Shops expose
  BUY and SELL tabs, region-specific price percentages with fixed rounding,
  owned quantities, capacity and affordability checks, and an exact
  first-compatible-member equipment preview. Sales accept ordinary items and
  unequipped shop gear only; equipped gear and protected records never enter
  the listing. The regional network requires exactly one world-matched shop
  event per hub and variant plus one physical interior counter for every shop
  service, with no overlapping or unreachable inventory ranges.
  `--town-service-test` freezes the 144-byte transaction, network, progression,
  recovery, and save-v12 cursor audit at CRC `ef67b625`.
- Glassfin Shoals is the first reusable encounter template. Its five roles bind
  patrol, advantage, hazard, crossfire, and boss encounters to all five
  formation families, a prerequisite clue, an optional scripted boss, a
  checkpoint, and the surrounding encounter region. The route remains
  independent of required progression, while full play and skip converge on
  the same boss flag and Hush Bell reward. `--encounter-kit-test` freezes the
  resumable battle, version-12 continuation, role coverage, and all 100 explicit
  packaged enemy-atlas mappings at CRC `86c65d79`.
- The complete 24-encounter boss catalog includes seven three-enemy set pieces
  woven into Reedmaze, the Drowned Registry, Blackwake, Meridian, Rootward,
  Tideward, and Skyward. Each addition pairs transformation and final-action
  pressure with a distinct formation, a bounded story introduction, one
  resumable script binding, locked escape, and a defeat-all objective.
  `--boss-catalog-test` freezes all 24 unique signatures, 23 multipart designs,
  all seven new victories, their exact story bindings, and byte-identical
  version-12 continuation of the final set piece at CRC `28e8147a`.
- Every permanent hero has an optional Manyroad character story. Each of the
  twelve scenes is anchored near a visible story marker, opens after the Pale
  Orchard reunion and any relevant recruitment, offers two authored responses
  that converge on one durable completion state, and never gates critical
  progression. Completion unlocks a member-specific second signature art
  without changing the semantic story-flag envelope. Exact-position interaction
  priority keeps a scene selectable beside an older marker.
  `--character-story-test` freezes discoverability, prerequisite rejection,
  both choices, skip equivalence, replay idempotence, all twelve art
  lock/unlock and battle paths, and version-12 choice and art continuation at
  CRC `2d16c908`.
- Persistent quests and world flags unlock routes, spells, equipment,
  formation commands, boss encounters, four common vehicles, and two major
  world transformations. The Reed Skiff, Lantern Barge, Rootstrider, and
  Starling Kite have data-defined terrain masks, speed, encounter policy,
  world availability, boarding, parking, and landing behavior. While aboard
  the Starling Kite, the air-route panel offers local landing plus four
  authored destinations; story prerequisites keep routes visibly locked, each
  arrival separates a safe party tile from the marked craft approach, and Gale
  Vigil provides an optional-content landing. `--air-travel-test` freezes
  route rejection, free flight, safe landing, cancellation, and settled
  version-12 persistence in a deterministic 64-byte replay at CRC `c4ea9074`.
- Every world/zone variant selects its authored topology, settlement name,
  encounter region, service set, backdrop, and one of eight original
  procedural music loops. `--world-transform-test` walks all 291 variants,
  replays both major transformations, and freezes eight retained state domains
  at CRC `044046b6`; current and version-10 saves retain the transformed world,
  while version 9 defaults its absent world field safely and preserves the
  compatible prior state.
- Runtime audio follows ten semantic states across fields, towns, dungeons,
  vehicles, ordinary and boss battles, victory, events, world transformations,
  and UI overlays. All eight music scenes loop and crossfade; music, effects,
  and ambience duck independently while transient states retain the correct
  underlying scene. `--audio-state-test` freezes routing, fades, and
  version-12-derived restoration at CRC `4df74201`.
- A resumable event VM executes 31 bounded operations for dialogue, choices,
  map actors, party/roster changes, camera, waits, audio/effects, flags,
  variables, goods, money, atomic wagers, battles, transitions, vehicles, services, world
  changes, party control, checkpoints, objectives, cinematics, temporary
  forms, semantic eligibility branches, and state inspection. Scripts can
  inspect inventory, party ownership, roster lifecycle, stable boss
  completion, world variant, and objective progress into four local variables;
  story flags and local values provide the two direct branch families.
  `--event-state-test` freezes all eight condition families, six inspection
  kinds, 31 operations, and exact version-12 continuation at CRC `a52be7a6`.
  Programs are limited to 32 steps
  with forward-only branches; atomic skip programs converge on the same
  durable postcondition without applying rewards twice.
- Rootward, Tideward, and Skyward can be completed in different orders with
  independent three- or four-member parties. Their consent, witness, and revision
  outcomes reunite at the Pale Orchard, where six covenants open the Last
  Atlas and all ten enable Quoin's surrender. The Common Road, Open Margin,
  and Living Atlas endings are selected from durable route history, and each
  returns every available member to an explorable Manyroad while preserving
  injuries and temporary unavailability. Ilex and Oru are clue-discovered
  optional recruits rather than critical-path grants.
  `--campaign-route-test` replays minimum-roster, ordinary, completionist,
  alternate-party, and major-world-state profiles through authored events,
  battles, and all eleven cinematics. Five distinct role-complete parties
  defeat the authored final encounter through normal ATB runtime actions
  after a byte-stable prebattle save; no enemy-health override is used. Its
  256-byte report freezes 10-, 11-, and 12-member rosters, unrecruited,
  unavailable, and injured states, three- and four-member split parties, all
  three worlds and endings, 25 version-12 save continuations, distinct
  scenario and Last Atlas orders, action traces, and durable postgame
  convergence at CRC `835da8b9`.
- Three optional Manyroad rule sequences compose the event and objective
  systems without special-case combat: the Open Ledger atomically stakes a
  witnessed purse before a rewardless duel, Seedvault Guard requires threats
  to be removed without striking its protected Constellation Loom, and Gale
  Vigil ends on exactly the sixth resolved pulse. All three are repeatable;
  only the first wager pays a prize, while later exhibitions and the other
  challenges suppress ordinary battle rewards. The five-family special
  sequence contract additionally covers authored multi-party switching and
  scripted victory/defeat. The deterministic `--special-sequence-test`
  freezes solo-duel, protected-target, timed-survival, multi-party-switch,
  and scripted-outcome save/resume behavior at CRC `80a0543f`, alongside
  replay, refusal, insufficient-funds, skip, and failure paths.
- A stable fifteen-record roster contains twelve permanent heroes, two
  combat guests, and one noncombatant witness. Recruitment, active/reserve,
  guest, unavailable, separated, injured, and departed states preserve each
  identity's level, HP/MP, equipment, magic, observed actions, and party
  ownership. The formation ledger changes the four active positions and rows
  while enforcing required-character and scenario locks; three scenario
  parties can split, save, switch, and reunite without duplicating members.
- Every permanent hero has authored stat growth, equipment and magic
  eligibility, and an original signature kit. Seventeen data-defined
  signatures cover steal/borrow, reusable tools, charge/release, input
  sequences, observed hostile arts, stance/terrain changes, repeat,
  creature control, delayed aerial returns, and direct guard/scan effects.
  Temporary guests can replace equipment, commands, control policy, and
  growth, while Stormwritten Mira temporarily replaces her stats, sprite,
  command kit, and equipment policy.
- One hundred sixty-eight pieces of equipment comprise 48 weapons, 16
  off-hand defenses, 24 head pieces, 32 body pieces, and 48 relics across two
  independent relic slots. Every record is eligible for at least four
  combatants. Quantity-aware ownership, member eligibility,
  transactional optimize/remove-all/preset/swap operations, three deterministic
  sort orders, and fixed slot-order stacking cover physical
  and magic offense, defense, speed, hit/evasion, HP/MP, elemental behavior,
  condition immunity, automatic statuses, ranged and two-handed weapons,
  dual wield, cover/counter, reduced MP costs, encounter control, and
  command addition or replacement. Relic conflicts resolve deterministically
  in loadout order and never duplicate or discard inventory through active,
  reserve, scenario-party, departure, and save transitions. The selected
  loadout slot previews its exact next
  compatible owned option, weapon style, and attack/defense/magic/speed
  deltas before confirmation; cycling also exposes an explicit unarmed/empty
  choice. `--equipment-eligibility-test` freezes member, slot, form, one-hand,
  two-hand, dual-wield, ranged, unarmed, and preview/commit behavior at CRC
  `995dac31`. The management strip exposes optimize, remove all, authored or
  scored presets, compatible complete-loadout swaps, and catalog/power/guard
  sorting. `--loadout-safety-test` runs 384 full-stack conservation cases plus
  rollback, departure, formation, multi-party, semantic-input, and version-12
  persistence checks at CRC `2ed167bd`.
- The Consent, Witness, and Revision keys and ten optional settlement
  covenant leaves live in protected semantic catalogs outside ordinary stacks,
  which are capped at 99. Acquisition is idempotent, consumes no inventory capacity,
  persists through the existing story-flag save envelope, and rejects both
  sell and drop attempts. The system menu opens a dedicated Protected Ledger
  with separate key-good and covenant tabs. `--protected-goods-test` freezes
  the full-capacity, duplicate-grant, disposition, navigation, and save/load
  lifecycle at CRC `74e4f6ed`.
- The system menu also opens a four-page Field Guide. Leads shows every
  currently ready critical and optional route without imposing an order,
  History keeps completed authored routes, Bestiary hides unseen identities
  and withholds statistics and affinities until Scan, and Tutorials appear
  only after their mechanics are discovered. D-pad navigation covers pages
  and entries, and the overlay never enters the save payload.
  `--field-guide-test` freezes all 45 leads, 32 critical routes, 13 optional
  routes, 12 tutorials, three independent civic roads, three independent
  Atlas mechanisms, staged covenant progress, bestiary privacy, postgame
  closure, and transient controller navigation at CRC `16269890`.
- Eighty authored goods cover recovery, attack, condition cures, support,
  escape, spell teaching, scripted records, and key records. The catalog
  contains 66 consumables, nine reusable tools, and five durable keys; all 71
  commercial goods appear exactly once across the regional shop network, and
  every reward-only good is granted by both full and skipped event paths.
  Field and battle use share the authored target/effect contract, including
  group healing, revival, resource restoration, status changes, elemental
  attacks, escape, and eligibility-checked spell primers. The system menu
  opens a dedicated item inventory with owned counts and descriptions, while
  selected and queued battle items survive version-12 save, load, record, and
  replay.
- Thirty-two spells cover elemental and non-elemental damage, recovery,
  revival, condition removal, buffs and debuffs, drain, percentage damage,
  scan, travel, and resource effects, with at least two original records in
  each of the twelve retained categories. Every record authors MP cost, power,
  element, target and effect modes, accuracy, condition behavior,
  reflectability, field use, animation, audio cue, and automatic-use value.
  Field-safe spells can heal, revive, remove conditions, restore MP, or return
  the party to a safe route; automatic casting selects the highest-valued
  useful spell in stable catalog order. The compiler rejection corpus covers
  every spell field, while `--magic-contract-test` freezes field casting,
  authored cues, reflection, accuracy, group targeting, instant timing, and
  automatic selection, all 32 unique animation indices, and zero-tail plus
  extended version-12 learning persistence at CRC `d659a0f4`. The runtime tracks innate,
  equipment, command, permanently learned, summon-learned, and current lesson
  sources independently. Eighteen summon/mentor entities grant per-character
  spell lessons and learning rates, additive level-up growth, and a
  once-per-actor battle invocation. The party panel has six pages for editable
  loadout, source-explained stats and XP to next level, total affinities plus
  every selected equipment effect, resolved signature-command details,
  learned and in-progress magic, and equipped-summon lessons and level
  bonuses. The Magic page presents four scrolling abilities, complete cost,
  target, effect, progress, source, timing, animation, and audio details, an
  explicit empty-filter state, discovered/learned/learnable filters, and
  catalog/name/MP-cost/progress ordering. Up/down chooses an ability,
  Enter/A changes the filter, `R`/X changes the order, and `E`/Y casts a
  field-safe selection. `G`/L3 changes pages without disturbing the current
  ally or browser state. The append-compatible page cursor shares the retained
  menu-spell field with equipment order, ability order, and filter; older
  spell-only and page cursors decode as discovered/catalog while retaining
  their strategy, page, and spell.
  `--party-information-test` audits all 168 gear records, 32 spells, 18
  summons, 29 signature commands, four orders, three filters, complete
  wrapped pseudolocale layout, and version-12 cursor continuation in a
  deterministic 96-byte report at CRC `e2b44d99`.
- Runtime localization separates 2,009 stable authored strings into dialogue
  (1,223), battle (260), equipment (336), and ability (190) domains, alongside
  the 103 localized cinematic strings. The campaign compiler overlays the
  validated `en-US` catalog before generating runtime data. Exact ID coverage,
  printable-ASCII glyph support, named variables, singular/plural forms, and
  complete vowel-expanded pseudolocale wrapping are build contracts. Dialogue,
  battle, equipment, and ability layouts respectively reserve 38x5, 47x3,
  38x3, and 47x3 characters and reject overflow instead of silently clipping.
  `--localization-test` freezes the 96-byte catalog and formatter report at
  CRC `b0754a33`; `--localization-render-test` draws the longest expanded
  string in every domain through the raster text path and freezes the combined
  four-frame result at CRC `90b77d7e`.
- Stable-ID four-member battles use a shared resolver for self, ally, enemy,
  side, row, everyone, random, fallen-ally, and objective targets, including
  deterministic retargeting and split power. Encounter data selects normal,
  preemptive, back, pincer, or side formations with distinct rows, gauges,
  damage pressure, target order, and escape effort. Front/back rows scale
  outgoing melee and incoming physical damage without changing magic; ranged
  weapons retain full attack power from either row. Only eligible front-row
  protectors cover vulnerable allies, and both formation and battle commands
  can change rows. `--row-rules-test` freezes the complete formula, targeting,
  protection, and transition matrix at CRC `915b6adc`.
- The bounded effect pipeline supports fourteen effect kinds, non-elemental
  damage plus eight elements, weak/resist/immune/absorb outcomes,
  multi-element resolution, status immunity and ticking, equipment affinity,
  transformation, spawned adds, and explicit intercept/cover/reflect/
  replacement/counter/final-action priority. Data-bound defeat-all, survival,
  protected-target, and scripted objectives share one battle-end path.
  `--resolution-priority-test` drives six atomic interaction vectors through
  removal/revival, redirection, replacement, counter, final-action, periodic,
  and terminal gates at CRC `abe96612`; committed revival can avert defeat,
  while party defeat outranks a simultaneous objective victory.
  Scan records discoveries in a persistent bestiary, and the on-screen
  forecast plus circular battle log give causal target, row, element,
  absorb, condition, reflect, counter, transformation, and objective
  outcomes. Rejected targets name the missing eligibility before commitment;
  elemental affinity becomes exact after Scan, visible Reflect is forecast,
  and unobserved reactions stay hidden. Newly written log entries use
  disjoint effect and outcome bits while active version-11 saves retain a
  readable legacy path. `--battle-explanation-test` audits all nine
  explanation categories twice at CRC `ad0eaf4e`.
- Victory credits only enemies actually defeated before the objective ends.
  Encounter data can grant capped item stacks in addition to XP, gil, and
  magic-learning points; reward-suppressed exhibitions leave all battle
  rewards untouched so their event scripts can settle an authored result.
  Participating survivors receive full growth, reserves receive half,
  knocked-out participants receive no growth and revive at one HP, guests
  retain no persistent growth, and temporary forms write growth to their
  underlying roster identity without ending the form. Defeat recalls the
  party to its checkpoint and deducts twelve gil without awarding battle
  rewards. The post-battle summary names the defeated-enemy pool, item result,
  active/reserve/KO-guest rates, learning points, and first newly learned
  spell. `--battle-reward-test` freezes all five reward domains and all five
  eligibility cases at CRC `e5545aa9`.
- Patterned enemy AI, defend/item consequences, repeated team escape, and
  multi-part bosses with phase changes and area attacks run on a deterministic
  60 Hz ATB clock. Party and enemy gauges, a selectable ready queue,
  snapshotted preparation/execution/recovery actions, Active/Wait timing, five
  battle speeds, focus/manual pauses, and record/replay verification remain
  independent of rendering. Committed actions preflight invalid targets,
  retarget by stable actor ID, consume cost when their target side disappears,
  and settle pre-resolution actor removal as a saveable cancellation.
  `--action-lifecycle-test` freezes exact phase durations, death interruption,
  empty-side fizzle, reflection, replacement, and delayed leave/return at CRC
  `4a3f1cea`. The same integer readiness clock drives five enemy script
  patterns with three weighted action branches and ordered reactions that can
  inspect time, HP, battle events, elemental weakness hits, current
  conditions, and the prior party action. Pincer and side formations
  coordinate target lanes, while multipart bosses coordinate parts across
  phase, transformation, add, counter, and scripted-event behavior.
  `--enemy-ai-test` reaches all nine feature families, all weighted branches,
  and four bounded actions for every one of the 100 catalog enemies at CRC
  `abaa5620`. `--cadence-test` replays
  eight recorded actions through 400 render/pause/message/presentation
  combinations at CRC `41376810`; manual pause, focus loss, and settings
  freeze global and battle clocks, form and visual timers, and telemetry while
  preserving the underlying command context. `--battle-speed-test` proves that
  all five profiles strictly order readiness pressure while leaving identical
  legal attacks, XP, gil, item, and active/reserve learning results at CRC
  `d0c86d0d`; the Relaxed setting, manual pause, and Wait mode expose
  slow-or-stop pressure controls without altering formulas.
  `--battle-settings-test` freezes the five-entry controller-navigable
  settings panel at CRC `8d210e7c`: Wait/Active time mode, pause when an ally
  becomes ready, per-roster command memory, target/ability/input cursor
  memory, and optional double-confirm turn commitment all persist in
  version-12 saves. Auto battle is intentionally not offered. Enemy turns
  visibly raise the matching attack
  pose, trace the impact to the affected ally or party, and hold the ally's
  authored hurt pose long enough to read the damage.
  `--settings-test` freezes a second ten-entry, fully controller-navigable
  game-settings panel at CRC `3bba86f7`. It covers standard, high-contrast,
  reduced-motion, and large-text presentation; standard, reduced, or disabled
  flashes and encounters; Auto/1x/2x/3x viewport scaling; optional
  shape-plus-text color-independent cues; all battle and message speeds; and
  independent five-level music, effects, and ambience controls. Large Text
  presents one focused record at a time, paginates dialogue before advancing
  story state, and retains the illustrated field, battle, and cinematic
  context. The matrix also verifies hard pause while configuring, the
  separate Active/Wait and memory panel, all three encounter cadences, all
  four scale choices, runtime audio-bus targets, and version-12 persistence.
  Existing version-12 saves decode with standard presentation, automatic
  scaling, text cues, and full volume.
- The release-blocking performance audit renders a maximum seven-actor battle
  after exercising the 64-effect resolution limit, a four-actor authored
  event, a Manyroad overworld, and all eleven cinematics. It schedules one
  fixed-step second at 15, 30, 60, and 120 Hz for 225 frames, proves rendering
  leaves canonical saves byte-identical at every rate, and covers a 480x270
  reduced-motion, flash-free, 1x, muted low-resource route. The deterministic
  128-byte report remains release blocking; its render-dependent golden is
  intentionally not refreshed while the presentation art remains unapproved.
  No graphics record has reached `candidate` or `approved` state.
  Decoded native graphics use
  32,642,048 of the 52,428,800-byte ceiling, with conservative
  initialization, single-frame, and whole-audit time limits documented in
  [docs/PERFORMANCE.md](docs/PERFORMANCE.md).
- The production-readiness audit creates both supported fresh user-data
  layouts, enforces private directory/file modes, rejects unsafe roots,
  records a bounded path-free `session.log`, and recovers after a separately
  terminated process plus current-autosave corruption. The extracted-package
  suite repeats it with a read-only install tree and independent writable
  user data. `--soak-test` combines a complete campaign replay with one
  logical hour of sustained battle simulation and a canonical save
  checkpoint at CRC `f1ddf7f5`; the larger 24-campaign/24-logical-hour audit
  passes at CRC `aae6635d`. Literal wall-clock and physical-device
  qualification remain explicit in
  [docs/RELEASE_CHECKLIST.md](docs/RELEASE_CHECKLIST.md).
- An original native graphics pack with identity-specific field and battle
  rows for all fifteen permanent/guest cast members plus Mira's alternate
  form, 40 reusable civilian/civic/hostile field identities, 12 named
  supporting characters, four-expression portraits for all 27 speaking
  identities, 50 coherent enemy families explicitly mapped across all 100
  catalog enemies, 24 boss/set-piece identities, a deterministic
  missing-asset fallback, 38 environment kits with 128 cells each,
  items/spells/statuses, portraits, interface components, 60 native encounter
  backdrops, and eleven native story-scene programs.
  Eight grid-exact PNG atlases and sixty 256x152 backdrops live under
  `assets/graphics/`; P6-PPM and 640x360/320x180 cinematic
  derivatives are retained for review, tooling, and source lineage but are
  never decoded by the runtime. A semantic cinematic index binds each scene
  to a stable trigger, transcript, localized English text, replay key,
  fallback, and explicit postcondition.
  `kilix-assets` validates the versioned manifest, owns the shared PNG cache,
  and slices atlas cells used for world actors, animated battles,
  target/spell cues, inventory icons, equipment portraits, and dialogue
  portraits. The cinematic renderer composes exact native backdrop pixels,
  atlas cells, pixel primitives, page masks, and integer 60 Hz
  camera/tint/alpha tracks. World heroes are foot-anchored; downward walking
  preserves the idle upper body byte-for-byte while alternately lifting the
  straight frontal legs, keeping Arden centered and forward-facing. Upward
  steps likewise keep equipment stable. Programmatic rendering remains the
  deterministic missing-asset fallback. Cinematics support skip-equivalent
  story completion, stable-node save/resume, high contrast, reduced motion,
  and transcript replay through the Chronicle.
  The critical route triggers and records all eleven scenes, including the
  three Manyroad scenarios, Pale Orchard reunion, Last Atlas confrontation,
  and Lumen crossroads ending. Each remains absent from the Chronicle until
  its authored story hook is reached.
- Crash-safe 8 KiB version-12 saves preserve all 80 item stacks, all 168 gear
  quantities and six ownership words, selected and queued battle items, the
  complete campaign, cinematic,
  fifteen-member roster, active and separated party ownership, alternate
  forms, observed arts, command continuation, ATB gauges/ready order,
  in-flight action, and timing settings together with formation, objective,
  stable enemy identity, conditions, bestiary discovery, and battle-log
  continuation, six-slot equipment quantities, spell-source learning,
  equipped summons, summon-use state, permanent growth, world variants,
  parked vehicles, independent party locations, encounter cadence, and exact
  authored-event actors/camera/choice/battle continuation while retaining
  semantic story flags and zeroed, validated expansion space. The bounded
  dispatcher explicitly migrates version 11 and every retained version 1–10
  format. Legacy 4 KiB saves remain readable, while the expanded catalogs
  require version 12 for new writes.
  Storage exposes three manual slots plus separate autosave and recovery
  entries. The save/load browser shows entry status, location, world route,
  chapter, leader level, play time, and steps. Save points, rests, cinematic
  boundaries, and clean exit update the autosave; a valid previous autosave is
  committed to recovery first. Startup tries autosave, recovery, then the
  legacy `campaign.save`, healing autosave after either fallback. Files live
  in the platform user-data directory, use CRC-32 envelopes, and commit through
  a same-directory temporary, durable flush, rename, and directory flush.
  `--save-system-test DIR` freezes slot isolation, previews, rotation,
  corruption fallback, legacy migration, and last-commit preservation under
  simulated exhausted storage at CRC `3eeace86`.
  `--save-boundary-test` freezes all twelve runtime modes, all seven committed
  action phases, seven nested authored-event resumptions, and twenty-six
  required state domains at CRC `df7e689a`. Every case must
  encode/decode/re-encode byte-identically and then remain identical while the
  source and restored states advance through the next runtime transition.
  `--event-boundary-test DIR` additionally freezes authored party selection,
  map transition, battle, formation, shop, dialogue, wait, choice, and
  cinematic handoffs together with manual load, quit/restart, and
  last-committed recovery at CRC `038159f8`. The Census of Rain now hands its
  running event to the Route Exchange shop and resumes it exactly when that
  service closes.
  Golden fixtures exercise the two smallest shipped payloads, while the
  in-process suite verifies every migration path through version 11.
- Optional session telemetry is written only when the player launches with
  `--telemetry-report FILE`. The local JSON report contains bounded aggregate
  counters for ATB pressure, accepted commands, catalog-indexed party builds,
  growth and summon learning, economy, progression, encounters, and outcomes.
  It contains no network activity, timestamps, free text, file paths, or
  identity fields, and it is neither included in saves nor enabled by default.
  `--telemetry-test FILE` emits the fixed-seed privacy fixture used by the
  release gate at CRC `ff6e98be`.
- Semantic controls provide the same field, shop, formation, loadout,
  six-page party information and ability browser, cinematic, Chronicle,
  system-menu, air-route, ordinary inventory, and ATB paths to keyboards and
  common controllers.
  Controller discovery is
  hot-pluggable, held directions use deterministic repeat and a configurable
  analog dead zone, and all prompts switch to the last active device. The
  packaged `controls.cfg` remaps every keyboard key, controller button, and
  axis direction without recompiling. The battle-settings panel is reachable
  and adjustable with either device, hard-pauses combat while open, and
  restores the prior command context when closed.

The authoritative campaign is [content/campaign.json](content/campaign.json).
The public implementation inventory is
[content/profiles.json](content/profiles.json), and the frozen clocks, action
order, battle-settings policy, weighted enemy-AI matrix, special-sequence and
battle-reward policies, battle-explanation visibility and encoding, bounded
target/effect records, event-state vocabulary, party-information derivations,
stable IDs, Field Guide discovery policy, and save policy are defined by
[content/rules.json](content/rules.json). `make test-profiles` produces the
deterministic 158-requirement report—95 functional and 63 presentation—and
rejects status, evidence, identifier, campaign-binding, or runtime-constant
drift. These contracts are included in portable packages. The rules manifest
freezes 1,283 stable IDs, including
semantic story flags, worlds, vehicles, air destinations, encounter regions,
services, supporting speakers, sidequests, signature arts, scripts, authored events, and map
interactions.
The machine-checked [content/scale.json](content/scale.json) dashboard binds the
primary-profile production targets to actual authored campaign records.
The current audit meets all 17 primary targets, including 80 physical minor
interiors, 48 weapons, 72
defensive gear records, 48 relics, 80 goods, 30 shop inventories, 61 spells
and signature arts, 100 classified enemy records, 167 formations, and 26
optional sequences; every enemy appears in combat, every
formation is reachable from a region or authored event, every regional shop
range is reachable and disjoint, and all twelve permanent heroes have a bound
character story and secondary art.
All three secondary targets are also met with twelve distinct permanent command
kits, 24 unique boss set pieces, and 23 multipart designs. `make test-scale`
reports exact target and subtarget progress; the dashboard is also validated
inside portable packages.
The release-blocking
[content/release-clean.json](content/release-clean.json) policy inventories
allowed media roots, disallowed opaque formats and path classes, pinned
submodules, source and package licenses, and the provenance manifests that
must account for every media hash. `make test-release-clean` scans all 264
candidate public-source files, exactly 137 declared media files, eight
submodules, and sixteen source licenses. Package verification repeats the
policy over all 157 archive entries, 122 shipped media files, and fourteen
shipped licenses.
The game-local campaign, cinematic, and localization compilers validate their
schemas, cross-references, localized copy, stable string coverage, layout
budgets, derivative checksums, and trigger links, then emit deterministic
headers under `build/`; generated output is never checked in.
`kilix-content` remains responsible only for immutable distribution metadata,
not game logic or campaign schemas.

## Shared stack

- `kilix-top-down-engine`: viewport fitting, camera shake, framebuffer, and
  transformed software-rendering primitives plus visible-cell culling.
- `kilix-world`: projection-independent grid rules and the top-down cell
  layout adapter used by movement and rendering.
- `kilix-game-kit`: fixed-step clock and pinned Kitty terminal/input,
  soft-raster, PCM mixer/bank, and kilix-state libraries.
- `kilix-assets`: manifest-driven PNG ownership, portable roots, cache limits,
  and grid atlas regions.
- `kilix-ui`: shared deterministic focus/navigation behavior; the
  project-owned native renderer supplies the SNES-profile windows, font,
  dialogue, menus, meters, and prompts.
- `kilix-story`: transactional world/event flag progression.
- `kilix-content`: validates the pinned launch/catalog fragment.
- `kilix-game-tools`: shared catalog, audio, and graphics release validation.
- `python_sound_generator`: external synthesis provider for the generated
  fantasy bank and eight project-authored looping arrangements. The runtime
  loads the 16 bound effects and eight music scenes; the portable release gate
  validates all 73 bundled WAVs and their provenance without requiring the
  generator checkout.

## Build, test, and package

```sh
git submodule update --init --recursive
make
make test
make release-gate
make package
./kilix-fantasy
```

`make release-gate` runs campaign compilation, local and shared-library tests,
the 158-requirement functional/presentation profile report, the data-derived
pre/post world solver and
291-variant runtime transformation/migration matrix plus the 80-map,
240-variant minor-interior traversal and continuation audit,
the machine-checked production-scale dashboard, the 24,000-tick deterministic campaign,
save fixtures, enforced render/state goldens, strict Clang, ASan/UBSan,
schema-negative tests, deterministic five-family special-sequence replay,
battle reward/eligibility/defeat coverage, protected-goods lifecycle checks,
row-rule, equipment-eligibility, action-lifecycle, and
full-catalog enemy-AI and fixed-step cadence vectors, telemetry privacy checks,
atomic save-boundary, storage-backed event-boundary, and event-state vectors,
the complete party-information catalog and render audit, the 1,997-string
localization compiler and four-domain runtime/render stress audits,
the seven-actor/64-effect maximum-load renderer, four supported render-rate
schedule, fourteen-scene golden, resource ceilings, and timing budgets,
fresh XDG/HOME layouts, private writable paths, bounded diagnostic logging,
abrupt-process recovery, and one-hour campaign/battle soak smoke,
the 139-case compiler rejection corpus covering
all 35 authored record families, 88 cross-record relations, and 16 spell
fields, two-device
action walks, remap
rejection, prompt-render goldens, controller
repeat and hot-plug checks,
checksum/traversal rejection, build-root-independent byte-reproducible
packaging, and 38 extracted-package simulations. The clean-release rejection matrix rebuilds
internally consistent packages for nine forbidden path, signature, undeclared
media, provenance, license, policy, and runtime-option mutations; each must be
rejected after ordinary checksums pass.
`make authoring-gate` additionally audits the external sound provider when its
workspace checkout is available at
`../../kilix-apps/python-sound-generator`.
`make test-graphics` independently verifies native atlas/backdrop dimensions,
alpha and palette contracts, semantic grids, cinematic programs, integer
tracks, source-ledger bindings, provenance, safe paths, and SHA-256 checksums.
The graphics source inventory separately records all fifteen retained
original project inputs and their lineage into eight runtime atlases plus 60
native backdrops; source images remain outside portable packages.
The headless runtime test additionally decodes all 68 runtime PNG resources,
renders 28 screen states including named-NPC field/dialogue coverage and all
six party-information pages,
formation, cinematic, Chronicle, Protected Ledger, Field Guide, save previews,
air routes, authored event,
scripted cinematic, transformed world, two authored spell animations,
high-contrast, and two missing-asset fallbacks, and enforces aggregate and
standalone cinematic, loadout, and inventory goldens.
The dedicated localization renderer additionally freezes the longest complete
pseudolocale value in each of the four text domains.
The native cinematic audit covers 44 exact 480x270 captures: opening,
midpoint, closing, and reduced-motion states for all eleven scenes. The
performance renderer additionally freezes 225 scheduled low-resource frames
and fourteen maximum-load, overworld, event, and cinematic scenes while
checking byte-identical fixed-step state and runtime resource/time ceilings.
The production suite also runs from a read-only extracted install, writing
only beneath a fresh user-data root. The separate qualification command runs
24 campaign replays and 5,184,000 battle/world ticks; the wall-clock runner
and release-device checklist remain candidate-specific evidence.
Packages include the native cinematic program, the concept-state 640x360 and
320x180 review/lineage derivatives, and the validated scale dashboard while
omitting the larger source masters. The game loads only native assets.

### SNES presentation profile status (Phase V1)

The SNES presentation profile is in Phase V1 and is not complete. The
presentation requirement report stands at 0 done, 45 partial, and 18 missing;
`content/rules.json` keeps `presentation.parity_claim` at `not-achieved`.

- Nothing in this repository has been visually approved. All 79 graphics
  records in `assets/graphics/manifest.json` are `scaffold` (68) or `concept`
  (11); `visual_approval.human_approved` is `false`, and
  `technical_validation_is_approval` is `false`. The honest ceiling for the
  procedurally generated runtime pixels is `scaffold`, not authored art.
- `make package` is **expected to fail** with
  `RELEASE-BLOCKED native-graphics unapproved-default-profile=79 of=79
  required-state=approved`. The `test-graphics-approval` prerequisite runs
  `tools/validate_native_graphics.py --release`, which is release blocking by
  design and will keep failing until human approval lands. This failure is the
  gate working, not a regression.
- `./kilix-fantasy --proving-slice-capture <dir>` writes the candidate
  captures a reviewer needs: 62 deterministic P6 stills over the twelve
  Section 19 golden scenes—twelve exact-1x 480x270 frames plus integer-4x
  (1920x1080), grayscale, high-contrast, large-text (384x216), and single
  reduced-flash and text-revealed variants—beside a `candidates.json`
  index. They are candidates only. Every `observed_crc32` is informational
  and stays in that generated file; none may be frozen into
  `content/render-goldens.json`, whose twelve rows all remain `candidate`
  with no checksum. The captures are single stills, so the Section 19
  3-10 second motion requirement is still unproven.
- The blind five-reviewer recognition gate has not been run, so no
  `KF-SNES-*` requirement can move to done. See
  [docs/RELEASE_CHECKLIST.md](docs/RELEASE_CHECKLIST.md).

## Controls

The default controller layout follows the common A/B/X/Y, LB/RB,
View/Menu/Home, L3/R3 arrangement:

- Field: left stick or D-pad moves, A interacts, X starts a local encounter,
  Y opens formation, B opens the system menu, Menu opens loadout, View opens
  the Chronicle, Home changes accessibility presentation, L3 changes the
  active party, and R3 boards a vehicle or opens the Starling Kite route panel
  while flying. LB/RB changes battle speed.
- Battle: LB/RB chooses one of eight commands and A executes it. X changes
  the selected command's detail, Y changes target, View toggles Active/Wait,
  and Menu opens battle settings. L3/R3 changes message speed, and repeated B
  attempts escape.
  D-pad directions choose ready allies and targets; with a signature kit
  selected they instead arm its four authored inputs.
- Menus and story: D-pad navigation, A confirm/equip/trade/advance, X
  detail/spell/row, Y casts the selected field-safe spell, and B closes or
  applies the canonical scene skip. L3 cycles the six party-information pages
  while loadout is open. The field system menu exposes the ordinary Items
  inventory, Protected Ledger, Field Guide, three-slot save browser,
  five-entry load browser, accessibility, and quit without requiring a
  keyboard. Manual save
  lists only the three player slots; load also lists autosave and recovery.
  It also opens the persistent
  battle-settings panel. In either
  settings route, up/down selects an entry, left/right or A adjusts it, and B
  closes it. In Items, up/down selects an owned good, left/right selects an
  ally when needed, and A uses an eligible field item. In the Protected
  Ledger, left/right changes between key goods
  and covenant leaves while up/down selects a record. In the Field Guide,
  left/right changes page and up/down selects a discovered record. In the
  Starling Kite route panel, any direction selects a landing, A confirms, and
  B or R3 resumes free flight.

- World: WASD/arrows move, Enter/Space interacts, `1` makes Arden complete a
  visible Bronze Blade practice swing anywhere, `V` boards or lands a nearby
  vehicle, or opens the Starling Kite route panel while flying; `G` cycles
  among complete scenario parties, `F` opens the formation ledger once
  unlocked, `I` opens party equipment, `C` opens recorded illustrated scenes,
  `H` cycles
  standard/high-contrast/reduced-motion/large-text presentation, `B` starts a local
  encounter, F5 quick-saves manual slot 1, F9 quick-loads manual slot 1,
  Escape opens or backs out of the system menu, and `Q` quits.
- Battle: `T` or left/right selects targets, `R` cycles learned spells,
  up/down switches among ready allies, `1` attacks, `2` casts/uses the
  selected job art, `3` uses a context-sensitive item on the selected ally,
  `4` defends, `5` changes row once unlocked, `6` scans the selected enemy,
  `7` uses the selected signature, and `8` invokes the ready actor's equipped
  summon once that battle. `U` cycles multi-command kits, while
  `Z`/`X`/`C`/`V` select authored sequence inputs 0–3. Scan element codes are
  `F` fire, `I` ice, `L` lightning, `W` water,
  `E` earth, `N` wind, `H` holy, and `S` shadow. `M` toggles Active/Wait, `P`
  pauses, `I` opens battle settings, `[`/`]` changes battle speed, `,`/`.`
  changes message speed, and repeated Escape attempts commit ready allies to
  withdrawing.
- Shop/menu: arrows choose listed stock, Enter trades, and `R` switches
  between BUY and SELL. Shop rows show price and owned quantity; sale listings
  omit equipped gear and protected records. In the loadout panel,
  left/right selects an ally, up/down selects one of six gear slots or the
  summon slot, Enter applies the displayed next compatible owned choice
  (including `NONE`), and `R` cycles that ally's learned or in-progress
  spells. `G` cycles loadout, status, affinities, commands, magic, and summon
  pages; `E` casts the selected field-safe spell. Escape closes the panel.
  In formation, up/down selects an eligible roster member, left/right selects
  an active slot, Enter assigns it, and `R` changes that slot's row.
- Cinematic/Chronicle: Enter or Space advances, Escape performs the same
  postcondition while skipping, and F5/F9 save or resume the stable text node.
  In the Chronicle, left/right chooses a recorded scene, up/down reads its
  transcript, and Enter replays it without changing story state.
- Authored events: arrows choose between presented branches, Enter/Space
  confirms dialogue or choices, and Escape atomically applies the canonical
  skip postcondition. F5/F9 can save and resume any stable event boundary,
  including a running event handed to a battle, party formation, or shop.

Edit `controls.cfg` to replace defaults for any semantic action. Keyboard
values use names such as `UP`, `ENTER`, or `CTRL+C`; controller values use
button numbers such as `B0` and signed axes such as `A1-`. Repeat delay,
repeat interval, and analog dead zone are configurable in the same file.
The runtime validates the version and retains essential navigation, confirm,
cancel, and menu bindings. Launch with `--controls FILE` to require a custom
mapping, or use `--controls-check FILE` for a headless validation.

The terminal must support Kitty graphics for interactive play. Every automated
test is headless.
