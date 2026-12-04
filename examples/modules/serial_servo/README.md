# Serial Bus Servo Module - Micropython Examples <!-- omit in toc -->

<img src="https://shop.pimoroni.com/cdn/shop/files/yukon-serial-servo_1500x1500_crop_center.jpg" width="500">

These are the micropython examples for the [Serial Servo Module for Yukon](https://shop.pimoroni.com/products/serial-servo-module-for-yukon).

- [LX Servos](#lx-servos)
  - [Detect LX Servo](#detect-lx-servo)
  - [Move LX Servo](#move-lx-servo)
  - [Drive LX Servo](#drive-lx-servo)
  - [All LX Servos](#all-lx-servos)
  - [Calibrate LX Servo](#calibrate-lx-servo)


## LX Servos

These examples are for LX servos from LewanSoul/HiWonder, such as the LX-16A and LX-224HV.


### Detect LX Servo
[lx/detect_servo.py](lx/detect_servo.py)

Detect any servos that are attached to a Serial Bus Servo module connected to Slot1.


### Move LX Servo
[lx/move_servo.py](lx/move_servo.py)

Move a serial servo between two angles with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.


### Drive LX Servo
[lx/drive_servo.py](lx/drive_servo.py)

Drive a serial servo continuously (aka wheel mode) at a speed with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.


### All LX Servos
[lx/all_servos.py](lx/all_servos.py)

Move a set of serial servos attached to a set of Serial Bus Servo modules connected to Slots.
A wave pattern will be played on the attached servos.


### Calibrate LX Servo
[lx/calibrate_servo.py](lx/calibrate_servo.py)

Calibrate a serial servo's angle offset with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.
