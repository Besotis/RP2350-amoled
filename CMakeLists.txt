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

add_subdirectory(lib/lvgl)

add_executable(main
    main.c
    lvgl_port.c

    ui/ui.c
    ui/ui_helpers.c
    ui/components/ui_comp_hook.c
    ui/screens/ui_Screen1.c
)

pico_generate_pio_header(
    main
    ${CMAKE_CURRENT_LIST_DIR}/lib/QSPI_PIO/qspi.pio
    OUTPUT_DIR ${CMAKE_CURRENT_LIST_DIR}/lib/QSPI_PIO
)

add_subdirectory(lib/Config)
add_subdirectory(lib/QSPI_PIO)
add_subdirectory(lib/AMOLED)
add_subdirectory(lib/Touch)

target_include_directories(main PRIVATE
    # Allows untouched SquareLine generated: #include "lvgl/lvgl.h"
    ${CMAKE_CURRENT_LIST_DIR}/lib

    ${CMAKE_CURRENT_LIST_DIR}/lib/Config
    ${CMAKE_CURRENT_LIST_DIR}/lib/QSPI_PIO
    ${CMAKE_CURRENT_LIST_DIR}/lib/AMOLED
    ${CMAKE_CURRENT_LIST_DIR}/lib/Touch

    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/ui
    ${CMAKE_CURRENT_LIST_DIR}/ui/screens
    ${CMAKE_CURRENT_LIST_DIR}/ui/components
)

target_link_libraries(main PRIVATE
    lvgl

    Config
    QSPI_PIO
    AMOLED
    Touch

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
