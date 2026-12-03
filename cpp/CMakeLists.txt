# Builds the Yukon C++ library's examples, which is also how CI checks that the library compiles.
#
#     cmake -S cpp -B build-cpp -DPICO_SDK_PATH=<path to pico-sdk> -DPIMORONI_PICO_PATH=<path to pimoroni-pico>
#     cmake --build build-cpp

cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pimoroni_yukon)

include(pico_sdk_import.cmake)
include(pimoroni_pico_import.cmake)

project(yukon_cpp C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

include(yukon/yukon.cmake)

add_subdirectory(examples)
