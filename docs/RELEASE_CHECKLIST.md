# Release qualification checklist

Kilix Fantasy separates deterministic production checks from evidence that
must be gathered on a real release device for a real duration. A release is
qualified only when both groups below pass for the exact package checksum.

## Painted presentation and visual approval

The active profile uses a 480×270 painted canvas and a 384×216 large-text
layout. The old 16-bit parity rows are retained historical requirements; they
are not the current art direction or a claim of presentation parity.

- Run `make status` for the current asset and requirement inventory. Counts
  come from the manifests rather than a duplicate checklist snapshot.
- `make package` runs `tools/validate_native_graphics.py --release` and remains
  blocked while runtime-loaded default-profile records lack checksum-bound
  visual approval. Retired atlases, legacy backdrop reductions and composition
  references keep their provenance checks and actual authoring states.
  Ordinary graphics tests establish technical validity, not visual quality.
- The owner has authorized assistant visual review. Review records identify
  the reviewer kind, inspected scenes and exact asset checksum. Assistant
  approval must never set `human_approved` to true. A changed asset invalidates
  its previous approval and must be reviewed again.
- Review the authored-scale silhouettes, materials and values, animation
  anchors where applicable, staging, grayscale readability, accessibility,
  cross-mode consistency, and source originality. Record visible defects as
  remaining work. The retired blind five-reviewer gate does not apply.
- `make review`, `make review-campaign` and `make review-details` prepare in-context evidence. The
  [presentation report](../PRESENTATION.md) explains their coverage. Preserve
  the captures outside `build/` before any clean-build target removes them.
- The separate twelve-scene ledger in `content/render-goldens.json` only
  freezes scenes after visual approval. Approving a backdrop is not approval
  of every actor, animation, interface, or scene that uses it.

The [October review](../assets/graphics/reviews/2026-10-21.json) and
[December cast review](../assets/graphics/reviews/2026-12-03.json) precede
the [remaining runtime decisions](../assets/graphics/reviews/2026-12-14.json).
The reviewer was the owner-authorized assistant. `make test-render-goldens`
checks all twelve reviewed stills including accessibility variants. The
ledger distinguishes the four scenes that also need evidence of interaction,
motion or sound. Human play, release devices and the literal soak have their
own acceptance criteria below.

## Automated production audit

Run:

```sh
make
mkdir -p -m 700 build/production-test
./kilix-fantasy --production-test "$PWD/build/production-test"
./kilix-fantasy --soak-test
```

The production audit starts with empty XDG and HOME layouts and verifies:

- creation of the private `kilix-fantasy` user-data directory with mode 0700;
- mode-0600 saves and `session.log` accessible through a trusted linked data home
- rejection of relative roots, untrusted targets and links below the data home
- autosave rotation followed by a separately terminated process, current-save
  corruption, recovery fallback, and automatic healing;
- a 16 KiB diagnostic log containing only ordered event/status records,
  including deterministic capacity rotation and no user paths;
- both `XDG_DATA_HOME` and HOME fallback layouts.

The extracted-package suite repeats the audit while the installation tree is
read-only and its user-data tree is independently writable. The one-hour soak
smoke runs a complete campaign replay, sustained ordinary battle simulation,
periodic state validation, and a byte-identical version-12 save checkpoint.

For the larger deterministic workload, run:

```sh
./kilix-fantasy --soak-qualification-test
```

That command completes 24 campaign replays and 24 logical hours of ordinary
battle simulation in one process. Every logical hour must contain world and
battle activity and end with a canonical save round trip.

## 12-hour stability check

Run the extracted candidate binary for at least 12 uninterrupted hours
(43,200 seconds). Each cycle still simulates 24 hours of gameplay. The
runner measures elapsed time across successful cycles in a single run.

```sh
python3 tools/run_soak.py \
  --binary ./kilix-fantasy \
  --qualification \
  --duration-seconds 43200 \
  --report build/soak-12h.json
```

Check that the report shows `status` as `passed`, `qualified` as `true`
and a binary SHA-256 matching the extracted executable. Keep the report
beside the candidate archive and its checksum. Leave generated reports
out of version control.

For a longer run, a checkpoint written after a successful cycle at or
beyond 43,200 seconds also establishes the 12-hour result. Preserve that
checkpoint unchanged and record the shorter assessment separately. Verify
the same executable checksum and continuous elapsed time. Never add times
from separate runs. A different executable requires a fresh check.

## Release-device pass

Use a freshly extracted archive rather than a developer checkout:

1. Verify `SHA256SUMS` and the package manifest, then leave the extracted tree
   read-only.
2. Launch from that tree with an empty user-data directory.
3. Confirm Kitty graphics negotiation at the minimum 640x400 terminal size,
   resize through the supported range, and play through field, menu,
   cinematic, and battle screens.
4. Complete the semantic keyboard walk and a controller walk, including
   prompt switching, held-direction repeat, disconnect/reconnect, and
   focus-loss release.
5. Confirm music, effects, and ambience buses, device loss/recovery, clean
   shutdown, and relaunch.
6. During an active campaign, terminate the process after an autosave, corrupt
   only the current autosave, relaunch, and confirm the prior recovery entry
   loads and heals the current entry.
7. Confirm saves and `session.log` appear only in the platform user-data
   directory and that gameplay never needs write access to the install tree.

Record the archive checksum, OS and architecture, terminal implementation,
display sizes, controller class, audio device class, start/end times, and
pass/fail result. Do not include usernames, home paths, hostnames, or other
identity data. Any failure invalidates the candidate until fixed and rerun.
