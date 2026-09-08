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

The candidate integrates twelve painted enemy visual identities with three
poses each, eight elemental effect families with six authored frames each,
the Mallow & Steel shop, the Crowned Wyrm's original master backdrop, and a
new Crown Unbound plate with two physical roads. Crown Unbound stages all four
party members and Cairn, with the original event and save semantics.

Painted scenes stream through one field slot and one battle/story slot.
Enemy silhouettes are measured at load time. The graphics audit visits and
evicts the scene registry, checks reload identity and bounds peak image
residency to 128 MiB. The layout test renders 320 combinations of formations,
party rows, ordinary/boss encounters and display sizes, verifies actor bounds,
and checks that rendering leaves game state unchanged. Map-edge checks cover
both canvases, including scripted camera offsets.

The normal, strict Clang and ASan/UBSan suites each pass all 229 Python tests
and the headless gameplay/rendering checks. Shared-library tests and the source
publication audit also pass. Peak graphics residency is 59,374,496 bytes.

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
