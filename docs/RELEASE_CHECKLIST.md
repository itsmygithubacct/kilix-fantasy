# Release qualification checklist

Kilix Fantasy separates deterministic production checks from evidence that
must be gathered on a real release device for a real duration. A release is
qualified only when both groups below pass for the exact package checksum.

## Presentation profile: Phase V1 (release currently blocked)

The SNES presentation profile is in Phase V1 and is not complete. No release
can be qualified from this tree, and that is intentional:

- `make package` depends on `test-graphics-approval`, which runs
  `tools/validate_native_graphics.py --release`. That gate is release
  blocking and **currently fails by design**:

  ```
  RELEASE-BLOCKED native-graphics unapproved-default-profile=79 of=79 required-state=approved
  ```

  All 79 graphics records are `scaffold` (68) or `concept` (11). There are no
  `candidate` and no `approved` records, and
  `assets/graphics/manifest.json` keeps `visual_approval.human_approved` at
  `false`. The gate clears only when a human approves the assets; passing
  `make test-graphics` is technical validation and is explicitly not
  approval.
- The presentation requirement report stays at 0 done / 45 partial /
  18 missing (`make test-profiles`), and `content/rules.json` keeps
  `presentation.parity_claim` at `not-achieved`. Do not move a `KF-SNES-*`
  row to done to unblock a release.
- To prepare a review, run `./kilix-fantasy --proving-slice-capture <dir>`.
  It writes 62 deterministic candidate stills over the twelve Section 19
  golden scenes plus a `candidates.json` index. Hand those to reviewers; do
  not copy any `observed_crc32` into `content/render-goldens.json`, whose
  twelve rows must stay `candidate` with no checksum until approval.
- The blind five-reviewer recognition gate (spec 20.2) has not been run. Until
  it has, treat every claim of presentation parity in this repository as
  unproven.

## Automated production audit

Run:

```sh
make
mkdir -p build/production-test
./kilix-fantasy --production-test "$PWD/build/production-test"
./kilix-fantasy --soak-test
```

The production audit starts with empty XDG and HOME layouts and verifies:

- creation of the private `kilix-fantasy` user-data directory with mode 0700;
- mode-0600 saves and `session.log`, with relative and symlinked roots
  rejected;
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

## Literal 24-hour qualification

The deterministic workload does not replace a wall-clock soak. Run this
against the exact candidate binary:

```sh
python3 tools/run_soak.py \
  --binary ./kilix-fantasy \
  --qualification \
  --duration-seconds 86400 \
  --report build/soak-24h.json
```

The runner atomically checkpoints its report after every completed worker.
Only an uninterrupted qualification run lasting at least 86,400 seconds sets
`qualified` to `true`. Preserve the report beside the candidate archive and
its SHA-256 checksum; do not commit generated reports.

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
