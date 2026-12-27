cmake_minimum_required(VERSION 3.13)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(PICO_BOARD gametiger_rp2040)
list(APPEND PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/../../firmware/boards)
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)
project(gametiger_x86 LANGUAGES C CXX ASM)
pico_sdk_init()

# Of 1 KB each, for the memory of the guest. As many as fit.
set(CACHE_PAGES 178)

add_executable(gametiger_x86
    src/main.cpp src/platform.cpp src/storage.cpp src/ram.cpp src/spareflash.cpp src/input.cpp src/machine.cpp src/vga.cpp src/videobios.cpp src/picture.cpp src/system.cpp
    ../../firmware/src/drivers/sdbus.cpp
    ../../firmware/src/drivers/sdcard.cpp
    ../../firmware/src/engine/storage.cpp
    ../../firmware/third_party/fatfs/ff.c
    ../../firmware/third_party/fatfs/ffunicode.c)
target_include_directories(gametiger_x86 PRIVATE src ../../firmware/src ../../firmware/assets ../../firmware/third_party)
target_link_libraries(gametiger_x86 pico_stdlib hardware_spi hardware_pio hardware_dma hardware_watchdog hardware_vreg hardware_flash)
target_compile_options(gametiger_x86 PRIVATE -Wall -Wextra -ffunction-sections -fdata-sections)
target_compile_definitions(gametiger_x86 PRIVATE RP2040=1 PICO_CLOCK_ADJUST_PERI_CLOCK_WITH_SYS_CLOCK=1 FF_USE_FASTSEEK=1 PICO_STACK_SIZE=0x1000 X86_CACHE_PAGES=${CACHE_PAGES})
pico_generate_pio_header(gametiger_x86 ${CMAKE_CURRENT_LIST_DIR}/../../firmware/src/drivers/sdbus.pio)
pico_add_linker_script_override_path(gametiger_x86 ${CMAKE_CURRENT_LIST_DIR}/linker GLOB_FILES)
pico_enable_stdio_usb(gametiger_x86 0)
pico_enable_stdio_uart(gametiger_x86 0)
pico_add_extra_outputs(gametiger_x86)
# These run all the time
set_source_files_properties(src/ram.cpp src/machine.cpp src/vga.cpp src/picture.cpp PROPERTIES COMPILE_OPTIONS -O2)

# The whole CPU is in the RAM, as the cache of the flash is too small for it. The linker script
# copies sections with this name there. An attribute does not work for templates.
add_library(gametiger_x86_cpu STATIC src/cpu.cpp)
target_include_directories(gametiger_x86_cpu PRIVATE src ../../firmware/third_party)
target_compile_options(gametiger_x86_cpu PRIVATE -Wall -Wextra -O2 -ffunction-sections -fno-exceptions -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-rtti)
target_compile_definitions(gametiger_x86_cpu PRIVATE FF_USE_FASTSEEK=1 X86_CACHE_PAGES=${CACHE_PAGES})
target_link_libraries(gametiger_x86_cpu pico_platform_headers)
add_custom_command(TARGET gametiger_x86_cpu POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} --prefix-alloc-sections=.time_critical $<TARGET_FILE:gametiger_x86_cpu>)
target_link_libraries(gametiger_x86 gametiger_x86_cpu)
