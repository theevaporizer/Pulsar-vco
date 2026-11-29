cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico CACHE STRING "Board type")
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# Pico SDK location: set the PICO_SDK_PATH environment variable (or -DPICO_SDK_PATH=...)
if (NOT DEFINED ENV{PICO_SDK_PATH} AND NOT DEFINED PICO_SDK_PATH)
    message(FATAL_ERROR "Set PICO_SDK_PATH to your pico-sdk checkout")
endif()
if (DEFINED ENV{PICO_SDK_PATH})
    include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)
else()
    include(${PICO_SDK_PATH}/external/pico_sdk_import.cmake)
endif()

project(pulsar_vco C CXX ASM)

pico_sdk_init()

# Directory containing ComputerCard.h (from TomWhitwell/Workshop_Computer).
# Default: this folder. Override with -DCOMPUTERCARD_DIR=/path/to/dir
set(COMPUTERCARD_DIR ${CMAKE_CURRENT_LIST_DIR} CACHE PATH "Directory containing ComputerCard.h")

add_executable(pulsar_vco main.cpp)

target_include_directories(pulsar_vco PRIVATE ${COMPUTERCARD_DIR})

target_compile_options(pulsar_vco PRIVATE -O2 -Wall -Wno-unused-function)

target_link_libraries(pulsar_vco
    pico_stdlib
    pico_multicore
    pico_unique_id
    hardware_adc
    hardware_clocks
    hardware_dma
    hardware_flash
    hardware_gpio
    hardware_i2c
    hardware_interp
    hardware_irq
    hardware_pwm
    hardware_spi
    hardware_sync
)

# Run everything from RAM: the 48 kHz interrupt never stalls on flash/XIP cache misses
pico_set_binary_type(pulsar_vco copy_to_ram)

pico_enable_stdio_usb(pulsar_vco 0)
pico_enable_stdio_uart(pulsar_vco 0)

# Produces pulsar_vco.uf2 (plus .bin/.hex/.map)
pico_add_extra_outputs(pulsar_vco)
