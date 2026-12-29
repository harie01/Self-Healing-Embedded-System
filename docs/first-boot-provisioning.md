# First-boot provisioning

## Why provisioning is separate

The normal runtime image deliberately does not format blank NOR or FRAM. A blank or corrupt journal must fail closed; silently formatting it could destroy previously stored task data.

The factory image is a separate, destructive, one-time build. It initializes the reserved Golden block, four active task blocks, four backup blocks and the six-slot FRAM journal. It must not be left installed for normal operation because it provisions again on every reset.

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

For the Nucleo prototype, configure both images with `-DAEGIS_BOARD_NUCLEO_L432KC=ON`. The profile routes telemetry through USART2 PA2/PA15 to the onboard ST-LINK virtual COM port; it retains SPI1 on PA5/PA6/PA7 and the existing chip-select/watchdog pins.

~~~powershell
$toolchain = (Resolve-Path 'firmware\cmake\arm-none-eabi.cmake').Path
$makeProgram = (Get-Command ninja).Source
cmake -S firmware -B firmware/build-nucleo-runtime -G Ninja "-DCMAKE_TOOLCHAIN_FILE=$toolchain" "-DCMAKE_MAKE_PROGRAM=$makeProgram" -DAEGIS_FACTORY_PROVISION=OFF -DAEGIS_BOARD_NUCLEO_L432KC=ON
cmake --build firmware/build-nucleo-runtime
cmake -S firmware -B firmware/build-nucleo-factory -G Ninja "-DCMAKE_TOOLCHAIN_FILE=$toolchain" "-DCMAKE_MAKE_PROGRAM=$makeProgram" -DAEGIS_FACTORY_PROVISION=ON -DAEGIS_BOARD_NUCLEO_L432KC=ON
cmake --build firmware/build-nucleo-factory
~~~

Before using the Nucleo profile, verify SB2 and SB3 are ON for the ST-LINK VCP route, and SB16 and SB18 are OFF to free PA5/PA6 for SPI1. Use the board's USB connector for normal power/programming. The external NOR, FRAM and supervisor modules must all use 3.3-V logic. See [nucleo-l432kc-prototype.md](nucleo-l432kc-prototype.md) for the complete wiring table and safe sequence.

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
- Journal v2 is not backward-compatible with v1. Existing provisioned media require a controlled factory re-provisioning; no in-place migration is implemented.
- No factory provisioning or runtime boot has been performed on physical hardware yet.
