# Progress-gated watchdog policy — implementation and evidence record

**Date:** 2026-12-29  
**Scope:** firmware health-cycle gate on the `challenge` branch  
**Evidence class:** host policy tests plus cross-compiled target build; physical watchdog timing remains unvalidated.

## Problem

A watchdog heartbeat that is serviced whenever the engine returns `AEGIS_ERR_RECOVERY_PENDING` can mask a software livelock. A repeated pending return is not proof that the recovery transaction advanced. The prior policy checked only the return code and system state.

## Implemented gate

The firmware snapshots `aegis_fault_map_t` immediately before `aegis_engine_tick()`. For a pending result, WDI is serviced only when the post-tick logical recovery map differs in at least one meaningful field:

- system recovery state;
- block health state, per-block failure count, or persistent erase-intent count;
- task active/backup mapping, task mode, expected CRC, priority/identity, or version.

Journal sequence, record CRC and padding are deliberately excluded. Incrementing a journal sequence or rewriting an identical record is not sufficient evidence of useful progress.

Policy by return code:

| Engine result | WDI policy |
|---|---|
| `AEGIS_OK`, not crashed | Service |
| `AEGIS_ERR_RECOVERY_PENDING`, allowed recovery state, logical map advanced | Service |
| `AEGIS_ERR_RECOVERY_PENDING`, no logical map advancement | Withhold; external supervisor is allowed to reset |
| `AEGIS_ERR_NO_SPARE` in `SYS_FAIL_CLOSED` | Service diagnostics in explicit terminal fail-closed mode |
| Any other error or crashed state | Withhold |

The gate does not claim that a fail-closed application task is healthy. It preserves the deliberate distinction between a diagnosable terminal fail-closed state and an unfinished recovery loop.

## Tests added

- A newly quarantined spare advances the map and permits a pending-cycle kick.
- Repeated pending with an unchanged map withholds WDI.
- Sequence/CRC-only churn is rejected as non-progress.
- Erase-intent, task-remapping and fail-closed state transitions count as logical progress.
- Crashed state and missing snapshots fail closed.
- Existing clean/degraded/NO_SPARE/error policy cases remain covered.

## Hardware timing constraint

TI specifies that TPS3828 WDI is triggered by a negative transition and that timeout occurs if no valid edge arrives within the device timeout. The Rev O datasheet specifies a 0.9 s minimum, 1.6 s nominal and 2.5 s maximum timeout (not a fixed 1.6 s). The firmware's 250 ms loop delay is not itself a worst-case bound: SPI timeouts, NOR erase/program maxima, UART blocking, interrupt latency, clock tolerance and supervisor tolerance must be measured together on the assembled board. No physical WDI/RESET timing claim is made here.

References:
- TI TPS382x datasheet Rev O: https://www.ti.com/lit/ds/symlink/tps3828.pdf
- TI TPS3828 product page: https://www.ti.com/product/TPS3828
- ST STM32L432KC product/datasheet resources: https://www.st.com/en/microcontrollers-microprocessors/stm32l432kc.html
- ST AN4894 Rev 12 documents existing power-fail-robust EEPROM emulation techniques; AegisMem does not claim journaling or power-fail recovery as a new primitive: https://www.st.com/resource/en/application_note/dm00311483.pdf

## Remaining limitations

- The progress test is software-state evidence, not an independent task supervisor or a proof against arbitrary memory corruption.
- A defective engine that changes meaningful map fields without completing the corresponding durable transaction could still create a false progress indication; the engine's commit/readback invariants remain part of the trusted computing base.
- A hung blocking driver call cannot return to this gate; the external watchdog should then expire, subject to verified board-level electrical behaviour.
- The physical TPS3828 WDI edge, RESET pulse, timeout tolerance, and worst-case recovery-cycle margin require oscilloscope/logic-analyzer measurements.
- This is not a safety certification or an all-critical-tasks-healthy proof.

