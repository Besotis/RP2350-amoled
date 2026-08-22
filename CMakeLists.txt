# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()

set(sdkVersion 2.3.0)
set(toolchainVersion 13_2_Rel1)
set(picotoolVersion 2.3.0)

set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if(EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================

set(PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/boards)
set(PICO_BOARD waveshare_rp2350_touch_amoled_2.41)

cmake_minimum_required(VERSION 3.27)
include(pico_sdk_import.cmake)

project(main C CXX ASM)
pico_sdk_init()

# -----------------------------------------------------------------------------
# LVGL 9.5
# -----------------------------------------------------------------------------
# Use the project's top-level lv_conf.h explicitly.
set(LV_BUILD_CONF_PATH "${CMAKE_CURRENT_LIST_DIR}/lv_conf.h")

# Do not build LVGL examples/demos/ThorVG: they are not used by the firmware
# and otherwise add build time and Flash usage.
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "" FORCE)

add_subdirectory(lib/lvgl)

# -----------------------------------------------------------------------------
# SquareLine Studio UI
# -----------------------------------------------------------------------------
# Pick up every generated .c automatically, including future screens,
# components and image assets. This avoids editing CMake after each export.
file(GLOB_RECURSE SQUARELINE_UI_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_LIST_DIR}/ui/*.c"
)

file(GLOB APP_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_LIST_DIR}/app/*.c"
)

add_executable(main
    main.c
    lvgl_port.c
    ${APP_SOURCES}
    ${SQUARELINE_UI_SOURCES}
)
# Optimize the performance-critical LVGL display/rotation code
set_source_files_properties(
    lvgl_port.c
    PROPERTIES
    COMPILE_OPTIONS "-O3"
)

pico_generate_pio_header(
    main
    ${CMAKE_CURRENT_LIST_DIR}/lib/QSPI_PIO/qspi.pio
    OUTPUT_DIR ${CMAKE_CURRENT_LIST_DIR}/lib/QSPI_PIO
)

# -----------------------------------------------------------------------------
# Waveshare hardware / peripheral libraries
# -----------------------------------------------------------------------------
add_subdirectory(lib/Config)
add_subdirectory(lib/QSPI_PIO)
add_subdirectory(lib/AMOLED)
add_subdirectory(lib/Touch)
add_subdirectory(lib/PSRAM)
add_subdirectory(lib/QMI8658)
add_subdirectory(lib/PCF85063A)
add_subdirectory(lib/GUI)
add_subdirectory(lib/Fonts)

target_include_directories(main PRIVATE
    # Allows untouched SquareLine include: "lvgl/lvgl.h"
    ${CMAKE_CURRENT_LIST_DIR}/lib

    ${CMAKE_CURRENT_LIST_DIR}/lib/Config
    ${CMAKE_CURRENT_LIST_DIR}/lib/QSPI_PIO
    ${CMAKE_CURRENT_LIST_DIR}/lib/AMOLED
    ${CMAKE_CURRENT_LIST_DIR}/lib/Touch
    ${CMAKE_CURRENT_LIST_DIR}/lib/PSRAM
    ${CMAKE_CURRENT_LIST_DIR}/lib/QMI8658
    ${CMAKE_CURRENT_LIST_DIR}/lib/PCF85063A
    ${CMAKE_CURRENT_LIST_DIR}/lib/GUI
    ${CMAKE_CURRENT_LIST_DIR}/lib/Fonts

    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/app
    ${CMAKE_CURRENT_LIST_DIR}/ui
    ${CMAKE_CURRENT_LIST_DIR}/ui/screens
    ${CMAKE_CURRENT_LIST_DIR}/ui/components
    ${CMAKE_CURRENT_LIST_DIR}/ui/images
)

target_link_libraries(main PRIVATE
    lvgl

    Config
    QSPI_PIO
    AMOLED
    Touch
    PSRAM
    QMI8658
    PCF85063A
    GUI
    Fonts

    pico_stdlib
    pico_multicore

    hardware_pio
    hardware_pwm
    hardware_dma
    hardware_spi
    hardware_i2c
    hardware_gpio
    hardware_adc
)

pico_enable_stdio_usb(main 1)
pico_enable_stdio_uart(main 0)

pico_add_extra_outputs(main)
