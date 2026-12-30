# Golden Core and factory provisioning specification

## Current implementation

The current design contains two distinct Golden references:

1. **Internal MCU anchor:** an 80-byte object in the linker-reserved .golden_core section at 0x0803C000. It contains a header and 64-byte test payload with CRC32C 0x35B23603. Boot checks its header and CRC. It is not executable recovery firmware and is not hardware write-protected.
2. **External NOR Golden data block:** logical block 0, provisioned with the deterministic 256-byte data reference used by the C recovery engine. The physical adapter blocks erase/program access to this sector during normal runtime.

These two objects have different purposes. The internal anchor proves that the reserved MCU section is present and internally consistent. The external NOR block is a repairable data-reference cache checked at cold boot and by background scrubbing. It is never used as application task data or as a fallback mapping.

## Cold-boot integrity

The runtime firmware computes the expected external Golden CRC using aegis_engine_default_golden_crc(). During cold boot, the engine:

1. Loads the FRAM journal quorum.
2. Reads external NOR logical block 0.
3. Decodes SECDED for all 32 64-bit words.
4. Compares the stored record CRC and recomputed payload CRC against the expected deterministic reference.
5. Rejects the boot if the reference block is missing or invalid.

The integration test verifies both cases: a matching CRC is accepted and a mismatching CRC is rejected.

## Factory image

The normal runtime image does not format blank media. A separate CMake option, AEGIS_FACTORY_PROVISION=ON, builds a destructive one-time factory image. That image temporarily enables the physical adapter's software write guard for block 0, provisions the Golden reference, active task blocks, backups and FRAM journal, then re-locks block 0.

The factory image must be replaced with the normal runtime image after provisioning. Leaving the factory image installed will repeat the destructive provisioning sequence on every reset.

See docs/first-boot-provisioning.md for build and board procedure.

## Not implemented

- Complete executable recovery monitor or independent bootloader in the MCU Golden Core region.
- STM32 Flash WRP option-byte programming and recovery/unlock testing.
- Cryptographic signature/authentication of the recovery image.
- Hardware-immutable external NOR Golden sector.
- Physical validation of the provisioning and fallback path.

Do not describe the current 80-byte section as an executable Golden Core bootloader or claim hardware immutability.
