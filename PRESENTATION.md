# Painted presentation candidate

The current direction uses a 480×270 canvas, a 180-pixel battlefield and a
384×216 large-text layout. Environment masters and painted actors are sampled at framebuffer
resolution. Small actor silhouettes average their source pixels with alpha
coverage, including in mirrored formations and menu thumbnails. Painted battle actors use 92-pixel cells; field actors remain
24 pixels tall against the existing 16-pixel map topology. The variable-width
text face and compact blue windows retain the game's established UI grammar.

`make review` (Pillow and FFmpeg required) creates `build/review/index.html`.
Its twelve scenes include
normal, enlarged, grayscale and accessibility captures. The review JSON records
the exact executable, asset manifest and image checksums. Two videos show
scripted gameplay and Crown Unbound at normal speed with the game's audio.
It does not alter
the golden ledger or record visual approval.

`make review-campaign` creates a separate `build/campaign-review/index.html`
with 600 scenes and 3,000 captures: 53 painted field variants, all 60 battle
stages, 44 story pages, sixteen party-group views, 52 NPC placements and
375 enemy views covering all 125 identities in three poses.
It includes search,
an enlarged image viewer and accessibility variants, and links to the original
scene/video review when both galleries are present. Some story environments
still use their earlier composition layers.

The corrected Lantern Cut Rescue, Tideward Witness, Skyward Revision and Pale Orchard Reunion
use original painted scene masters with water, full-sized vehicle decks and
branching orchard trees. Their distinct cast members stand within declared
floor areas; the staging compiler rejects feet or movement tracks outside
those areas. The large-text layout fits the complete scene above its dialogue
panel. Missing required atlas banks or battle-stage bindings stop startup;
unreadable battle or story plates fail rendering. Actor/enemy draw paths no longer
synthesize geometric figures.

Lantern Cut now takes place on an outdoor stone bridge landing, with blue survey
markers and a cable winch. Quoin appears on every page alongside Arden, Mira,
Sol and Tamsin; his kneeling, working and speaking poses follow the dialogue.
Lumen Village has quieter limestone paving while retaining its courtyard routes,
storefronts and continuous perimeter. Distant route cues are smaller, with
nearby cues enlarged so the player can still find interactions.

Overprint and Manyroad Rootglass Hollow and all three versions of its ten
side chambers share one streamed material sheet. A painted floor runs under
connected shale, root and crystal ledges fitted to the collision rows. The
prop pass places the chest, lever, gate, arch, waystone and hazard at their
interaction cells. Completed doors and treasures clear with the game state.
The Crowned Hollow has a dedicated revised painting with lamp-lit walls,
interwoven roots and clear slate corridors.

Across the 97 zones and three worlds, 238 field layouts still use the
16-pixel environment atlas and its rule-selected ground, decoration, wall
and weather cells. These are Manyroad Lumen Village, the two later worlds
of zones 3–16 and Mallow & Steel, and all worlds of minor interiors 28–96.
Other runtime drawing includes the map padding, contact shadows, interaction
cues, camera transitions, combat gauges and numerals, window frames and
font glyphs. Battle floors and story settings stream painted images. Spells
use the painted effects bank with an icon and primitive fallback for a
missing effect. Cinematic route lines, map nodes and beams are still drawn
over painted stages in Overprint World Shift, Manyroad Overview, Rootward
Consent, Last Atlas Confrontation and Lumen Crossroads Ending.

The Crowned Verdant March painting now uses quieter meadow texture. Its lower
ridge leaves the center standing position clear, and the pond shores meet the
field's contact positions without covering the lower-left route. Both the
proving scene and center-field fixture were reviewed in four display variants.
The skiff now sits on the landing. The separate vehicle captures show the
leader approaching the dock and taking the helm.

Overprinted March now shows the deep ponds and exposed-root terrain declared
by its campaign map. Quieter meadow detail leaves the leader readable, and
the revised pond shores keep water contacts wet and neighboring walking
contacts dry. The static painting passed all four display reviews plus
parked and boarded checks at the lower water row. The current vehicle review
covers the new sprites at their original scale.

Manyroad March retains its warmer meadow palette with a restored stepped
deep-water channel and both exposed-root patches. Its low central ridge and
southern boundary leave standing positions clear. The painting is approved
in normal, grayscale, large-text and high-contrast views; field movement and
interaction review remains open.

The unchanged Lantern Cut and Meridian Commons field paintings also passed
static source/contact and four-display review. Sky Archive's revised shelves,
reading stands and low southern balustrade now clear the standing contacts.
Four display views and eight additional standing positions support its static
approval. Mallow & Steel's revised counters, side fixtures and southern wall
also clear the standing contacts. Its painting passed eight display views and
ten additional standing positions. Mallow now has an explicit service-actor
binding; entry, approach, collision, purchase and return to exploration pass
runtime checks. Automatic outdoor weather no longer appears inside rooms,
and Sky Archive was rechecked after that change. Whole-scene animation review
remains open. Orrery Reach now represents both raised enclosures, including the
right-hand gap. Compact fixtures and a lower southern railing leave standing
contacts clear; four display variants and fourteen extra positions support its
static approval. Last Atlas's low rubble barrier now covers its six raised
terrain cells. Its wall offsets and shorter southern boundary also clear the
walking contacts; four display variants and fifteen additional positions
support its static approval. These paintings retain separate movement and
whole-scene review requirements.

To review every registered painted field and its world variants:

```sh
./kilix-fantasy --field-presentation-capture build/field-captures
python3 tools/build_game_review.py --campaign \
  --captures build/field-captures --output build/field-review
```

The command writes all five display variants and fails if a declared painting
cannot load. It uses the same field positions as the full campaign gallery.

Check a painting against the field's collision cells and standing contacts:

```sh
python3 tools/build_field_contact_review.py --asset painted.field.z00.w0 \
  --output build/field-contacts/crowned.png
```

The PNG marks land contacts in green, shallow and deep water in cyan,
mountains in amber and blocked cells in red; its JSON records the source
checksum, terrain and exact coordinates. Use
`--preview path/to/revision.png` to inspect an uninstalled revision. Contacts
use each cell's bottom edge, matching the renderer. Inspect the dots against
the artwork, then check the game captures; the overlay grants no approval.

For a focused cinematic review, capture one scene by its semantic ID. This
produces every dialogue page and all five display variants, using the same
gallery format as the full campaign capture:

```sh
./kilix-fantasy --cinematic-presentation-capture \
  cin.lantern-cut-rescue build/lantern-captures
python3 tools/build_game_review.py --campaign \
  --captures build/lantern-captures --output build/lantern-review \
  --cinematic-motion cin.lantern-cut-rescue
```

For one battle stage, pass its backdrop ID without the `painted.` prefix:

```sh
./kilix-fantasy --battle-presentation-capture \
  battle-region.lantern-manyroad build/lantern-battle-captures
python3 tools/build_game_review.py --campaign \
  --captures build/lantern-battle-captures --output build/lantern-battle-review
```

This uses the same settled encounter and five display variants as the full
catalog. Capture into a separate directory for each stage.

To review the four party groups in ready, action, critical and victory states:

```sh
./kilix-fantasy --cast-presentation-capture build/cast-captures
python3 tools/build_game_review.py --campaign \
  --captures build/cast-captures --output build/cast-review
```

This writes sixteen scenes and eighty captures using the same fixtures as the
full campaign gallery. Pose-sheet and motion review remain separate checks.

The full creature review at `build/painted-enemy-review/index.html` includes all
600 scenes plus three cinematic videos with game audio. To rebuild it:

```sh
./kilix-fantasy --campaign-presentation-capture build/painted-enemy-captures
python3 tools/build_game_review.py --campaign \
  --captures build/painted-enemy-captures --output build/painted-enemy-review \
  --cinematic-motion cin.tideward-witness \
  --cinematic-motion cin.skyward-revision \
  --cinematic-motion cin.pale-orchard-reunion
```

The retained 1536×1024 masters produce 1536×576 runtime plates through the
recorded crop `[0, 224, 1536, 800]`. PNG and PPM pixels match those crops
exactly. Source prompts and hashes remain in the source registry.

The candidate integrates all 125 painted enemy visual identities with three
poses each, eight elemental effect families with six authored frames each,
the Mallow & Steel shop, the revised Crowned Wyrm arena, and a
new Crown Unbound plate with two physical roads. Crown Unbound stages all four
party members and Cairn, with the original event and save semantics.
All sixteen battle identities now have twelve distinct painted poses.
Original masters, generation prompts and deterministic row derivations are
retained; the first four battle rows keep their preceding pixels. Nine later
rows were repacked at empty gutters after pose review found fragments of
neighboring weapons and effects. The corrected 88 poses retain whole drawings;
all seven other rows remain pixel-identical. Per-row column cuts, alpha
thresholds and shared scales are recorded for reproducibility. The atlas
passed owner-authorized assistant review of all 192 poses, the recorded
party-group views and field/battle identity comparisons. This asset approval
does not establish complete action timing or approve whole scenes.
The remaining
battle stages now use their existing full-resolution masters, and twelve
previously unused field masters are bound to their matching map variants.
The same sixteen identities now have all 24 painted field poses. Fifteen new
eight-gesture sheets replace the previous idle copies while preserving every
existing movement pixel and Arden's complete row. Gesture packing keeps a
shared scale, so seated and kneeling bodies remain proportionate. All 52 NPC
identities now have complete painted sheets, bringing the atlas to 68 rows
and 1,632 poses. The final NPC wave preserves the preceding 28 rows byte for
byte. Startup requires the complete field and battle cast atlases.

The enemy bank includes 100 ordinary creatures, 24 boss visuals and an
authored missing-identity sprite. Original Wyrm pixels remain unchanged, and
Neral Quoin uses his painted battle cast identity when encountered as an
opponent. The other creatures have separately authored idle, attack and
defeated drawings. Their importer finds empty source gutters, checks alpha
integrity and preserves one body scale across each triplet. The complete
3060×2800 atlas uses 204×112 cells, with five identities per row. All original
masters, selected corrections and prompts are retained under
`assets/graphics/source/painted/enemies/`; per-identity derivations are in the
graphics manifest. Legacy character, battle-party and enemy atlases are no
longer loaded or used as fallbacks.

`make test-painted-enemy-sources` reconstructs every enemy pose from the
retained masters and compares it with the installed atlas. It also runs as
part of `make authoring-gate`. This authoring
audit requires the imagegen skill's chroma-key utility, Pillow, NumPy and
SciPy. The ordinary graphics tests validate the complete installed sprite bank
and source inventory without the image-authoring toolchain.

The two Neral Quoin enemy triplets (identities 30 and 114) use row 14 from the
cast at revision `3602996f29`, before the party repaint. The exact intermediate
is retained as `tools/derivations/<via_atlas_sha256>.png` for offline source
audits. The checker verifies both the current battle atlas and the recorded
intermediate against their own manifest digests. Only the current cast and
the finished enemy bank are loaded by the game.

Complete NPC masters use a 4×6 layout with at least 222 pixels per source cell.
The importer separates drawings at empty gutters, retains soft alpha and uses
one scale per identity. The child and elder keep their smaller body heights.
Original sheets, walking corrections and their prompts remain in the source
registry. For example, this rederives and compares all of the child's poses:

```sh
python3 tools/painted_cast_pipeline.py lumen-child \
  assets/graphics/source/painted/lumen-child-field-sheet.png \
  --field-complete --body-height 68 --min-coverage 0.95 \
  --out build/cast-check --check
```

Painted scenes stream through one field slot and one battle/story slot. All
sixty battle settings use paintings; the old reductions remain authoring
artifacts. Scenes without a dedicated story painting use their declared
painted battle setting, while unreadable bound paintings report failure.
Enemy silhouettes are measured at load time. The graphics audit visits and
evicts the scene registry, checks reload identity and bounds peak image
residency to 128 MiB. The layout test renders 320 combinations of formations,
party rows, ordinary/boss encounters and display sizes, verifies actor bounds,
and checks that rendering leaves game state unchanged. An additional 1,670
checks cover all 167 encounters in every formation and both canvases. In pincer
battles, the enemy group occupies the center and clears both party flanks.
Map-edge checks cover both canvases, including scripted camera offsets.

For current validation, run `make test`, `make test-clang`, and `make sanitize`.
The graphics audit measures cache residency; the layout audit checks formations
and state purity. `make test-painted-enemy-sources` separately reconstructs all
375 enemy poses from the retained source masters. These commands verify the
candidate technically and must not be reported as visual approval.

The owner has authorized the assistant's visual review as sufficient approval.
The reviewer still inspects each approved asset in context, in grayscale and in
the accessibility layouts, and records its exact checksum and scene coverage.
Assistant review is identified explicitly and never reported as human
observation. The completion-pass decisions and remaining visual defects are in
[the October review](assets/graphics/reviews/2026-10-21.json). The revised battle cast and Crowned Hollow plate have a [December review](assets/graphics/reviews/2026-12-03.json).

All sixty battle backgrounds passed review in normal, large-text, grayscale
and high-contrast views after corrections to thirty-three plates. Wider
foreground terraces remove drops, water and props beneath the cast; quieter
detail separates fighters from the Meridian, Constellation and Canopy scenes.
Enlarged contact-area crops also cover the left flank of back attacks and both
pincer flanks. Earlier missed defects and withdrawn approvals remain in the
review history alongside the corrected captures and image hashes.

The party now occupies a shallower diagonal across ground rows 134–176.
Wider horizontal spacing and a smaller combat-row offset keep all four faces
visible when front and back rows alternate. The layout audit checks that
resting neighbors retain face space for every row combination, in addition to
its existing bounds and state-purity checks.
The Verdant plates passed the visual
review and a source audit verified that their pixels are exact full-color
crops of the retained painted master. Their crop coordinates are recorded and
tested, correcting a stale reduction classification. The same audit confirmed
full-color source pixels in seven field plates. Each painting's approval state
is tracked separately in the manifest.
These decisions and their inspected capture hashes remain separate from
whole-scene and animated-actor approval.

Painted masters can enter the candidate state after technical checks; their
approval requires the visual review above. Legacy palette-limited reductions
retain their scaffold classification. The old `KF-CLASSIC-*` coverage rows remain
an unfinished historical baseline and do not establish painted presentation
parity. Use `make status` for the live inventory instead of a copied asset count.

## Runtime artwork and scene checks

The [remaining runtime review](assets/graphics/reviews/2026-12-14.json) binds
eighteen decisions to their source assets and reviewed frames. It includes
the seven Crowned fields that now draw their channels and banks from the
world map. The leader and the other residents keep separate silhouettes
in Lumen. Boarding uses the same world and location checks as rendering.
The four native sheets retain their original grids. Field dialogue draws
the speaker directly, so the legacy portrait sheet no longer takes a cache
slot.

Run `make review-details` to regenerate `build/detail-captures/candidates.json`
and its frames. The 109 scenes cover three title phases, two poses on each
side of boarding for four vehicles, five camera positions in eleven fields
and 35 representative tile layouts. Each scene has five display variants.
The capture commands write unapproved evidence. Only a separate review can
update the manifest or the scene ledger.

`make test-render-goldens` verifies all 62 frames of the twelve approved
stills. The fingerprint is the first eight hexadecimal digits of SHA-256.
Feed the ASCII domain `kilix-fantasy-scene-v1`, ID and scene name, each
terminated by a zero byte. For each variant in ascending name order, feed
its name and `widthxheight` with the same terminators, then the exact RGB
triples in row order. Both the reduced-flash view and the completed dialogue
line are included where applicable. Changes require a new visual review.

The visual ledger covers stills. Four broader checks remain partial for
moving occlusion, strike and spell timing, sound or battle-to-story continuity.
The [qualification checklist](docs/RELEASE_CHECKLIST.md) also requires
human play, release-device observations and an uninterrupted 12-hour soak.
