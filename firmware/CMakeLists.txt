cmake_minimum_required(VERSION 3.16)
project(aegismem_firmware C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(COMMON_FLAGS -Wall -Wextra -Werror -pedantic -Wshadow -Wconversion)
option(AEGIS_FACTORY_PROVISION "Build a destructive one-time NOR/FRAM factory provisioning image" OFF)

set(FW_INCLUDES
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../c_core/include
)

set(FW_DRIVERS
    src/w25q16jv.c
    src/mb85rs64v.c
    src/watchdog.c
    src/uart_diag.c
    src/env_monitor.c
    src/aegismem_phys_hal.c
    src/system_stm32l432.c
    src/golden_core_image.c
)

set(CORE_TARGET_SRCS
    ../c_core/src/aegismem_ecc.c
    ../c_core/src/aegismem_journal.c
    ../c_core/src/aegismem_engine.c
)

if(CMAKE_CROSSCOMPILING)
    set(LINKER_SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/linker/STM32L432KCUX_FLASH.ld)

    add_executable(aegismem_stm32l432.elf
        src/startup_stm32l432kc.c
        src/main.c
        ${FW_DRIVERS}
        ${CORE_TARGET_SRCS}
    )
    target_compile_definitions(aegismem_stm32l432.elf PRIVATE AEGIS_TARGET_NO_SIM)
    if(AEGIS_FACTORY_PROVISION)
        target_compile_definitions(aegismem_stm32l432.elf PRIVATE AEGIS_FACTORY_PROVISION)
    endif()
    target_include_directories(aegismem_stm32l432.elf PRIVATE ${FW_INCLUDES})
    target_compile_options(aegismem_stm32l432.elf PRIVATE
        -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
        -O2 -ffunction-sections -fdata-sections -fstack-usage ${COMMON_FLAGS}
    )
    # Gate 3: linker-script edits trigger automatic relinking
    set_target_properties(aegismem_stm32l432.elf PROPERTIES
        LINK_DEPENDS "${LINKER_SCRIPT}"
    )
    # Gate 4: nano.specs only; nosys.specs removed because no POSIX syscalls are used
    target_link_options(aegismem_stm32l432.elf PRIVATE
        -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
        -T${LINKER_SCRIPT}
        -Wl,--gc-sections
        -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/aegismem_stm32l432.map
        --specs=nano.specs
    )
else()
    add_executable(test_firmware_drivers
        tests/test_firmware_drivers.c
        ${FW_DRIVERS}
        ${CORE_TARGET_SRCS}
    )
    target_compile_definitions(test_firmware_drivers PRIVATE AEGIS_TARGET_NO_SIM)
    target_include_directories(test_firmware_drivers PRIVATE ${FW_INCLUDES})
    target_compile_options(test_firmware_drivers PRIVATE -O2 ${COMMON_FLAGS})
endif()
