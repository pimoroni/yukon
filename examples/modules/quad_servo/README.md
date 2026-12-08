# Quad Servo Modules - Micropython Examples <!-- omit in toc -->

<img src="https://shop.pimoroni.com/cdn/shop/files/yukon-12.jpg?width=1000" width="500">

These are the micropython examples for the [Quad Servo Modules for Yukon](https://shop.pimoroni.com/products/quad-servo-module-for-yukon).

- [Examples](#examples)
  - [Four Servos](#four-servos)
  - [Multiple Servos](#multiple-servos)
  - [All Servos](#all-servos)
  - [Servo Feedback](#servo-feedback)
  - [Pot Servo](#pot-servo)


## Examples

### Four Servos
[four_servos.py](four_servos.py)

Drive up to four servos from a Quad Servo Module connected to Slot1.
A wave pattern will be played on the attached servos.


### Multiple Servos
[multiple_servos.py](multiple_servos.py)

Drive up to 16 servos from a set of Quad Servo Modules connected to Slots.
A wave pattern will be played on the attached servos.


### All Servos
[all_servos.py](all_servos.py)

Drive up to 24 servos from a set of Quad Servo Modules connected to Slots, using a ServoCluster.
A wave pattern will be played on the attached servos.


### Servo Feedback
[servo_feedback.py](servo_feedback.py)

Read the analog inputs of Quad Servo Direct modules connected to Slots.


### Pot Servo
[pot_servo.py](pot_servo.py)

Move up to four servos on a Quad Servo Module connected to Slot5 by turning
Potentiometer + RGB Modules connected to Slot4, Slot3, Slot1 and Slot6, one for each servo in that order.
Each potentiometer's LED shows a colour that matches its servo's angle.
