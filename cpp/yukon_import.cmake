# This file can be dropped into a project to locate the Yukon C++ library and add its yukon target.
# Include it after pico_sdk_init(), with PICO_BOARD set to pimoroni_yukon.
#
# The library is found from YUKON_PATH, set in CMake or the environment, or else as a yukon
# directory beside the Pico SDK.

if (DEFINED ENV{YUKON_PATH} AND (NOT YUKON_PATH))
    set(YUKON_PATH $ENV{YUKON_PATH})
    message("Using YUKON_PATH from environment ('${YUKON_PATH}')")
endif ()

if (NOT YUKON_PATH)
    if (PICO_SDK_PATH AND EXISTS "${PICO_SDK_PATH}/../yukon")
        set(YUKON_PATH ${PICO_SDK_PATH}/../yukon)
        message("Defaulting YUKON_PATH as sibling of PICO_SDK_PATH: ${YUKON_PATH}")
    else ()
        message(FATAL_ERROR "Yukon location was not specified. Please set YUKON_PATH.")
    endif ()
endif ()

get_filename_component(YUKON_PATH "${YUKON_PATH}" REALPATH BASE_DIR "${CMAKE_BINARY_DIR}")
if (NOT EXISTS ${YUKON_PATH}/cpp/yukon/yukon.cmake)
    message(FATAL_ERROR "Directory '${YUKON_PATH}' does not appear to contain the Yukon C++ library")
endif ()

message("YUKON_PATH is ${YUKON_PATH}")
set(YUKON_PATH ${YUKON_PATH} CACHE PATH "Path to the Yukon repository" FORCE)

include(${YUKON_PATH}/cpp/yukon/yukon.cmake)
