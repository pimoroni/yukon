# Yukon C++ Library

A C++ library for Yukon, matching the Python library's `Yukon` class and module classes, for use with the [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk).

This library is in development. It currently provides the `Yukon` class, the `YukonModule` base class, and classes for these modules:

- Audio Amp (`AudioAmpModule`), with `WavPlayer` in `devices/audio.hpp`
- Bench Power (`BenchPowerModule`)
- Big Motor + Encoder (`BigMotorModule`)
- Dual Motor (`DualMotorModule`)
- Dual Switched Output (`DualOutputModule`)
- LED Strip (`LEDStripModule`)
- Mechanical Key + RGB (`MechKeyModule`)
- Micro SD Card (`MicroSDModule`), with `SDCard` in `devices/sd_card.hpp`
- Potentiometer + RGB (`PotModule`)
- Proto Potentiometer (`ProtoPotModule` and `ProtoPotModule2`)
- Quad Servo Direct (`QuadServoDirectModule`)
- Quad Servo Regulated (`QuadServoRegModule`)
- RM2 Wireless (`RM2WirelessModule`), with the Pico SDK's wireless support through the `yukon_wireless` target
- Serial Bus Servo (`SerialServoModule`), with `LXServo` and `LXServoBroadcaster` for LX servos in `devices/lx_servo.hpp`, `AXServo` and `AXServoBroadcaster` for Dynamixel AX servos in `devices/dynamixel_servo.hpp`, `XServo` and `XServoBroadcaster` for Dynamixel X servos in `devices/dynamixel_x_servo.hpp`, `STSServo`, `STSServoBroadcaster`, `SCSServo` and `SCSServoBroadcaster` for Feetech STS and SCS servos in `devices/feetech_servo.hpp`, and `HerkuleXServo` and `HerkuleXServoBroadcaster` for HerkuleX servos in `devices/herkulex_servo.hpp`

- [Building the Examples](#building-the-examples)
- [Using the Library in Your Own Project](#using-the-library-in-your-own-project)
- [Differences from the Python Library](#differences-from-the-python-library)


## Building the Examples

The examples need Pico SDK 2.3.1 or later, which is the first release with a `pimoroni_yukon` board definition, and the [Pimoroni Pico libraries](https://github.com/pimoroni/pimoroni-pico).

```bash
cmake -S cpp -B build-cpp -DPICO_SDK_PATH=<path to pico-sdk> -DPIMORONI_PICO_PATH=<path to pimoroni-pico>
cmake --build build-cpp
```

Each example builds a `.uf2` file under `build-cpp/examples/` that can be copied to Yukon in bootloader mode. The build limits every example to the flash MicroPython's firmware uses, so copying one over MicroPython leaves your files and its `/rom` partition in place.

The same build makes the Yukon Control firmware, `build-cpp/control/yukon_control.uf2`, which lets a Raspberry Pi or computer drive Yukon over USB or UART. Its commands are described in the [Yukon Control protocol reference](/docs/yukon_control.md).

The `cheerlights` example connects to your WiFi network, so give it your network's credentials when you configure the build, by adding `-DWIFI_SSID=<network name> -DWIFI_PASSWORD=<password>` to the first command, or by setting `WIFI_SSID` and `WIFI_PASSWORD` in your environment.


## Using the Library in Your Own Project

Copy `yukon_import.cmake` and `pimoroni_pico_import.cmake` into your project, then include them as below and link the `yukon` target:

```cmake
set(PICO_BOARD pimoroni_yukon)
include(pico_sdk_import.cmake)
include(pimoroni_pico_import.cmake)
project(my_project C CXX ASM)
set(CMAKE_CXX_STANDARD 17)
pico_sdk_init()

include(yukon_import.cmake)

add_executable(my_project main.cpp)
target_link_libraries(my_project yukon)
pico_enable_stdio_usb(my_project 1)
pico_add_extra_outputs(my_project)
```

Set `YUKON_PATH` to your copy of this repository, or place it beside the Pico SDK in a directory named `yukon`.

To use an RM2 Wireless Module, add `set(PICO_CYW43_SUPPORTED 1)` before `pico_sdk_init()`, as Yukon's board definition has no wireless chip of its own, then link `yukon_wireless` and one of the Pico SDK's wireless libraries, such as `pico_cyw43_arch_lwip_threadsafe_background`:

```cmake
target_link_libraries(my_project yukon_wireless pico_cyw43_arch_lwip_threadsafe_background)
```

Call `yukon.init()` once at the start of your program, after `stdio_init_all()`. Do not return from `main()` when your program finishes, since that halts the chip and its USB connection. Loop instead, as the examples do.


## Differences from the Python Library

The C++ library is built without exceptions, so errors are reported in two ways.

**Errors at run time** are returned as a `YukonError`, such as `YukonError::OVER_CURRENT`, with one value for each exception the Python library raises. `yukon.last_error_message()` gives the same message the Python exception would carry, and `error_name()` gives the exception's name. As with the Python library, the main output is turned off before any error that calls for it is returned.

```cpp
YukonError error = yukon.monitored_sleep(0.5f);
if(error != YukonError::NONE) {
  printf("%s: %s\n", error_name(error), yukon.last_error_message());
}
```

**Incorrect use**, such as a slot number outside 1 to 6 or a module used before `verify_and_initialise()`, stops the program with a message, where the Python library raises a `ValueError` or `RuntimeError`.

Arguments that take `True` or a list of slots in Python take `true` or a list in braces in C++, such as `yukon.verify_and_initialise(false, {1, 3})`.

Sleeps and times use the Pico SDK's types, so `monitor_until_ms()` is `monitor_until()`, taking an `absolute_time_t`.

The module LEDs use the Pimoroni Pico `RGBLED` class, which applies gamma correction, so colours below full brightness appear dimmer than with the Python library's default.

Lists of motors, servos and strips are reached through functions, so `module.motors[0]` in Python is `module.motors(0)` in C++, and `module.motor` is `module.motor()`. A LED Strip Module's single strip is `strip()` for NeoPixels and `dotstar_strip()` for DotStars, since the two use different driver classes.

An `LXServo`, `AXServo`, `XServo`, `STSServo`, `SCSServo` or `HerkuleXServo` is created with `module.uart()` and `module.duplexer()`, then `init()` checks that the servo replies, which the Python library does when the object is created. `init()` returns `false` if the servo did not reply. A read that gets no valid reply returns an empty `std::optional`, where the Python library raises a `TimeoutError` or returns `None` or `nan`. An `AXServo`, `XServo`, `STSServo` or `SCSServo` write returns `false` where the Python library raises, when the servo did not reply or reported an error. Create the module with `SerialServoModule module(AXServo::BAUD_RATE)` for Dynamixel AX servos, `XServo::BAUD_RATE` for Dynamixel X servos, or `STSServo::BAUD_RATE` for Feetech servos.

An `AudioAmpModule` takes the PIO and state machine to play audio with, such as `AudioAmpModule amp(0, 0)`, where the Python library takes an I2S ID. Its player is `amp.player()`. `play_wav()` plays a whole WAV file held in memory, such as one built into the program, the way the `wav_play` example builds in its two files, or a file on a mounted Micro SD card, as the `wav_play_from_sd` example does. A file is read ahead of playback by `player().update()`, which the amp's monitoring calls, so a program playing from the card should call `monitored_sleep()`, `monitor_once()` or `update()` often. `play_tone()` takes its shapes as flags, so a sine and square mix is `WavPlayer::TONE_SINE | WavPlayer::TONE_SQUARE`.

An `RM2WirelessModule` starts the Pico SDK's wireless support when it is initialised, after moving the wireless chip to the module's slot. The program then uses the SDK's own functions, such as `cyw43_arch_enable_sta_mode()` and `cyw43_arch_wifi_connect_timeout_ms()`, where the Python library uses `network.WLAN`. Bluetooth is not yet supported.

The wireless chip is driven by a PIO state machine, which the SDK claims when WiFi is switched on, preferring PIO 1. A module or driver given a fixed state machine, such as a `WavPlayer` or a `PWMCluster`, should use PIO 0 in a program with wireless, or be started before WiFi is switched on. Otherwise it may find its state machine already taken.

A `MicroSDModule`'s `mount()` takes no path. The card becomes the only drive of the [FatFs](http://elm-chan.org/fsw/ff/) library, whose functions such as `f_open()` then reach it at paths such as `/log.txt`. `mount()` returns `false` if the card could not be read. FatFs comes from the Pimoroni Pico libraries, and a program using this library cannot also link their `sdcard` driver.
