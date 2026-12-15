# Runtime performance contract

Kilix Fantasy uses a fixed 60 Hz simulation clock and a software renderer.
`--performance-test` exercises the largest supported runtime workloads while
keeping its golden report independent of host timing.

## Workload

The audit covers:

- a four-member party and three enemies, with the 64-effect resolution limit
  and the complete 16-entry circular battle log;
- simultaneous party attack, enemy attack, spell, and flash presentation;
- an authored event scene populated to the four-actor event capacity;
- a Manyroad overworld frame and all eleven native cinematics;
- one second of battle simulation rendered at 15, 30, 60, and 120 Hz; and
- a 480x270 low-resource route using reduced motion, disabled flashes and
  encounters, 1x display scale, text-only cues, and muted audio buses.

Every scheduled render is bracketed by canonical version-12 save encoding.
The before/after payloads must be byte-identical, and the state after 60
simulation ticks must match at all four render rates. The 225 scheduled frame
hashes, fourteen scene hashes, state digests, capacities, and memory totals
feed a deterministic 128-byte report. Technical render checksums track the
installed candidate; they do not record visual approval or freeze the separate
presentation golden ledger.

## Budgets

The runtime enforces intentionally conservative ceilings:

| Resource | Ceiling |
|---|---:|
| Decoded native graphics | 134,217,728 bytes |
| Graphics and framebuffer initialization | 10 seconds |
| Any audited effect batch or rendered frame | 2 seconds |
| Complete performance audit | 60 seconds |

The current peak decoded graphics footprint is 108,325,632 bytes. The runtime
owns eight actor, effect, environment and interface atlases and bounded streaming
slots for one painted field and one painted battle or story plate. Retiring the
sixty legacy backdrop reductions removed 9,338,880 decoded bytes. Those
reductions, the four retired character, enemy and portrait banks and packaged cinematic
composition derivatives are not decoded. A low-resource framebuffer
uses 518,400 bytes; the standard 960x540 audit framebuffer uses
2,073,600 bytes. Elapsed measurements decide pass/fail but are omitted from the
golden report so ordinary host scheduling does not create checksum drift.

These are release-blocking runaway-work ceilings, not a claim that every host
has identical frame latency. Platform qualification and long-duration soak
coverage remain separate release-checklist work.

## Running the audit

```sh
make
./kilix-fantasy --performance-test
```

`make test`, `make release-gate`, and the extracted-package runtime suite all
run the same mode. Contract validation also rejects changes to the tested
rates, capacities, low-resource settings, or ceilings unless the public rules
manifest and runtime constants move together.

Run timing checks without competing CPU-intensive jobs. Budget failures report
the measured duration and configured limit in nanoseconds. Retain a failed run
when repeating it under quieter conditions; scheduling contention can affect
wall-clock acceptance even when the deterministic render report is unchanged.
