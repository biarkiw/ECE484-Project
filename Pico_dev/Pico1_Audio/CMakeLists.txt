# Generated Cmake Pico project file

cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Initialise pico_sdk from installed location
# (note this can come from environment, CMake cache etc)

# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.1)
set(toolchainVersion RISCV_PICO_2_3_1_0)
set(picotoolVersion 2.3.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
set(PICO_BOARD pico2 CACHE STRING "Board type")

# Pull in Raspberry Pi Pico SDK (must be before project)
include(pico_sdk_import.cmake)

# Pull in Raspberry Pi Pico Extras
set(PICO_EXTRAS_FETCH_FROM_GIT ON CACHE BOOL "Fetch pico-extras from git")
include(pico_extras_import.cmake)

project(Pico1_Audio C CXX ASM)

# Initialise the Raspberry Pi Pico SDK
pico_sdk_init()

# Add executable. Default name is the project name, version 0.1

add_executable(Pico1_Audio Pico1_Audio.cpp )
target_sources(Pico1_Audio PRIVATE custom_i2s/audio_i2s.c)

pico_set_program_name(Pico1_Audio "Pico1_Audio")
pico_set_program_version(Pico1_Audio "0.1")

# Generate PIO header
pico_generate_pio_header(Pico1_Audio ${CMAKE_CURRENT_LIST_DIR}/blink.pio)
pico_generate_pio_header(Pico1_Audio ${CMAKE_CURRENT_LIST_DIR}/custom_i2s/audio_i2s.pio)

# Modify the below lines to enable/disable output over UART/USB
pico_enable_stdio_uart(Pico1_Audio 0)
pico_enable_stdio_usb(Pico1_Audio 1)

# Add the standard library to the build
target_link_libraries(Pico1_Audio
        pico_stdlib
        pico_audio
        hardware_irq
        #pico_extras
        )

# Add the standard include files to the build
target_include_directories(Pico1_Audio PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/custom_i2s/include
        ${CMAKE_CURRENT_LIST_DIR}
)

# Add any user requested libraries
target_link_libraries(Pico1_Audio 
        hardware_adc
        hardware_clocks
        hardware_dma
        hardware_pio
        )

target_compile_definitions(Pico1_Audio PRIVATE
        PICO_AUDIO_I2S_MONO_INPUT=1
)

pico_add_extra_outputs(Pico1_Audio)

