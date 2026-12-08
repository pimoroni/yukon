# The Yukon Control firmware, yukon_control.uf2. It runs TinyUSB itself to present two serial ports,
# so it leaves out the Pico SDK's USB stdio, and keeps the 1200 baud reboot to the bootloader
# through pico_usb_reset.

add_executable(yukon_control
    main.cpp
    link.cpp
    session.cpp
    handlers.cpp
    protocol.cpp
    usb_descriptors.c
)

target_include_directories(yukon_control PRIVATE ${CMAKE_CURRENT_LIST_DIR})
pico_generate_pio_header(yukon_control ${CMAKE_CURRENT_LIST_DIR}/uart.pio)
target_link_libraries(yukon_control yukon pico_multicore pico_unique_id tinyusb_device pico_usb_reset hardware_pio)
target_compile_definitions(yukon_control PRIVATE PICO_ENABLE_USB_RESET_VIA_BAUD_RATE=1)

pico_enable_stdio_usb(yukon_control 0)
pico_enable_stdio_uart(yukon_control 0)
pico_add_extra_outputs(yukon_control)
