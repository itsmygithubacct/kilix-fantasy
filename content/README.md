# Campaign authoring

`campaign.json` is the authoritative source for the full three-world campaign.
`tools/compile_campaign.py` validates and compiles it into
`build/generated_campaign.h` during every build.

The version-15 schema requires:

- deterministic level, active/reserve reward, and catch-up parameters;
- a stable fifteen-record roster with lifecycle, role, control, growth,
  equipment, magic, sprite, formation, and command-kit fields;
- exactly twelve named supporting speakers with stable home regions,
  contiguous field-sprite and portrait identities, authored per-line
  expression bindings, and complete event coverage;
- bounded alternate-form overrides for stats, control, equipment, sprite,
  duration, and commands;
- stable signature commands that collectively cover every runtime behavior
  module, with bounded targets, elements, power, resources, flags, and input
  sequences;
- exactly thirty-two spells, preserving the original twenty-four-record
  prefix and providing at least two records in every retained category, with
  MP cost, power, element, effect, target,
  condition, accuracy, duration, physical or magical flags, reflectability,
  field use, animation, audio, and automatic-use value;
- exactly eighty stable goods with authored roles, consume/reusable/key
  policies, field/battle/scripted use surfaces, target/effect data, prices,
  and optional spell lessons; the catalog must exercise every role and policy;
- exactly 168 stable gear records across weapon, off-hand, head, body, and
  relic slots, preserving the legacy prefix and exercising every retained
  eligibility, affinity, status, spell, command, and rule hook;
- exactly 20-by-12 zone tile maps using the documented runtime tile alphabet;
  the current catalog contains 17 major zones and 80 physical minor interiors,
  for 97 zones and 291 world/zone variants;
- unique zone IDs and unique event positions;
- bounded treasure, hidden, switch, door, hazard, one-way, puzzle, and
  shortcut interactions with explicit activation requirements, safe
  same-zone or paired cross-zone destinations, persistent semantic flags, and
  authored map anchors;
- every minor interior must have one unique three-world layout, one
  role-matched event, and exactly one unconditional entrance/exit pair bound
  to its host zone;
- dungeon templates that bind exactly one interaction of every role to an
  encounter region, scripted boss, checkpoint service, boss completion flag,
  and reusable recovery shortcut;
- town templates that bind one ordered shop, inn, information, formation, and
  waystone role to authored events and services;
- a regional shop network with one world-matched inventory in every
  ten-hub/world pairing, one physical interior counter per shop service,
  unique non-overlapping service ranges, and complete coverage of all 239
  authored listings, with each of the 71 commercial goods and all 168 gear
  records listed exactly once;
- encounter templates that bind patrol, advantage, hazard, crossfire, and boss
  roles to all five formation families, one region, a prerequisite clue,
  resumable scripted boss, checkpoint, durable completion flag, convergent
  reward, and progression-independent optional path;
- exactly twelve character-story records in permanent-roster order, each
  binding one Manyroad script event and unique completion flag to a bounded
  two-response scene with a shared postcondition, end-only skip path, and
  unique completion-gated secondary signature art;
- exactly 45 Field Guide lead records—32 critical and 13 optional—with
  validated event and story-flag bindings, completion progress masks, and
  authored non-linear route visibility, plus exactly 12 tutorial records
  unlocked by starting knowledge, bestiary discovery, Scan, or story flags;
- stable air destinations that bind a vehicle, world variant, marked approach,
  adjacent safe landing, story availability, localized route text, and an
  optional authored event where applicable;
- bounded event dialogue, explicit requirement/reward flags, and valid
  transition destinations or boss references, with the matching map symbol at
  each event anchor or an adjacent tile;
- up to 128 enemy definitions with an explicit packaged atlas row, level, physical and
  magical defenses, all elemental affinities, condition immunities, reaction
  traits, AI patterns, and rewards;
- one-to-three-enemy encounters with explicit normal, preemptive, back,
  pincer, or side formation, defeat-all, survival, protected-target, or
  scripted objective, escape policy, an optional one-to-four participant cap,
  optional configured item/quantity rewards, and optional suppression of all
  ordinary battle rewards for reusable challenges;
- 24 unique, locked, reachable boss set pieces, including seven append-only
  three-enemy story battles with stable formation IDs and resumable event
  bindings;
- encounter regions with at most eight reachable formation choices; and
- finite event programs with atomic, balance-checked wager operations,
  skip-safe durable postconditions, and bounded inspection of inventory,
  party ownership, roster lifecycle, stable boss completion, world variant,
  and objective progress into four local variables; flexible party operations
  may substitute one stable optional recruit or leave a scenario slot open
  while retaining a three-member minimum; and
- one-to-256 shop entries granting exactly one in-range item stack or gear
  unlock.

Shop and service events may set `field_speaker` to a supporting-speaker ID,
such as `speaker.mallow`. This places that character at the event's exact
map anchor in its declared worlds. The anchor must be `S` for shops or `N`
for other services. Omit the field to retain the existing prop or reusable
NPC. This identity takes precedence over nearby dialogue when selecting a
field sprite. The standing actor blocks movement like other NPCs; interact
from an adjacent tile to use the same service. Inventory, dialogue, and save
data are unchanged. Per-line `speakers` and `expressions` remain exclusive to dialogue and
cutscene events.

Run `make test-content` after editing. The campaign compiler resolves every
script and boss-scene reference against the cinematic index in addition to
rejecting unknown tiles, blocked event positions, duplicate events,
unreachable interactions, incomplete dungeon, town, or encounter templates, dangling
encounter/enemy references, invalid flags, and malformed formations before C
compilation begins. `tests/fixtures/compiler-negative.json` provides one
deterministic rejection for each of 35 authored record families, 88
cross-record relations, and all 16 spell fields. The validator checks the exact
rejection messages and rejects missing or duplicate coverage labels.
It also requires coverage of every formation and objective family, disjoint
elemental affinities, valid condition/trait names, and safe transform/add
bindings. The scale audit additionally rejects enemy records that appear in no
encounter, formation records that are not reachable from a region or authored
event, boss signatures that are duplicated, and boss encounters that are not
locked defeat-all set pieces.
Generated headers are written to a same-directory temporary file and atomically
replaced only after validation and durable flushes succeed.

`profiles.json` is the canonical, machine-readable implementation inventory:
all 158 requirement IDs—95 functional and 63 presentation—have a profile,
priority, status, implementation phase, verification suite, and evidence
list. `rules.json` freezes the deterministic
clock and pause policy, the persistent five-entry battle-settings contract,
the ten-entry presentation, encounter, scale, cue, timing, and independent
audio-level settings contract,
action resolution order, the weighted enemy-AI and coordination matrix, five
special-sequence families, battle reward eligibility and defeat recovery,
the three-manual-slot plus autosave/recovery storage policy and preview
contract,
the nine-category battle forecast/log/result explanation contract and its
version-11-compatible encoding, effect and target vocabulary, bounded
target/effect record schemas, the spell rendering, cue, field-use, timing, and
automatic-selection contract, ten-state music routing, scene crossfades,
three-bus ducking, transient victory and transformation behavior,
authored air-route availability and safe landing,
reusable dungeon, town, and encounter-kit bindings, the twelve-story
permanent-roster and secondary-art contract,
the four-page Field Guide, non-linear lead visibility, scan-gated bestiary
privacy, discovered tutorial policy,
all eight event condition families, six state inspection kinds, 31 operations,
stable content IDs, legacy index bindings, and the versioned save envelope
before the larger runtime systems consume them. Run `make test-profiles` after
changing either contract, campaign index order, or save constants.

The schema intentionally stays game-local. The pinned `kilix-content` project
validates installation metadata only and is not modified by campaign work.
