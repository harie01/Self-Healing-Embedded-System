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

## Board procedure

1. Confirm exact MCU, NOR and FRAM orderable part numbers and board revision.
2. Use a current-limited bench supply set to regulated 3.3 V. Rev A J3 is an unkeyed 3.3-V input and has no reverse-polarity or transient protection. Never apply 5 V.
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
- No factory provisioning or runtime boot has been performed on physical hardware yet.
