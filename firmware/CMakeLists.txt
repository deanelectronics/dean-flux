# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Dean Electronics
cmake_minimum_required(VERSION 3.13)

# Board + platform (RP2354B = RP2350B die with 2 MB flash in package)
set(PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/boards)
set(PICO_BOARD deanflux_df1)
set(PICO_PLATFORM rp2350-arm-s)

include(pico_sdk_import.cmake)
project(deanflux C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

add_executable(deanflux
    src/main.c
    src/floppy.c
    src/mfm.c
    src/image.c
    src/storage.c
    src/config.c
    src/oled.c
    src/ui.c
    src/psram.c
    src/formats.c
    src/sd.c
    lib/fatfs/ff.c
    lib/fatfs/ffunicode.c
    lib/fatfs/ffsystem.c
)

pico_generate_pio_header(deanflux ${CMAKE_CURRENT_LIST_DIR}/src/floppy.pio)

target_include_directories(deanflux PRIVATE src lib/fatfs)
target_compile_options(deanflux PRIVATE -Wall -Wextra -Wno-unused-parameter)
# FatFs and TinyUSB are third party: don't let their warnings drown ours
set_source_files_properties(lib/fatfs/ff.c lib/fatfs/ffunicode.c lib/fatfs/ffsystem.c
    PROPERTIES COMPILE_OPTIONS "-w")

target_link_libraries(deanflux
    pico_stdlib
    pico_multicore
    hardware_pio
    hardware_dma
    hardware_i2c
    hardware_spi
    hardware_adc
    hardware_clocks
    hardware_watchdog
    hardware_sync
    tinyusb_host
    tinyusb_board
)

# core 1 runs the bus engine plus its IRQs/alarm callbacks: give it 4 KiB
target_compile_definitions(deanflux PRIVATE PICO_CORE1_STACK_SIZE=0x1000
    DEANFLUX_FW_VERSION="0.4")

# Real-time code must not stall on flash XIP cache misses
pico_set_binary_type(deanflux copy_to_ram)
pico_enable_stdio_usb(deanflux 0)
pico_enable_stdio_uart(deanflux 0)
pico_add_extra_outputs(deanflux)
