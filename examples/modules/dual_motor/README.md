# Dual Motor / Bipolar Stepper Module - Micropython Examples <!-- omit in toc -->

<img src="https://shop.pimoroni.com/cdn/shop/files/yukon-05.jpg?width=1000" width="500">

These are the micropython examples for the [Dual Motor / Bipolar Stepper Module for Yukon](https://shop.pimoroni.com/products/dual-motor-bipolar-stepper-module-for-yukon).

- [Examples](#examples)
  - [Two Motors](#two-motors)
  - [Multiple Motors](#multiple-motors)
  - [All Motors](#all-motors)
  - [Single Stepper](#single-stepper)
  - [Pot Motors](#pot-motors)


## Examples

### Two Motors
[two_motors.py](two_motors.py)

Drive up to 2 motors from a Dual Motor Module connected to Slot1.
A wave pattern will be played on the attached motors.


### Multiple Motors
[multiple_motors.py](multiple_motors.py)

Drive up to 8 motors from a set of Dual Motor Modules connected to Slots.
A wave pattern will be played on the attached motors.


### All Motors
[all_motors.py](all_motors.py)

Drive up to 12 motors from a set of Dual Motor Modules connected to Slots, using a MotorCluster.
A wave pattern will be played on the attached motors.


### Single Stepper
[single_stepper.py](single_stepper.py)

Drive a stepper motor from a Dual Motor Module connected to Slot1.
A sequence of movements will be played.


### Pot Motors
[pot_motors.py](pot_motors.py)

Drive 2 motors from a Dual Motor Module connected to Slot5 by turning
two Potentiometer + RGB Modules, connected to Slot3 for the first motor and Slot2 for the second.
The centre of each potentiometer's travel stops its motor, and either end drives it at full speed.
Each potentiometer's LED shows white when its motor is stopped, turning red as it drives forward and blue as it drives backward.
Each motor only starts once its potentiometer is turned to its centre, with that potentiometer's LED flashing white until then.
