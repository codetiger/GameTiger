cmake_minimum_required(VERSION 3.12)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# The engine that the firmware shares with the programs on the card: the board, display,
# keys, sound, saves, the card and the fonts. It also sets the board and the parts of the flash.
set(SDK ${CMAKE_CURRENT_LIST_DIR}/../sdk)
if(NOT EXISTS ${SDK}/gametiger.cmake)
    message(FATAL_ERROR "The submodule sdk is missing. Run: git submodule update --init sdk")
endif()
include(${SDK}/gametiger.cmake)
# The firmware must not grow into the slot and the saves behind it
set(PICO_FLASH_SIZE_BYTES ${GAMETIGER_FIRMWARE_FLASH_SIZE})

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
    src/drivers/usbstorage.cpp
    ${SCREEN_SOURCES}
    src/main.cpp
)
set_source_files_properties(src/drivers/usbstorage.cpp ${SCREEN_SOURCES} src/main.cpp PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wno-unused-parameter")

pico_sdk_init()

gametiger_engine(${PROJECT_NAME})
target_include_directories(${PROJECT_NAME} PRIVATE src assets)
target_compile_definitions(${PROJECT_NAME} PRIVATE
    GAMETIGER_VERSION="${GAMETIGER_VERSION}"
    CFG_TUD_MSC=1
    CFG_TUD_MSC_EP_BUFSIZE=2048
)
# usbstorage.cpp adds the SD card to the USB interfaces of the SDK
target_link_options(${PROJECT_NAME} PRIVATE
    LINKER:--wrap=tud_descriptor_device_cb
    LINKER:--wrap=tud_descriptor_configuration_cb
)

pico_enable_stdio_usb(${PROJECT_NAME} 1)
pico_enable_stdio_uart(${PROJECT_NAME} 0)

pico_add_extra_outputs(${PROJECT_NAME})
