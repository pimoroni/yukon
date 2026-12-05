# RM2 Wireless Module - Micropython Examples <!-- omit in toc -->

<img src="https://shop.pimoroni.com/cdn/shop/files/wireless-1_1500x1500_crop_center.jpg" width="500">

These are micropython examples for the [RM2 Wireless Module for Yukon](https://shop.pimoroni.com/products/rm2-wireless-module-for-yukon).

- [Examples](#examples)
  - [Detect Module](#detect-module)
  - [WiFi Scan](#wifi-scan)
  - [Cheerlights](#cheerlights)
  - [Read Game Pad](#read-game-pad)
  - [Read Keyboard](#read-keyboard)


## Examples

### Detect Module
[detect_module.py](detect_module.py)

A boilerplate example showing how to detect if the RM2 Wireless Module is attached to Yukon prior to performing any wireless operations.


### WiFi Scan
[wifi_scan.py](wifi_scan.py)

Periodically scan for available WiFi networks using a RM2 Wireless Module connected to Slot 5, and print out their details.


### Cheerlights

[cheerlights.py](cheerlights.py)

Obtain the current CheerLights colour from the internet and show it on an LED Strip connected to Yukon. For more information about CheerLights, visit: https://cheerlights.com/

This example requires a secrets.py file to be on your board's file system with the credentials of your WiFi network.


### Read Game Pad

[read_gamepad.py](read_gamepad.py)

Read a Bluetooth game pad paired straight to Yukon, using a RM2 Wireless Module connected to Slot 5. Every change of a button or axis is printed by name, and LED B blinks on each press or movement.

The first time, put the pad into pairing mode and Yukon finds it, pairs, and saves its link key to `/gamepad_key.txt` on the board. From then on switching the pad on is enough. Hold "A" while the program starts to pair a different pad. Set `PAD_MAPPING` to the pad and mode in use, from those listed in [Bluetooth Controllers](/docs/bluetooth_controllers.md#supported-controllers).

This example needs the `bluetooth_controllers` library, which the wireless firmware with filesystem includes. Otherwise copy [lib/bluetooth_controllers](/lib/bluetooth_controllers) to the board's `lib` directory.


### Read Keyboard

[read_keyboard.py](read_keyboard.py)

Type into Yukon from a Bluetooth keyboard paired straight to the board, using a RM2 Wireless Module connected to Slot 5. Every key press and release is printed by name, each line is printed when Enter is pressed, and LED B blinks on each press. Characters are typed for a US layout.

Pairing works as for the game pad, with the keyboard's link key saved to `/keyboard_key.txt`. This example needs the same `bluetooth_controllers` library.