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
* Slot pins are isolated from power-on, not just after a soft reset, so module LEDs no longer glow at boot
* Board files are kept when upgrading from 1.0.3

**Yukon library**

* Breaking: `KNOWN_MODULES` holds a row of name, file and `SIGNATURE` for each module rather than its class, and a module's own `is_module()` is no longer called
* Breaking: `AXServo()`, `AXServo.detect()` and `AXServoBroadcaster()` take their timeout in seconds, as `LXServo` does
* Breaking: serial servo functions that read from a servo return `None` for an invalid reply, rather than NAN or raising `TimeoutError`
* Added `add_known_module()`, to add a custom module from a program's own files
* Added the Mechanical Key + RGB, Potentiometer + RGB and Micro SD Card modules, with docs and examples
* Added `init_rgb=False` to the key and potentiometer modules, so up to six can be used at once, and `ClusterLED` to drive their LEDs from a `PWMCluster`
* Added `rgbw` and `color_order` to `LEDStripModule`, for RGBW strips and other colour orders
* Added `AXServo` and `AXServoBroadcaster`, for Dynamixel AX serial bus servos, with docs and examples, contributed by @JohnNichol
* Added `HerkuleXServo` and `HerkuleXServoBroadcaster`, for HerkuleX serial bus servos such as the DRS-0101, with docs and examples
* Moved the serial servo examples into a folder per brand
* Fixed serial bus servo replies being garbled or missed, which made about half of LX servo ID reads fail
* Fixed `AXServo` speeds rounding to the nearest 0.5, and `AXServoBroadcaster.configure_all_faults()` raising on every call
* `verify_and_initialise()` refuses modules that need the same hardware, unless given `allow_shared_hardware=True`
* Importing the library only loads the classes of the modules fitted
* Log messages are only built when the logging level will print them
* The startup message names where the library was loaded from
* WavPlayer reads WAV files with tags before their audio, refuses formats it cannot play, and gained `ibuf_ms` and resuming from a `position`
* Added brushless motor examples and docs for three Big Motor + Encoder Modules
* `assign_monitor_action()` accepts `None` to clear an action
* Corrected the module docs where they disagreed with the drivers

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
