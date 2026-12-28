# AegisMem — EC-02 Competition Presentation (12 Slides)

1. **Title:** AegisMem — Self-Healing Embedded Memory System. Team: The Maniacs.
2. **Problem:** A watchdog reset alone cannot repair persistent-data corruption; repeated faults can cause silent loss or restart loops.
3. **Core idea:** Detect integrity faults, validate a backup, quarantine the faulty block, relocate to a verified spare, and commit recovery metadata transactionally.
4. **Prototype:** STM32L432KC NUCLEO + on-carrier SPI NOR + SPI FRAM + TPS3828 watchdog/reset supervisor. The custom carrier is now a native routed KiCad design.
5. **Memory layout:** 16 × 4 KiB NOR sectors; 256 B payload, 32 B SECDED metadata and 4 B CRC32C per logical record; six 128 B FRAM journal slots.
6. **Recovery transaction:** Read → SECDED/CRC check → verify backup → persist quarantine → erase/program/verify spare → commit mapping.
7. **Fail-closed:** Critical task with no safe spare enters TASK_FAILED_CLOSED / SYS_FAIL_CLOSED; no silent Golden Core substitution.
8. **Hardware integration:** CN3/CN4 pin mapping verified; SB16/SB18 OFF requirement; NOR MPN updated to W25Q16RVCNJM, FRAM MB85RS64TPNF-G-AME2, supervisor TPS3828-33DBVR.
9. **ARM firmware and stack:** ARM GCC 15.2.1 target build, 15/15 steps; 8,192 B stack reserved; 3,524 B reviewed static worst-case path; runtime watermark not yet measured.
10. **M3 fault campaign:** 4,800 paired host-simulated trials, 48 groups; k=1..9 100% survival; k=10..16 100% explicit fail-closed; zero silent corruption and zero Golden fallback.
11. **Verification:** 13/13 previous host/KiCad aggregate tests; latest carrier ERC 0 errors/0 warnings; DRC 0 violations, 0 unconnected, 0 schematic-parity issues.
12. **Readiness:** 12/13 engineering stages complete. Native schematic and routing pass. Nine KiCad check categories remain ignored by defaults; physical HIL, BOM receipt inspection and runtime stack watermark remain pending. No physical self-healing claim.
