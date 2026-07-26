# Save compatibility contract

Kilix Fantasy stores state through `kilix-state`; the payload itself is an
explicit little-endian sequence of fixed-width fields followed by zeroed
reserve space. The machine-readable policy, stable boundaries, and reserved
domains are defined in `content/rules.json`.

## Storage layer

The payload format is shared by five independent entries:
`slot-1.save`, `slot-2.save`, `slot-3.save`, `autosave.save`, and
`recovery.save`. The system menu presents three destinations for manual saves
and all five sources for loading. Valid previews expose location, world route,
chapter, leader and level, play time, and steps; empty, corrupt, and
unavailable entries remain distinguishable without replacing live state.

State files resolve beneath `XDG_DATA_HOME/kilix-fantasy`, falling back to the
private application directory under `~/.local/share`. Each entry uses a
CRC-32 envelope. Writes create a mode-0600 temporary in the same directory,
flush it, rename it over the selected entry, and flush the directory, so a
failed write preserves the prior committed file.

Save points, rests, cinematic start/completion, and clean exit update
`autosave.save`. Before that commit, a valid prior autosave is atomically
copied to `recovery.save`; missing or corrupt autosaves never replace a valid
recovery. Startup loads autosave first, then recovery, then the former
single-entry `campaign.save`. A recovery or legacy fallback is immediately
written to autosave, while the original fallback remains intact. F5 and F9 are
manual-slot-1 shortcuts; the field system menu selects any manual slot and can
load autosave or recovery.

`--save-system-test DIR` deterministically covers manual-slot isolation,
preview metadata, autosave rotation, corruption fallback and healing, legacy
migration, and preservation under simulated exhausted storage. Its 128-byte
report is frozen at CRC `3eeace86`.

The same private application directory contains a raw `session.log`. It is
not save state and is never loaded into gameplay. The file is capped at
16 KiB, replaces itself atomically when updated, and rotates with an explicit
marker. Records contain only a sequence number plus fixed event and status
names—no timestamps, free text, file paths, or identity fields. Startup,
storage availability, terminal initialization, recovery, and shutdown are the
only recorded event families.

## Payload versions

- Version 12 (`KFTN`, 8192 bytes) stores a 4441-byte field sequence and
  requires the remaining 3751 bytes to be zero. Its first 4321 bytes retain
  the original version-12 sequence; a 120-byte tail stores eight appended
  spell-progress values for each of the fifteen roster members. Previously
  written version-12 saves already contain zeros in that reserved tail and
  continue to decode with no appended progress. The format expands ordinary inventory
  persistence to 80 one-byte stack counts, equipment ownership to six words,
  and equipment quantities to all 168 stable identities. It also records the
  selected item and the item captured by an in-flight battle action, so field
  inventory, battle selection, record/replay, and action continuation
  round-trip exactly. Version-12 saves accept every runtime mode, including
  the ordinary inventory screen. The retained menu-spell field now appends
  ability order and filter dimensions above its existing
  strategy/page/spell range. Existing values therefore decode as
  discovered/catalog with their original strategy, page, and spell, while new
  values resume all four ability orders and all three filters without another
  payload field. Expanded-catalog state is written only in this format; older
  formats continue to decode through their fixed layouts.
- Version 11 (`KFTN`, 4096 bytes) stores its original 4091-byte field sequence
  and requires the remaining 5 bytes to be zero. It appends two semantic story
  flag words to the version-10 sequence, expanding durable campaign state from
  32 to 96 ordered flags. Scripted cinematics retain their parent authored
  event and resume at the next stable instruction after playback or skip.
  Battle-log records keep the same serialized fields: newly written records
  carry an explained-format marker, store element outcome at bit 16, and keep
  status result at bit 28 so percentage effects cannot change the reported
  affinity. Unmarked version-11 records remain readable through the original
  bit-8 element-outcome decoder. Loadout management reuses the existing menu
  spell field for `sort * (6 * 24) + page * 24 + spell` and the existing
  formation cursor for its swap target. Earlier values therefore retain their
  page and spell under catalog ordering without changing the payload layout.
- Version 10 (`KFTN`, 4096 bytes) stores its original 4083-byte field sequence
  and requires the remaining 13 bytes to be zero. In addition to every
  version-9 field, it records the checkpoint and current world variants,
  unlocked and parked vehicles, three independent party locations and travel
  modes, encounter-region cadence, and the exact authored-event continuation:
  program counter, wait/choice/audio state, applied-step mask, map actors,
  camera offset, and variables. Saves resume safely during event dialogue,
  choices, timed camera moves, services, party selection, and scripted
  battles.
- Version 9 (`KFTN`, 4096 bytes) stores its original 4014-byte field sequence
  and requires every remaining byte to be zero. It preserves all fifteen
  stable roster identities, lifecycle and scenario-party ownership, active
  slots and rows, alternate forms, progression, equipment and magic,
  observed actions, charge/sequence/delay/control state, selected signature,
  terrain and repeat memory, plus the complete campaign, ATB, objective,
  bestiary, and circular battle-log state. Its extension records
  quantities for all 24 gear identities; off-hand, head, and both relic slots;
  an equipped summon; permanent and in-progress spell learning; summon growth
  bonuses; the summon/loadout cursors; and exact mid-invocation battle state.
- Version 8 (`KFTN`, 4096 bytes) stores its original 3988-byte field sequence
  and requires every remaining byte to be zero. Direct migration preserves
  roster identities even if active positions have changed, installs authored
  Phase 4 loadouts by stable identity, derives the expanded stats, normalizes
  owned quantities, and initializes summon learning and bonuses without
  changing prior progression.
- Version 7 (`KFTN`, 4096 bytes) stores its original 1704-byte field sequence
  and requires every remaining byte to be zero. Migration retains the four
  active identities, remaps enemy actor IDs above the expanded roster's
  reserved range, and initializes authored reserve, guest, formation, form,
  and command state.
- Version 6 (`KFTN`, 4096 bytes) stores its original 632-byte field sequence
  and requires every remaining byte to be zero. It includes all four active
  party members, actor speeds/time conditions, party and enemy gauges/phases, ready
  order, an in-flight snapshotted action, Active/Wait and speed settings,
  pause context, battle clock, and escape progress. Migration reconstructs
  the corresponding tactical state from the bound encounter.
- Version 5 (`KFTN`, 4096 bytes) stores its original 368-byte field sequence
  and migrates its three-member battle state into a ready four-member
  timeline.
- Version 4 (`KFTN`, 512 bytes) stores the same 368 bytes as version 5,
  including
  cinematic and Chronicle continuation state, and migrates directly.
- Version 3 (`KFTN`, 512 bytes) stores its original 340 bytes:
  zone/checkpoint state, quest and event flags, complete
  inventory/equipment/spell state, party and encounter state, target/menu
  selections, vehicle state, and accessibility preferences.
- Version 2 (`KFTN`, 160 bytes) is decoded with its original ordered-party
  layout. Starter loadouts and spell masks are inferred, old enemy kind 2 maps
  to the Wyrm Core, and the old potion/contact fields map into version-3 state.
- Version 1 (`KRG1`, 40 bytes) maps its single-character HP/MP, currency,
  progress, step, and RNG fields into a fresh four-character campaign.

Decoders reject unknown versions, out-of-range fields, invalid formations or
objectives, duplicate actor IDs, inconsistent conditions, impossible bestiary
or battle-log state, blocked positions, inconsistent boss phases, impossible
loadouts, and nonzero reserved bytes before replacing live state. The
validation bound for enemy arrays is established before any formation
iteration. New fields must consume reserved version-12 space or introduce a new
payload version with direct tests for every retained migration path. The
runtime currently accepts versions 1–12 and writes only version 12.
