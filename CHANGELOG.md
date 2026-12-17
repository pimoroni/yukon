# Changelog

1.1.0
-----

**Firmware**

* Updated MicroPython to a v1.30 preview, with pimoroni-pico accepting `Pin` objects in `Servo`, `Motor` and `Encoder`
* The RM2 Wireless Module works in any slot on the wireless build, not just Slot 5
* Added a 512K ROMFS partition, to hold the library as precompiled bytecode and leave more memory free
* Added the `pwm` module, with `PWMCluster` for driving many PWM outputs from one PIO state machine
* Added `MotorCluster.alignment()`
* Added the experimental `brushless` module, with `Brushless` and `BrushlessCluster` for three-phase brushless motors
* Added the experimental `btclassic` module to the wireless build, for pairing Bluetooth game pads and keyboards straight to Yukon
* Added micropython-lib's `usb-device-hid` and `usb-device-keyboard` packages, for using Yukon as a USB keyboard or media controller
* Slot pins are isolated from power-on, not just after a soft reset, so module LEDs no longer glow at boot
* Moved the TCA9555 IO expander driver to `drivers/`, shared with the C++ library, and fixed `tca_gpio_set_polarity()` storing the polarity in the output cache
* Board files are kept when upgrading from 1.0.3

**Yukon library**

* Breaking: `KNOWN_MODULES` holds a row of name, file and `SIGNATURE` for each module rather than its class, and a module's own `is_module()` is no longer called
* Breaking: `AXServo()`, `AXServo.detect()` and `AXServoBroadcaster()` take their timeout in seconds, as `LXServo` does
* Breaking: serial servo functions that read from a servo return `None` for an invalid reply, rather than NAN or raising `TimeoutError`
* Added `add_known_module()`, to add a custom module from a program's own files
* Added the Mechanical Key + RGB, Potentiometer + RGB and Micro SD Card modules, with docs and examples
* Added `init_rgb=False` to the key and potentiometer modules, so up to six can be used at once, and `ClusterLED` to drive their LEDs from a `PWMCluster`
* Added `rgbw` and `color_order` to `LEDStripModule`, for RGBW strips and other colour orders
* Added `temperature_limit` to the modules with a thermistor, and `current_limit` to `BigMotorModule`, to lower the limits that turn off the output
* Added `AXServo` and `AXServoBroadcaster`, for Dynamixel AX serial bus servos, with docs and examples, contributed by @JohnNichol
* Added `HerkuleXServo` and `HerkuleXServoBroadcaster`, for HerkuleX serial bus servos such as the DRS-0101, with docs and examples
* Added `XServo` and `XServoBroadcaster`, for Dynamixel X serial bus servos such as the XL330, XL430 and XM430, with docs and examples
* Added `STSServo`, `SCSServo` and their broadcasters, for Feetech STS and SCS serial bus servos such as the STS3215, STS3032 and SC09, with docs and examples
* Moved the serial servo examples into a folder per brand
* Added the experimental `bluetooth_controllers` library, with `Connection`, `Gamepad` and `Keyboard`, docs and examples, and the RC Rover and a Remote Spider Tank driven from a game pad
* Fixed serial bus servo replies being garbled or missed, which made about half of LX servo ID reads fail
* Fixed `AXServo` speeds rounding to the nearest 0.5, and `AXServoBroadcaster.configure_all_faults()` raising on every call
* `verify_and_initialise()` refuses modules that need the same hardware, unless given `allow_shared_hardware=True`
* Importing the library only loads the classes of the modules fitted
* Log messages are only built when the logging level will print them
* The startup message names where the library was loaded from
* WavPlayer reads WAV files with tags before their audio, refuses formats it cannot play, and gained `ibuf_ms` and resuming from a `position`
* Added brushless motor examples and docs for three Big Motor + Encoder Modules
* Added examples that control the LED Strip, Quad Servo, LX serial servo, Big Motor and Dual Motor modules from Potentiometer + RGB Modules
* Added USB keyboard and volume knob examples for the Mechanical Key and Potentiometer modules, and a Media Controller showcase
* Fixed `AudioAmpModule.read_i2c_reg()` always returning 0xFF, `detect_i2c()` always returning `None`, and `WavPlayer.play_tone()` refusing a frequency that is not a whole number
* Fixed `BenchPowerModule.is_enabled()` raising `AttributeError`, and `QuadServoRegModule.read_temperature()` refusing a `samples` argument
* Fixed slot numbers resolving to the wrong slot, and readings printing out of order, when the library is precompiled, such as in the ROMFS partition
* `assign_monitor_action()` accepts `None` to clear an action
* Limit errors say "set limit" rather than "user set limit", since the limit may be the default
* Corrected the module docs where they disagreed with the drivers

**C++ library**

* Added a C++ library for the Pico SDK in `cpp/`, matching the Python library's `Yukon` class and module classes, with examples and a CI build
* Every module has a class, as do the LX, Dynamixel AX, Dynamixel X, Feetech STS, Feetech SCS and HerkuleX serial bus servos and the Audio Amp's `WavPlayer`, which plays WAV files from memory or a Micro SD card
* The RM2 Wireless Module is supported in any slot through the Pico SDK's wireless library, with Bluetooth not yet included
* Added `temperature_limit` to the modules with a thermistor, and `current_limit` to `BigMotorModule`, as in the Python library

**Yukon Control**

* Added the experimental Yukon Control, a firmware built on the C++ library that lets a Raspberry Pi or computer drive Yukon's modules with text commands over USB or a UART on the expansion header
* A failsafe turns the output off if the computer goes quiet, and Yukon keeps monitoring its voltage, current and temperature throughout
* Supports the Big Motor + Encoder, Dual Motor, Dual Switched Output, Bench Power and both Quad Servo modules, with docs and Python examples for the computer side

1.0.3
-----

* Added support for the RM2 Wireless Module, in Slot 5 only
* Breaking: the wireless and non-wireless builds share one flash layout, so upgrading from 1.0.2 or earlier deletes the board's files

1.0.2
-----

* Updated MicroPython to v1.23
* Updated WavPlayer to the improved version from PicoFX
* CI: Updated actions to fix nodejs deprecation warnings
* Made filesystem builds smaller, through improvements to dir2uf2

1.0.1
-----

* Raised the allowed temperature of the Dual Motor and Dual Switched Output modules from 50 to 70
* Fixed `UnderVoltageError` not triggering when `monitored_sleep()` is given a short sleep
* Changed main to host, to match the product pages
* Updated documentation

1.0.0
-----

* First release, shipped on launch day Yukons
