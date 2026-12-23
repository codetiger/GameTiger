cmake_minimum_required(VERSION 3.12)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# The board must be set before the SDK is imported, otherwise it falls back to "pico"
set(PICO_BOARD gametiger_rp2040)
list(APPEND PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/boards)

# The end of the flash is reserved for saved data, so the firmware must not grow
# into it. The flash size must match the board header.
set(FLASH_SIZE 8388608)
set(SAVE_AREA_SIZE 65536)
math(EXPR PICO_FLASH_SIZE_BYTES "${FLASH_SIZE} - ${SAVE_AREA_SIZE}")

include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(GameTiger VERSION 1.0.0 LANGUAGES C CXX ASM)

# The Lora driver is not used yet, and its pins overlap the display and keypad pins
option(GAMETIGER_ENABLE_LORA "Build the SX126x LoRa driver" OFF)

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

add_executable(${PROJECT_NAME} 
    src/engine/assets.cpp
    src/engine/common.cpp
    src/engine/framebuffer.cpp
    src/engine/savedata.cpp
    src/drivers/display.cpp
    src/engine/image.cpp
    src/drivers/battery.cpp
    src/drivers/keyboard.cpp
    src/drivers/saveflash.cpp
    src/engine/tilemap.cpp
    src/engine/level.cpp
    src/screens/registry.cpp
    src/screens/splashscreen.cpp
    src/screens/menuscreen.cpp
    src/screens/snakescreen.cpp
    src/screens/gameboyscreen.cpp
    src/screens/g2048screen.cpp
    src/screens/tetrisscreen.cpp
    src/screens/minescreen.cpp
    src/screens/ticscreen.cpp
    src/screens/aboutscreen.cpp
    src/screens/settingsscreen.cpp
    src/screens/pa2screen.cpp
    src/main.cpp
)

if(GAMETIGER_ENABLE_LORA)
    target_sources(${PROJECT_NAME} PRIVATE
        src/drivers/lora/sx126x_hal.cpp
        src/drivers/lora/sx126x.cpp
        src/drivers/lora/lora.cpp
    )
endif()

pico_sdk_init()

target_include_directories(${PROJECT_NAME} PRIVATE src assets third_party)
target_link_libraries(${PROJECT_NAME} 
    pico_stdlib 
    pico_multicore 
    pico_rand
    hardware_spi 
    hardware_i2c 
    hardware_pwm 
    hardware_adc 
    hardware_dma 
    hardware_flash 
    pico_flash
    hardware_sync
    hardware_pll
)
target_compile_definitions(${PROJECT_NAME} PRIVATE
    RP2040=1
    SAVE_AREA_SIZE=${SAVE_AREA_SIZE}
    LINKER_FLASH_SIZE=${PICO_FLASH_SIZE_BYTES}
    GAMETIGER_VERSION="${GAMETIGER_VERSION}"
    PICO_CLOCK_ADJUST_PERI_CLOCK_WITH_SYS_CLOCK=1
)

pico_enable_stdio_usb(${PROJECT_NAME} 1)
pico_enable_stdio_uart(${PROJECT_NAME} 0)

pico_add_extra_outputs(${PROJECT_NAME})
