# Crash-consistency reference model

Host-executable reference model for the `challenge` workstream. It is a specification model, not an STM32 driver or hardware proof.

## Modelled properties
- W25Q-class NOR geometry: 256-byte page programming, 4-KiB sector erase, and 1-to-0 programming.
- Persistent NOR/FRAM state across fresh controller instances.
- Three journal replicas with two slots per replica, CRC-protected records, commit marker written last, and 2-of-3 quorum selection.
- Copy from persistent backup, verify with SHA-256, then commit the new mapping.
- Deterministic power-cut injection at persistent byte-mutation boundaries.

## Run
```bash
python -m unittest discover -s tests -v
```

## Limits
This model does not prove a specific flash chip's torn-erase behavior, SPI timing, STM32 HAL integration, ECC datapath, executable-code relocation, secure boot, watchdog behavior, or hardware-in-loop performance. NOR erase interruption is modelled byte-by-byte as a conservative abstraction. The relocation power-cut test samples selected cut points; the FRAM journal test enumerates all 780 byte-mutation cut points for one metadata commit.

## Required next integration
Port the persistent-device contract into the C HAL, bind it to the exact selected NOR/FRAM datasheets, add C/Python parity tests, and validate power-cut behavior on target hardware.
