# Journal quorum and power-cut recovery audit ? 2026-12-29

## Scope and evidence boundary

This audit covers the C99 journal, simulator power-cut model, and persistent relocation recovery on
the challenge branch at baseline 4cc430b. All evidence below is host simulation, not a physical
power interruption on the STM32/FRAM/NOR hardware.

## Defects established

1. Generation reuse after an interrupted commit. A cut can leave one valid newer record in one
   slot while two replicas retain the older quorum. Allocating the next generation from only the
   quorum winner reuses the orphan sequence with different content. The three replicas can then
   hold three distinct valid records with one vote each.
2. Quorum loss on a second interruption. Sequence allocation alone does not fix the full failure.
   After a prior cut, only two replicas may hold the committed generation. Writing the next
   generation to the first replica overwrites one of those two copies before the lagging third
   replica is repaired. A second cut can leave one vote for each of three generations.
3. Boot-cut test blind spot. The simulator reset hook cleared the armed countdown and per-runtime
   counter. Arming before cold boot therefore did not test boot-time recovery. The old anti-bricking
   test also asserted boot/telemetry but did not verify authoritative payload bytes.

## Implemented correction

- The commit path reuses the replica states collected during quorum loading. It determines the
  newest valid generation across all six slots (the newest valid slot in each two-slot replica is
  sufficient), using wrap-safe serial arithmetic. Half-range/cyclic ambiguity is rejected.
- Before publishing a new generation, each divergent replica is restored to the current quorum
  record and read back. A lagging replica is written through its inactive slot. A newer unquorate
  record is replaced in its own slot, preserving the committed copy where it exists. The next
  generation is published only after all three replicas are aligned.
- The normal steady-state path performs no repair writes and reuses the single six-slot read pass;
  repair writes occur only when replicas diverge.
- The simulator supports an explicitly armed one-reset-surviving power cut and a monotonic cut
  counter that remains observable across simulated reboots.

## Regression evidence

Strict C99 flags: -std=c99 -O2 -Wall -Wextra -Werror -pedantic -Wshadow -Wconversion.

- C99 core suite: 40 passed, 0 failed.
- Repeated journal commit matrix: all 9 combinations of first/second commit countdown positions 1–3
  pass, including cuts during quorum repair; a later commit succeeds and the quorum remains readable.
- Data-safe relocation campaign: 16 initial persistent-operation boundaries, 131 boot-recovery
  interruptions, 147 cases. It checks journal quorum, source preservation before publication,
  exact post-reboot payload equality with the trusted backup, stored CRC, mapping invariants, and
  telemetry availability.
- Full automated runner: 12 passed, 0 failed, 1 skipped. H-03 is explicitly skipped because its
  checker reported partial coverage.

## Limitations

- No physical brownout/power-cut test was performed on the STM32L432KC, W25Q16RV or MB85RS64T.
- The campaign validates the simulator persistent-operation model; it does not prove real-device
  brownout behaviour, SPI bus recovery, MCU reset timing, or hardware watchdog interactions.
- ARM target CI (run 52473076238) passes: NUCLEO-L432KC ELF linked; target structures are 304/320 B and 176/192 B; .text is 15,340 B, .bss 164 B, and .golden_core 80 B. Static stack-chain analysis reports 3,828 B worst-case against an 8,192 B reserved stack (4,364 B margin). This is static analysis only; runtime stack-watermark measurement remains a hardware task.


## Post-push target and workflow verification

- Challenge validation run: 52473076238 — success.
- ARM target build and static stack-chain check: success. The explicit noinline annotation keeps read_replica visible to the compiler's .su stack-usage output; the checker now accounts for it.
- Local Lab workflow run: 52473076277 — success after replacing actions/checkout@v4 with the repository's SHA-256 object-format checkout sequence.
- Static target analysis is not a substitute for a runtime stack-watermark measurement, physical power interruption, or peripheral bring-up on the NUCLEO-L432KC carrier.
