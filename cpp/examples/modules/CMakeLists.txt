foreach(EXAMPLE
        mech_key/rainbow_key
        potentiometer/rainbow_pot
        proto/buzzer
        big_motor/single_motor
        dual_motor/two_motors
        quad_servo/four_servos
        led_strip/single_strip
        dual_output/two_outputs
        bench_power/single_power
        serial_servo/detect_servo
        serial_servo/move_servo
        serial_servo/drive_servo
        serial_servo/all_servos
        serial_servo/calibrate_servo)
    get_filename_component(NAME ${EXAMPLE} NAME)
    add_executable(yukon_${NAME} ${EXAMPLE}.cpp)
    target_link_libraries(yukon_${NAME} yukon)
    pico_enable_stdio_usb(yukon_${NAME} 1)
    pico_add_extra_outputs(yukon_${NAME})
endforeach()
