# Potentiometer + RGB Module - Micropython Examples <!-- omit in toc -->

<img src="https://shop.pimoroni.com/cdn/shop/files/yukon-31.jpg?width=1000" width="500">

These are the micropython examples for the [Potentiometer + RGB Module for Yukon](https://shop.pimoroni.com/products/potentiometer-rgb-module-for-yukon).

- [Examples](#examples)
  - [Rainbow Pot](#rainbow-pot)
  - [Multiple Pots](#multiple-pots)
  - [All Pots](#all-pots)
  - [USB Volume](#usb-volume)


## Examples

### Rainbow Pot
[rainbow_pot.py](rainbow_pot.py)

Show a colour that matches the angle of a Potentiometer + RGB Module connected to Slot1,
from red at one end of its travel to blue at the other.


### Multiple Pots
[multiple_pots.py](multiple_pots.py)

Set the brightness of each Potentiometer + RGB Module's LED by turning its potentiometer.
Each module in a Slot shows its own colour.


### All Pots
[all_pots.py](all_pots.py)

Set the brightness of the LEDs of up to 6 Potentiometer + RGB Modules connected to Slots by turning their potentiometers, using a PWMCluster.
Each module in a Slot shows its own colour.


### USB Volume
[usb_volume.py](usb_volume.py)

Turn a Potentiometer + RGB Module connected to Slot1 into a USB volume knob.
Turning the potentiometer steps the computer's volume up or down, and its LED shows the position.
The volume is brought to match the potentiometer when the computer connects, and at either end of its travel.

This uses the usb-device-hid package, which Yukon's firmware includes.
