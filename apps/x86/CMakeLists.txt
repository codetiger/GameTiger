cmake_minimum_required(VERSION 3.13)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(PICO_BOARD gametiger_rp2040)
list(APPEND PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/../../firmware/boards)
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)
project(gametiger_x86 LANGUAGES C CXX ASM)
pico_sdk_init()

# Of 1 KB each, for the memory of the PC. As many as fit.
set(CACHE_PAGES 102)
set(CPU_PARTS PICO_ON_DEVICE I386_ENABLE_FPU I386_ENABLE_MMX I386_ENABLE_SSE I386_ENABLE_SSE2)

add_executable(gametiger_x86
    src/main.cpp src/platform.cpp src/storage.cpp src/ram.cpp src/spareflash.cpp src/input.cpp src/display.cpp src/picture.cpp src/guestmem.cpp src/bios.S
    tiny386/fpu.c tiny386/i8042.c tiny386/i8254.c tiny386/i8259.c tiny386/ide.c tiny386/misc.c tiny386/pc.c tiny386/pci.c tiny386/pcspk.c tiny386/vga.c tiny386/vgafont.c
    ../../firmware/src/drivers/sdbus.cpp
    ../../firmware/src/drivers/sdcard.cpp
    ../../firmware/src/engine/storage.cpp
    ../../firmware/third_party/fatfs/ff.c
    ../../firmware/third_party/fatfs/ffunicode.c)
target_include_directories(gametiger_x86 PRIVATE . src ../../firmware/src ../../firmware/assets ../../firmware/third_party)
target_link_libraries(gametiger_x86 pico_stdlib hardware_spi hardware_pio hardware_dma hardware_watchdog hardware_vreg hardware_flash)
target_compile_options(gametiger_x86 PRIVATE -Wall -Wextra -ffunction-sections -fdata-sections)
target_compile_definitions(gametiger_x86 PRIVATE RP2040=1 PICO_CLOCK_ADJUST_PERI_CLOCK_WITH_SYS_CLOCK=1 FF_USE_FASTSEEK=1 FF_USE_EXPAND=1 PICO_STACK_SIZE=0x1000 X86_CACHE_PAGES=${CACHE_PAGES} ${CPU_PARTS})
pico_generate_pio_header(gametiger_x86 ${CMAKE_CURRENT_LIST_DIR}/../../firmware/src/drivers/sdbus.pio)
pico_add_linker_script_override_path(gametiger_x86 ${CMAKE_CURRENT_LIST_DIR}/linker GLOB_FILES)
pico_enable_stdio_usb(gametiger_x86 0)
pico_enable_stdio_uart(gametiger_x86 0)
pico_add_extra_outputs(gametiger_x86)
# These run all the time
set_source_files_properties(src/guestmem.cpp src/ram.cpp src/picture.cpp src/display.cpp PROPERTIES COMPILE_OPTIONS -O2)
set_property(SOURCE src/bios.S APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/bios/bios.bin;${CMAKE_CURRENT_LIST_DIR}/bios/vgabios.bin")
# Not written for as many warnings
file(GLOB TINY386 ${CMAKE_CURRENT_LIST_DIR}/tiny386/*.c)
set_source_files_properties(${TINY386} PROPERTIES COMPILE_OPTIONS "-fwrapv;-Wno-unused;-Wno-unused-parameter;-Wno-sign-compare;-Wno-type-limits;-Wno-implicit-fallthrough")

# The whole processor is in the RAM, as the cache of the flash is too small for it. The linker
# script copies sections with this name there. Only what is rarely used, and the instructions of
# MMX and SSE, stay in the flash. Alpine needs those of SSE2.
add_library(gametiger_x86_cpu STATIC tiny386/i386.c)
target_include_directories(gametiger_x86_cpu PRIVATE tiny386)
target_compile_options(gametiger_x86_cpu PRIVATE -Os -fwrapv -ffunction-sections -fdata-sections)
target_compile_definitions(gametiger_x86_cpu PRIVATE ${CPU_PARTS})
target_link_libraries(gametiger_x86_cpu pico_platform_headers)
add_custom_command(TARGET gametiger_x86_cpu POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} --prefix-alloc-sections=.time_critical $<TARGET_FILE:gametiger_x86_cpu>
    COMMAND ${CMAKE_OBJCOPY} --rename-section .time_critical.text.cold=.text.cold $<TARGET_FILE:gametiger_x86_cpu>)
target_link_libraries(gametiger_x86 gametiger_x86_cpu)
