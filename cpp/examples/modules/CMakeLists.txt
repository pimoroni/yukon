foreach(EXAMPLE
        audio_amp/tone_song
        audio_amp/wav_play
        audio_amp/wav_play_from_sd
        mech_key/rainbow_key
        micro_sd/data_logger
        micro_sd/read_directory
        potentiometer/rainbow_pot
        proto/buzzer
        big_motor/single_motor
        dual_motor/two_motors
        quad_servo/four_servos
        led_strip/single_strip
        dual_output/two_outputs
        bench_power/single_power
        serial_servo/lx/detect_servo
        serial_servo/lx/move_servo
        serial_servo/lx/drive_servo
        serial_servo/lx/all_servos
        serial_servo/lx/calibrate_servo
        serial_servo/dynamixel/detect_servo
        serial_servo/dynamixel/move_servo
        serial_servo/dynamixel/drive_servo
        serial_servo/dynamixel/all_servos
        serial_servo/dynamixel_x/detect_servo
        serial_servo/dynamixel_x/move_servo
        serial_servo/dynamixel_x/drive_servo
        serial_servo/dynamixel_x/all_servos
        serial_servo/dynamixel_x/calibrate_servo
        serial_servo/feetech/detect_servo
        serial_servo/feetech/move_servo
        serial_servo/feetech/drive_servo
        serial_servo/feetech/all_servos
        serial_servo/feetech/calibrate_servo
        serial_servo/herkulex/detect_servo
        serial_servo/herkulex/move_servo
        serial_servo/herkulex/drive_servo
        serial_servo/herkulex/all_servos
        serial_servo/herkulex/calibrate_servo)
    # An example in a folder within its module's folder, such as serial_servo/lx, takes that folder's
    # name as a prefix, so the examples for each servo brand get their own target names
    get_filename_component(NAME ${EXAMPLE} NAME)
    get_filename_component(FOLDER ${EXAMPLE} DIRECTORY)
    if(FOLDER MATCHES "/")
        get_filename_component(SUBFOLDER ${FOLDER} NAME)
        set(NAME ${SUBFOLDER}_${NAME})
    endif()

    add_executable(yukon_${NAME} ${EXAMPLE}.cpp)
    target_link_libraries(yukon_${NAME} yukon)
    pico_enable_stdio_usb(yukon_${NAME} 1)
    pico_add_extra_outputs(yukon_${NAME})
endforeach()

# Build the Python example's WAV files into wav_play, finding them through the include path
target_sources(yukon_wav_play PRIVATE audio_amp/wav_files.S)
target_include_directories(yukon_wav_play PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../../../examples/modules/audio_amp)
