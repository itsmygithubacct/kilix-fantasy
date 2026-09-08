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
with 153 scenes and 765 captures: 21 painted field variants, all 60 battle
stages, 44 story pages, sixteen party-group views and twelve NPC placements.
It includes search,
an enlarged image viewer and accessibility variants, and links to the original
scene/video review when both galleries are present. Story and enemy
placeholders remain visible in these captures.

The candidate integrates twelve painted enemy visual identities with three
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
shared scale, so seated and kneeling bodies remain proportionate. Twelve NPC
identities also have complete painted sheets, bringing the atlas to 28 rows
and 672 poses. Forty NPC identities still await painted sheets.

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
and checks that rendering leaves game state unchanged. Map-edge checks cover
both canvases, including scripted camera offsets.

The first twelve painted NPCs pass the normal and strict Clang suites,
including 236 Python tests and the headless gameplay/rendering checks.
The pose importer checks movement preservation, seated scale and complete
drawings across sheet gutters. Shared-link and source provenance audits
also pass. Peak graphics residency is 74,096,640 bytes, within 128 MiB.
The preceding battle-cast runtime passed ASan/UBSan; qualification of this
NPC checkpoint is still in progress.

The release policy uses owner review (`reviewers_min = 1`), as the painted
contract specifies. Blind recognition percentages are not applicable to that
review. Painted masters can enter the candidate state after technical checks;
approval still requires the owner's in-context review. Legacy palette-limited
reductions retain their scaffold classification. The old `KF-SNES-*` coverage
rows remain an unfinished historical baseline and do not establish painted
presentation parity.

The full campaign's art rollout, remaining actor poses and NPC identities,
cinematic polish, owner review, external playtests, physical-device observations
and literal 24-hour soak are outstanding. `make package` remains gated on
approved graphics. A logical soak replay is not evidence of elapsed 24-hour
qualification. No release or presentation parity is claimed by this candidate.
