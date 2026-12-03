# The Yukon C++ library, as an INTERFACE target named yukon. A project includes this after
# pico_sdk_init() and pimoroni_pico_import.cmake, and links yukon into its executable.

if(NOT PICO_BOARD STREQUAL "pimoroni_yukon")
    message(FATAL_ERROR "The Yukon library needs PICO_BOARD set to pimoroni_yukon, not '${PICO_BOARD}'")
endif()

if(NOT PIMORONI_PICO_PATH)
    message(FATAL_ERROR "The Yukon library needs the Pimoroni Pico libraries. Include pimoroni_pico_import.cmake first.")
endif()

if(NOT TARGET rgbled)
    include(${PIMORONI_PICO_PATH}/drivers/rgbled/rgbled.cmake)
endif()

set(YUKON_DRIVERS_DIR ${CMAKE_CURRENT_LIST_DIR}/../../drivers)

add_library(yukon INTERFACE)

target_sources(yukon INTERFACE
    ${CMAKE_CURRENT_LIST_DIR}/errors.cpp
    ${CMAKE_CURRENT_LIST_DIR}/float_repr.cpp
    ${CMAKE_CURRENT_LIST_DIR}/logging.cpp
    ${CMAKE_CURRENT_LIST_DIR}/yukon.cpp
    ${CMAKE_CURRENT_LIST_DIR}/modules/common.cpp
    ${CMAKE_CURRENT_LIST_DIR}/modules/mech_key.cpp
    ${CMAKE_CURRENT_LIST_DIR}/modules/potentiometer.cpp
    ${YUKON_DRIVERS_DIR}/tca9555/tca9555.c
)

target_include_directories(yukon INTERFACE
    ${CMAKE_CURRENT_LIST_DIR}
    ${YUKON_DRIVERS_DIR}/tca9555
)

target_link_libraries(yukon INTERFACE pico_stdlib hardware_adc hardware_i2c rgbled)
