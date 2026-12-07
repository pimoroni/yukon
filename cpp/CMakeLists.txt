# Builds the C++ library's examples and the Yukon Control firmware, which is how CI checks them.
#
#     cmake -S cpp -B build-cpp -DPICO_SDK_PATH=<path to pico-sdk> -DPIMORONI_PICO_PATH=<path to pimoroni-pico>
#     cmake --build build-cpp

cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pimoroni_yukon)

# Provide the wireless driver for the RM2 Wireless Module's examples, as the board has no chip of its own
set(PICO_CYW43_SUPPORTED 1)

include(pico_sdk_import.cmake)
include(pimoroni_pico_import.cmake)

project(yukon_cpp C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

include(yukon/yukon.cmake)

add_subdirectory(examples)
add_subdirectory(control)

# The flash each program may use, matching the region MicroPython's firmware occupies. Users switch
# Yukon between C++ programs and MicroPython, and a program reaching past this region would erase
# the ROMFS partition and saved files that follow it when copied on.
include(${CMAKE_CURRENT_LIST_DIR}/../firmware/flash_layout.cmake)
math(EXPR YUKON_PROGRAM_FLASH_BYTES "${PICO_FLASH_SIZE_BYTES} - ${MICROPY_HW_FLASH_STORAGE_BYTES} - ${MICROPY_HW_ROMFS_BYTES}")

# Limit every program in a directory and below it, so one that grows too large fails to link
function(yukon_limit_program_flash DIRECTORY)
    get_property(targets DIRECTORY ${DIRECTORY} PROPERTY BUILDSYSTEM_TARGETS)
    foreach(target ${targets})
        get_target_property(type ${target} TYPE)
        if(type STREQUAL "EXECUTABLE")
            pico_override_flash_size(${target} ${YUKON_PROGRAM_FLASH_BYTES})
        endif()
    endforeach()

    get_property(subdirectories DIRECTORY ${DIRECTORY} PROPERTY SUBDIRECTORIES)
    foreach(subdirectory ${subdirectories})
        yukon_limit_program_flash(${subdirectory})
    endforeach()
endfunction()

yukon_limit_program_flash(${CMAKE_CURRENT_SOURCE_DIR})
message("Yukon programs are limited to ${YUKON_PROGRAM_FLASH_BYTES} bytes of flash")
