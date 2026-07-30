# Audio asset contract

Production cues are generated with the workspace `python_sound_generator`
checkout. Run `make audio` to render the RPG `core` pack in the `fantasy`
theme and then build the game's eight original music arrangements.
`AUDIO_FOLEY_MIX` defaults to `0.35`; any recording-backed layer is limited
to the generator's license-cleared CC0/public-domain source catalog. The music uses
only project-authored note data and procedural triangle, pulse, and sine
synthesis.

Keep each generated `manifest.json` with the selected WAV files. It records
the deterministic seed, output checksum, logical source names, and Foley
provenance. `source-provenance.json` is the provider's exported ledger of
source URLs or owning-ledger references, creators, licenses, master hashes,
excerpt hashes, and conversion details. The runtime currently maps sixteen
semantic events to:

- `core/fantasy/interface/menu_confirm.wav`
- `core/fantasy/battle/battle_start.wav`
- `core/fantasy/system/save_game.wav`
- `core/fantasy/items/purchase.wav`
- `core/fantasy/progression/quest_complete.wav`
- `core/fantasy/system/rest.wav`
- `core/fantasy/inventory/item_equip.wav`
- `core/fantasy/inventory/inventory_open.wav`
- `core/fantasy/interface/menu_error.wav`
- `core/fantasy/battle/attack_hit.wav`
- `core/fantasy/magic/magic_cast.wav`
- `core/fantasy/items/potion_drink.wav`
- `core/fantasy/battle/defend.wav`
- `core/fantasy/battle/row_change.wav`
- `core/fantasy/battle/victory.wav`
- `core/fantasy/battle/defeat.wav`

The authored world music indices select these seamless loops:

- `core/fantasy/music/crystal-road.wav`
- `core/fantasy/music/lumen-hearth.wav`
- `core/fantasy/music/rootglass-depths.wav`
- `core/fantasy/music/sky-ledger.wav`
- `core/fantasy/music/crown-crater.wav`
- `core/fantasy/music/lantern-current.wav`
- `core/fantasy/music/overprint.wav`
- `core/fantasy/music/manyroad.wav`

`tools/generate_music.py` owns the arrangements and records their titles,
tempo, synthesis recipe, PCM dimensions, levels, and checksums in the shared
manifest. `make music` regenerates only those tracks; `make audio-check`
renders them in a temporary directory and rejects recipe or file drift.

The interactive runtime degrades to silence when optional files cannot be read.
The repository and portable-release gates are stricter: they require every
configured cue, all 72 manifest artifacts, matching hashes, and resolvable
source provenance so a bad path cannot silently ship.

The rest of the bank supplies distinct weapon, critical, elemental, status,
summon, puzzle, vehicle, treasure, and progression cues for upcoming content;
gameplay code can adopt them by adding a semantic mapping rather than depending
on generator internals.
