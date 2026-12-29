cmake_minimum_required(VERSION 3.12)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# What the firmware shares with the separate programs: the board, the card, the fonts
set(SDK ${CMAKE_CURRENT_LIST_DIR}/../sdk)
if(NOT EXISTS ${SDK}/src/engine/applink.h)
    message(FATAL_ERROR "The submodule sdk is missing. Run: git submodule update --init sdk")
endif()

# The board must be set before the SDK is imported, otherwise it falls back to "pico"
set(PICO_BOARD gametiger_rp2040)
list(APPEND PICO_BOARD_HEADER_DIRS ${SDK}/boards)

# The end of the flash is reserved for saved data, so the firmware must not grow
# into it. The flash size must match the board header.
set(FLASH_SIZE 8388608)
set(SAVE_AREA_SIZE 65536)
# Saves of up to 8 Game Boy games, in front of it. Only used when the SD card
# fails, and by saves of older firmware.
set(GAME_SAVE_AREA_SIZE 1114112)
# The Game Boy game that was copied from the SD card, in front of that. This
# leaves 2 MB for the firmware.
set(ROM_AREA_SIZE 5111808)
math(EXPR PICO_FLASH_SIZE_BYTES "${FLASH_SIZE} - ${SAVE_AREA_SIZE} - ${GAME_SAVE_AREA_SIZE} - ${ROM_AREA_SIZE}")

include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(GameTiger VERSION 1.0.0 LANGUAGES C CXX ASM)

# Version shown on the settings screen, taken from the git tag
set(GAMETIGER_VERSION ${PROJECT_VERSION})
find_package(Git QUIET)
if(GIT_FOUND)
    execute_process(COMMAND ${GIT_EXECUTABLE} describe --tags --always --dirty
        WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR}
        OUTPUT_VARIABLE GIT_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(GIT_VERSION)
        set(GAMETIGER_VERSION ${GIT_VERSION})
    endif()
endif()

# New screens are found without listing them here
file(GLOB SCREEN_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/src/screens/*.cpp)

add_executable(${PROJECT_NAME} 
    src/engine/assets.cpp
    src/engine/batteryicon.cpp
    src/engine/batterysave.cpp
    src/engine/cardsave.cpp
    src/engine/common.cpp
    src/engine/effects.cpp
    src/engine/font.cpp
    src/engine/framebuffer.cpp
    src/engine/game.cpp
    src/engine/gamesave.cpp
    src/engine/romstore.cpp
    src/engine/savedata.cpp
    src/engine/sound.cpp
    ${SDK}/src/engine/storage.cpp
    src/engine/text.cpp
    src/engine/theme.cpp
    src/engine/video.cpp
    src/drivers/display.cpp
    src/engine/image.cpp
    src/drivers/audio.cpp
    src/drivers/battery.cpp
    src/drivers/checksum.cpp
    src/drivers/keyboard.cpp
    src/drivers/program.cpp
    src/drivers/saveflash.cpp
    ${SDK}/src/drivers/sdbus.cpp
    ${SDK}/src/drivers/sdcard.cpp
    src/drivers/usbstorage.cpp
    src/nes/apu.cpp
    src/nes/cartridge.cpp
    src/nes/cpu.cpp
    src/nes/nes.cpp
    src/nes/ppu.cpp
    ${SCREEN_SOURCES}
    src/python/modgametiger.c
    src/python/physics.c
    src/python/pyrunner.c
    src/python/scripts.S
    src/main.cpp
)
# The games in Python that are built in
set(SCRIPTS ${CMAKE_CURRENT_LIST_DIR}/../python)
set_source_files_properties(src/python/scripts.S PROPERTIES
    INCLUDE_DIRECTORIES ${SCRIPTS}
    OBJECT_DEPENDS "${SCRIPTS}/2048.py;${SCRIPTS}/blocks.py;${SCRIPTS}/garden_snake.py;${SCRIPTS}/minesweeper.py;${SCRIPTS}/ninja_frog.py;${SCRIPTS}/ninja_frog.pic;${SCRIPTS}/tic_tac_toe.py")

# Only for our own files, as the SDK is built as part of the same target
get_target_property(OWN_SOURCES ${PROJECT_NAME} SOURCES)
set_source_files_properties(${OWN_SOURCES} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wno-unused-parameter")
# The faster code of -O3 is larger, and has to fit into the RAM
set_source_files_properties(src/nes/apu.cpp src/nes/cpu.cpp src/nes/nes.cpp src/nes/ppu.cpp PROPERTIES
    COMPILE_OPTIONS "-Wall;-Wextra;-Wno-unused-parameter;-O2")

target_sources(${PROJECT_NAME} PRIVATE ${SDK}/third_party/fatfs/ff.c ${SDK}/third_party/fatfs/ffunicode.c)

file(GLOB_RECURSE PYTHON_SOURCES ${CMAKE_CURRENT_LIST_DIR}/third_party/micropython/*.c)
target_sources(${PROJECT_NAME} PRIVATE ${PYTHON_SOURCES})
set_source_files_properties(${PYTHON_SOURCES} PROPERTIES COMPILE_OPTIONS "-Os;-w")
set_property(SOURCE ${PYTHON_SOURCES} src/python/modgametiger.c src/python/pyrunner.c
    PROPERTY INCLUDE_DIRECTORIES ${CMAKE_CURRENT_LIST_DIR}/src/python ${CMAKE_CURRENT_LIST_DIR}/third_party/micropython)

pico_sdk_init()

pico_generate_pio_header(${PROJECT_NAME} ${SDK}/src/drivers/sdbus.pio)
pico_generate_pio_header(${PROJECT_NAME} ${CMAKE_CURRENT_LIST_DIR}/src/drivers/displaypicture.pio)

target_include_directories(${PROJECT_NAME} PRIVATE src assets third_party ${SDK}/src ${SDK}/assets ${SDK}/third_party)
target_link_libraries(${PROJECT_NAME} 
    pico_stdlib 
    pico_rand
    hardware_spi 
    hardware_pwm 
    hardware_adc 
    hardware_dma 
    hardware_flash 
    hardware_pio
    pico_flash
    hardware_sync
)
target_compile_definitions(${PROJECT_NAME} PRIVATE
    RP2040=1
    SAVE_AREA_SIZE=${SAVE_AREA_SIZE}
    GAME_SAVE_AREA_SIZE=${GAME_SAVE_AREA_SIZE}
    ROM_AREA_SIZE=${ROM_AREA_SIZE}
    LINKER_FLASH_SIZE=${PICO_FLASH_SIZE_BYTES}
    GAMETIGER_VERSION="${GAMETIGER_VERSION}"
    PICO_CLOCK_ADJUST_PERI_CLOCK_WITH_SYS_CLOCK=1
    CFG_TUD_MSC=1
    CFG_TUD_MSC_EP_BUFSIZE=2048
)
# usbstorage.cpp adds the SD card to the USB interfaces of the SDK
target_link_options(${PROJECT_NAME} PRIVATE
    LINKER:--wrap=_ZSt20__throw_length_errorPKc
    LINKER:--wrap=tud_descriptor_device_cb
    LINKER:--wrap=tud_descriptor_configuration_cb
)

# Places a table of the Game Boy emulator in RAM, and has the memory that the code of
# the emulators shares
pico_add_linker_script_override_path(${PROJECT_NAME} ${CMAKE_CURRENT_LIST_DIR}/linker GLOB_FILES)

pico_enable_stdio_usb(${PROJECT_NAME} 1)
pico_enable_stdio_uart(${PROJECT_NAME} 0)

pico_add_extra_outputs(${PROJECT_NAME})
