# The Yukon C++ library, as an INTERFACE target named yukon. A project includes this after
# pico_sdk_init() and pimoroni_pico_import.cmake, and links yukon into its executable.

if(NOT PICO_BOARD STREQUAL "pimoroni_yukon")
    message(FATAL_ERROR "The Yukon library needs PICO_BOARD set to pimoroni_yukon, not '${PICO_BOARD}'")
endif()

if(NOT PIMORONI_PICO_PATH)
    message(FATAL_ERROR "The Yukon library needs the Pimoroni Pico libraries. Include pimoroni_pico_import.cmake first.")
endif()

foreach(DRIVER rgbled motor encoder servo plasma fatfs pid)
    if(NOT TARGET ${DRIVER})
        include(${PIMORONI_PICO_PATH}/drivers/${DRIVER}/${DRIVER}.cmake)
    endif()
endforeach()

set(YUKON_DRIVERS_DIR ${CMAKE_CURRENT_LIST_DIR}/../../drivers)

add_library(yukon INTERFACE)

target_sources(yukon INTERFACE
    ${CMAKE_CURRENT_LIST_DIR}/errors.cpp
    ${CMAKE_CURRENT_LIST_DIR}/float_repr.cpp
    ${CMAKE_CURRENT_LIST_DIR}/logging.cpp
    ${CMAKE_CURRENT_LIST_DIR}/yukon.cpp
    ${CMAKE_CURRENT_LIST_DIR}/modules/common.cpp
    ${CMAKE_CURRENT_LIST_DIR}/modules/audio_amp.cpp
    ${CMAKE_CURRENT_LIST_DIR}/modules/bench_power.cpp
    ${CMAKE_CURRENT_LIST_DIR}/modules/big_motor.cpp
    ${CMAKE_CURRENT_LIST_DIR}/modules/dual_motor.cpp
    ${CMAKE_CURRENT_LIST_DIR}/modules/dual_output.cpp
    ${CMAKE_CURRENT_LIST_DIR}/modules/led_strip.cpp
    ${CMAKE_CURRENT_LIST_DIR}/modules/mech_key.cpp
    ${CMAKE_CURRENT_LIST_DIR}/modules/micro_sd.cpp
    ${CMAKE_CURRENT_LIST_DIR}/modules/potentiometer.cpp
    ${CMAKE_CURRENT_LIST_DIR}/modules/proto.cpp
    ${CMAKE_CURRENT_LIST_DIR}/modules/quad_servo_direct.cpp
    ${CMAKE_CURRENT_LIST_DIR}/modules/quad_servo_reg.cpp
    ${CMAKE_CURRENT_LIST_DIR}/modules/rm2_wireless.cpp
    ${CMAKE_CURRENT_LIST_DIR}/modules/serial_servo.cpp
    ${CMAKE_CURRENT_LIST_DIR}/devices/audio.cpp
    ${CMAKE_CURRENT_LIST_DIR}/devices/lx_servo.cpp
    ${CMAKE_CURRENT_LIST_DIR}/devices/dynamixel_servo.cpp
    ${CMAKE_CURRENT_LIST_DIR}/devices/dynamixel_x_servo.cpp
    ${CMAKE_CURRENT_LIST_DIR}/devices/feetech_servo.cpp
    ${CMAKE_CURRENT_LIST_DIR}/devices/herkulex_servo.cpp
    ${CMAKE_CURRENT_LIST_DIR}/devices/sd_card.cpp
    ${YUKON_DRIVERS_DIR}/tca9555/tca9555.c
)

target_include_directories(yukon INTERFACE
    ${CMAKE_CURRENT_LIST_DIR}
    ${YUKON_DRIVERS_DIR}/tca9555
)

pico_generate_pio_header(yukon ${CMAKE_CURRENT_LIST_DIR}/devices/audio_i2s.pio)

target_link_libraries(yukon INTERFACE pico_stdlib hardware_adc hardware_clocks hardware_dma hardware_i2c hardware_irq hardware_pio hardware_pwm hardware_spi hardware_uart rgbled motor encoder servo plasma fatfs pid)

# The RM2 Wireless Module's support, as an INTERFACE target named yukon_wireless, linked beside yukon and
# a pico_cyw43_arch library. Yukon's board definition has no wireless chip, so the project sets
# PICO_CYW43_SUPPORTED before pico_sdk_init() for the SDK to provide the driver. The chip starts on
# Slot 5's fast pins until RM2WirelessModule moves it to the slot it is registered with.
if(TARGET pico_cyw43_driver)
    add_library(yukon_wireless INTERFACE)

    target_compile_definitions(yukon_wireless INTERFACE
        YUKON_WIRELESS=1
        CYW43_PIN_WL_DYNAMIC=1
        CYW43_PIO_CLOCK_DIV_DYNAMIC=1
        CYW43_DEFAULT_PIN_WL_REG_ON=16u
        CYW43_DEFAULT_PIN_WL_CS=17u
        CYW43_DEFAULT_PIN_WL_CLOCK=18u
        CYW43_DEFAULT_PIN_WL_DATA_OUT=19u
        CYW43_DEFAULT_PIN_WL_DATA_IN=19u
        CYW43_DEFAULT_PIN_WL_HOST_WAKE=19u
    )

    target_link_libraries(yukon_wireless INTERFACE yukon)
endif()
