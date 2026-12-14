# Mechanical Key + RGB Module - Micropython Examples <!-- omit in toc -->

<img src="https://shop.pimoroni.com/cdn/shop/files/yukon-26.jpg?width=1000" width="500">

These are the micropython examples for the [Mechanical Key + RGB Module for Yukon](https://shop.pimoroni.com/products/mechanical-key-rgb-module-for-yukon).

- [Examples](#examples)
  - [Rainbow Key](#rainbow-key)
  - [Multiple Keys](#multiple-keys)
  - [All Keys](#all-keys)
  - [USB Keyboard](#usb-keyboard)


## Examples

### Rainbow Key
[rainbow_key.py](rainbow_key.py)

Show a cycling rainbow on the LED of a Mechanical Key + RGB Module connected to Slot1.
The LED turns white while the key is held.


### Multiple Keys
[multiple_keys.py](multiple_keys.py)

Toggle the LEDs of a set of Mechanical Key + RGB Modules connected to Slots.
Each key lights its own LED in a different colour.


### All Keys
[all_keys.py](all_keys.py)

Toggle the LEDs of up to 6 Mechanical Key + RGB Modules connected to Slots, using a PWMCluster.
Each key lights its own LED in a different colour.


### USB Keyboard
[usb_keyboard.py](usb_keyboard.py)

Turn a set of Mechanical Key + RGB Modules connected to Slots into a USB keyboard.
Each key sends its own key combination to the computer, and brightens its LED while held.

This uses the usb-device-keyboard package, which Yukon's firmware includes.
