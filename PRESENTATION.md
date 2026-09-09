# Painted presentation candidate

The current direction uses a 480×270 canvas, a 180-pixel battlefield and a
384×216 large-text layout. Environment masters are sampled at framebuffer
resolution. Painted battle actors use 92-pixel cells; field actors remain
24 pixels tall against the existing 16-pixel map topology. The variable-width
text face and compact blue windows retain the game's established UI grammar.

`make review` (Pillow and FFmpeg required) creates `build/review/index.html`.
Its twelve scenes include
normal, enlarged, grayscale and accessibility captures. The review JSON records
the exact executable, asset manifest and image checksums. Two videos show
scripted gameplay and Crown Unbound at normal speed with the game's audio.
It does not alter
the golden ledger or record human approval.

`make review-campaign` creates a separate `build/campaign-review/index.html`
with 568 scenes and 2,840 captures: 21 painted field variants, all 60 battle
stages, 44 story pages, sixteen party-group views, 52 NPC placements and
375 enemy views covering all 125 identities in three poses.
It includes search,
an enlarged image viewer and accessibility variants, and links to the original
scene/video review when both galleries are present. Some story environments
still use their earlier composition layers.

The corrected Tideward Witness, Skyward Revision and Pale Orchard Reunion
use original painted scene masters with water, full-sized vehicle decks and
branching orchard trees. Their distinct cast members stand within declared
floor areas; the staging compiler rejects feet or movement tracks outside
those areas. The large-text layout fits the complete scene above its dialogue
panel. Missing required graphics stop startup, and actor/enemy draw paths no
longer synthesize geometric figures.

The full creature review at `build/painted-enemy-review/index.html` includes all
568 scenes plus three cinematic videos with game audio. To rebuild it:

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
the Mallow & Steel shop, the Crowned Wyrm's original master backdrop, and a
new Crown Unbound plate with two physical roads. Crown Unbound stages all four
party members and Cairn, with the original event and save semantics.
All sixteen battle identities now have twelve distinct painted poses.
Original masters, generation prompts and deterministic row derivations are
retained; the first four battle rows keep their preceding pixels. The remaining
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
and source inventory; they do not require the image-authoring toolchain.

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

Painted scenes stream through one field slot and one battle/story slot.
Enemy silhouettes are measured at load time. The graphics audit visits and
evicts the scene registry, checks reload identity and bounds peak image
residency to 128 MiB. The layout test renders 320 combinations of formations,
party rows, ordinary/boss encounters and display sizes, verifies actor bounds,
and checks that rendering leaves game state unchanged. An additional 1,670
checks cover all 167 encounters in every formation and both canvases. In pincer
battles, the enemy group occupies the center and clears both party flanks.
Map-edge checks cover both canvases, including scripted camera offsets.

The complete painted cast and enemy bank pass the normal, strict Clang and
ASan/UBSan suites, including 243 Python tests and the headless gameplay/rendering
checks.
The preceding cinematic checkpoint also passes sanitized capture of all five
Orchard motion pages and invalid cinematic ID rejection.
The pose importer checks movement preservation, seated scale and complete
drawings across sheet gutters. The enemy audit reconstructs all 375 poses from
their pinned source masters and verifies exact pixels, pose boundaries and
body scale. Shared-link and source provenance audits also pass. Peak graphics
residency is 118,355,712 bytes, within 128 MiB. The Firefox review's 2,840 PNG
hashes, three video streams and 1,722 local links and anchors are verified.

The release policy uses owner review (`reviewers_min = 1`), as the painted
contract specifies. Blind recognition percentages are not applicable to that
review. Painted masters can enter the candidate state after technical checks;
approval still requires the owner's in-context review. Legacy palette-limited
reductions retain their scaffold classification. The old `KF-SNES-*` coverage
rows remain an unfinished historical baseline and do not establish painted
presentation parity.

The remaining field environments, portraits, interface and vehicle polish,
cinematic polish, owner review, external playtests, physical-device observations
and literal 24-hour soak are outstanding. `make package` remains gated on
approved graphics. A logical soak replay is not evidence of elapsed 24-hour
qualification. No release or presentation parity is claimed by this candidate.
