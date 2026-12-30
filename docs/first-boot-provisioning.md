# First-boot provisioning

## Why provisioning is separate

The normal runtime image deliberately does not format blank NOR or FRAM. A blank or corrupt journal must fail closed; silently formatting it could destroy previously stored task data.

The factory image is a separate, destructive, one-time build. It imports erase counters from a valid existing journal, initializes or repairs the two-copy FRAM wear record, clears the six journal slots, erases and verifies all seven spare NOR blocks, then initializes the Golden reference cache, four active task blocks, four backup blocks and the journal. Because the factory image is explicitly destructive, it initializes a fresh wear baseline only when neither a valid current journal nor a valid wear record exists; back up unknown data before running it. It must not be left installed for normal operation because it provisions again on every reset.

## Build the two images

Use xPack Arm GCC 15.2.1 and Ninja. Add their bin directories to PATH, then resolve the toolchain and Ninja executable paths explicitly:

~~~powershell
$toolchain = (Resolve-Path 'firmware\cmake\arm-none-eabi.cmake').Path
$makeProgram = (Get-Command ninja).Source
~~~

Runtime image:

~~~powershell
cmake -S firmware -B firmware/build-runtime -G Ninja "-DCMAKE_TOOLCHAIN_FILE=$toolchain" "-DCMAKE_MAKE_PROGRAM=$makeProgram" -DAEGIS_FACTORY_PROVISION=OFF
cmake --build firmware/build-runtime
~~~

One-time factory image:

~~~powershell
cmake -S firmware -B firmware/build-factory -G Ninja "-DCMAKE_TOOLCHAIN_FILE=$toolchain" "-DCMAKE_MAKE_PROGRAM=$makeProgram" -DAEGIS_FACTORY_PROVISION=ON
cmake --build firmware/build-factory
~~~

Build directories are generated artifacts and must not be committed.

## NUCLEO-L432KC build profile

The default firmware profile is NUCLEO-L432KC (AEGIS_BOARD_NUCLEO_L432KC=ON); set AEGIS_BOARD_NUCLEO_L432KC=OFF only when intentionally building the legacy Rev A carrier. Configure both images with `-DAEGIS_BOARD_NUCLEO_L432KC=ON`. The profile routes telemetry through USART2 PA2/PA15 to the onboard ST-LINK virtual COM port; it routes SPI1 on PB3/PB4/PB5 (D13/D12/D11); PA5/PA6/PA7 are not used for carrier SPI.

~~~powershell
$toolchain = (Resolve-Path 'firmware\cmake\arm-none-eabi.cmake').Path
$makeProgram = (Get-Command ninja).Source
cmake -S firmware -B firmware/build-nucleo-runtime -G Ninja "-DCMAKE_TOOLCHAIN_FILE=$toolchain" "-DCMAKE_MAKE_PROGRAM=$makeProgram" -DAEGIS_FACTORY_PROVISION=OFF -DAEGIS_BOARD_NUCLEO_L432KC=ON
cmake --build firmware/build-nucleo-runtime
cmake -S firmware -B firmware/build-nucleo-factory -G Ninja "-DCMAKE_TOOLCHAIN_FILE=$toolchain" "-DCMAKE_MAKE_PROGRAM=$makeProgram" -DAEGIS_FACTORY_PROVISION=ON -DAEGIS_BOARD_NUCLEO_L432KC=ON
cmake --build firmware/build-nucleo-factory
~~~

Before using the B2-J Nucleo profile, verify SB2 and SB3 are ON for the ST-LINK VCP route. SPI1 is on PB3/PB4/PB5 (D13/D12/D11); SB16/SB18 do not need modification because PA5/PA6/PA7 are disconnected from the carrier SPI nets. PB3 shares LD3 through SB15, so inspect the 2 MHz SCK waveform and open SB15 only if the LED load degrades signal integrity. Use the board's USB connector for normal power/programming. The external NOR, FRAM and supervisor modules must all use 3.3-V logic. See [nucleo-l432kc-prototype.md](nucleo-l432kc-prototype.md) for the complete wiring table and safe sequence.

## Board procedure

1. Confirm exact MCU, NOR and FRAM orderable part numbers and board revision.
2. Use the NUCLEO USB supply path for first bring-up unless the current Rev B2-J hardware README explicitly specifies another approved input. The external memory/supervisor interface is 3.3-V only; never apply 5 V. The old Rev A J3 warning applies only to the archived Rev A board.
3. Connect SWD and UART. Keep a copy of the runtime image before provisioning.
4. Flash the factory image over SWD. It temporarily unlocks the software guard for NOR block 0, provisions deterministic reference data and task/backup sectors, writes the journal, and then re-locks the software guard.
5. Confirm the UART reports FACTORY PROVISION: PASS and all storage readbacks succeed. A successful host mock is not evidence of this physical step.
6. Power down, flash the normal runtime image, and power-cycle.
7. Confirm the journal loads, the Golden reference block verifies, and the UART telemetry packet passes its CRC.
8. Only then run controlled fault-injection tests.

## Important limitations

- The software lock on NOR block 0 is not hardware write protection. A raw programmer or other firmware can alter the sector.
- The internal .golden_core region is currently an 80-byte integrity anchor. It is not a standalone recovery bootloader.
- The runtime image does not automatically provision blank media.
- Journal v3 is not backward-compatible with earlier journal formats. Re-provisioning imports erase counters only from a valid current-format journal. Older/undecodable journal data is not migrated; the factory image is destructive, so export or explicitly migrate such data before running it. Valid dual-slot wear metadata is preserved even when the journal is not recoverable.
- No factory provisioning or runtime boot has been performed on physical hardware yet.
