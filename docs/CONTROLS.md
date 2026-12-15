# Controls

## Title screen

The game opens on a title screen. Any confirm key or button skips the intro
reveal. Up/down (or the mouse) chooses Continue, New Journey, Load Game,
Settings, Controls, or Quit; Enter/A or a left click selects, and Escape/B
backs out. Continue resumes the most recent save and is disabled when there
is none. New Journey asks for a difficulty (Story, Standard, or Veteran)
before starting; difficulty can be changed later from Settings. `H`
(controller: Home) cycles the accessibility presentation on the title too.
After 30 seconds without input the title plays a short attract demo of
exploration, a battle, and a story scene; any key, button, or click returns
to the title. Launch with `--skip-title` to go straight to play.

## Mouse

Terminals that report mouse events can drive every menu: the wheel moves the
selection, a left click confirms, and a right click cancels or backs out. On
the title screen, hovering a row selects it and clicking activates it. In the
field, left click interacts and right click opens the system menu.

## Controller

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

## Keyboard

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
  pauses, and Escape or `I` opens the battle settings menu and stops the
  gauges. Escape again resumes the same action. Use `[`/`]` for battle speed
  and `,`/`.` for message speed. Press Backspace to have ready allies attempt
  withdrawal. The controller keeps B for withdrawal.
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

## Remapping

Edit `controls.cfg` to replace defaults for any semantic action. Keyboard
values use names such as `UP`, `ENTER`, or `CTRL+Q`. Ctrl+C is ignored even
if an older file mapped it to Quit. Controller values use
button numbers such as `B0` and signed axes such as `A1-`. Repeat delay,
repeat interval, and analog dead zone are configurable in the same file.
The runtime validates the version and retains essential navigation, confirm,
cancel, and menu bindings. Launch with `--controls FILE` to require a custom
mapping, or use `--controls-check FILE` for a headless validation.

The terminal must support Kitty graphics for interactive play. Every automated
test is headless.
