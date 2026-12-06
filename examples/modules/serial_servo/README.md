# Serial Bus Servo Module - Micropython Examples <!-- omit in toc -->

<img src="https://shop.pimoroni.com/cdn/shop/files/yukon-serial-servo_1500x1500_crop_center.jpg" width="500">

These are the micropython examples for the [Serial Servo Module for Yukon](https://shop.pimoroni.com/products/serial-servo-module-for-yukon).

- [LX Servos](#lx-servos)
  - [Detect LX Servo](#detect-lx-servo)
  - [Move LX Servo](#move-lx-servo)
  - [Drive LX Servo](#drive-lx-servo)
  - [All LX Servos](#all-lx-servos)
  - [Calibrate LX Servo](#calibrate-lx-servo)
- [Dynamixel Servos](#dynamixel-servos)
  - [Detect Dynamixel Servo](#detect-dynamixel-servo)
  - [Move Dynamixel Servo](#move-dynamixel-servo)
  - [Drive Dynamixel Servo](#drive-dynamixel-servo)
  - [All Dynamixel Servos](#all-dynamixel-servos)
- [Dynamixel X Servos](#dynamixel-x-servos)
  - [Detect Dynamixel X Servo](#detect-dynamixel-x-servo)
  - [Move Dynamixel X Servo](#move-dynamixel-x-servo)
  - [Drive Dynamixel X Servo](#drive-dynamixel-x-servo)
  - [All Dynamixel X Servos](#all-dynamixel-x-servos)
  - [Calibrate Dynamixel X Servo](#calibrate-dynamixel-x-servo)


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


## Dynamixel Servos

These examples are for Dynamixel AX servos from Robotis, such as the AX-12A. They communicate at 1Mbps, so each creates its `SerialServoModule` at that baud rate. AX servos have no angle offset, so there is no calibrate example.


### Detect Dynamixel Servo
[dynamixel/detect_servo.py](dynamixel/detect_servo.py)

Detect any Dynamixel AX servos that are attached to a Serial Bus Servo module connected to Slot1.


### Move Dynamixel Servo
[dynamixel/move_servo.py](dynamixel/move_servo.py)

Move a Dynamixel AX servo between two angles with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.


### Drive Dynamixel Servo
[dynamixel/drive_servo.py](dynamixel/drive_servo.py)

Drive a Dynamixel AX servo continuously (aka wheel mode) at a speed with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.


### All Dynamixel Servos
[dynamixel/all_servos.py](dynamixel/all_servos.py)

Move a set of Dynamixel AX servos attached to a set of Serial Bus Servo modules connected to Slots.
A wave pattern will be played on the attached servos.


## Dynamixel X Servos

These examples are for Dynamixel X servos from Robotis, such as the XL330-M288-T, which use Dynamixel Protocol 2.0 at a factory 57600bps. Only their TTL versions, ending in `-T`, connect to the module. X servos differ widely in the voltage they accept, so set each example's `VOLTAGE_LIMIT` to suit your servo, such as 6.0V for an XL330 or 12.0V for an XL430.


### Detect Dynamixel X Servo
[dynamixel_x/detect_servo.py](dynamixel_x/detect_servo.py)

Detect any Dynamixel X servos that are attached to a Serial Bus Servo module connected to Slot1.


### Move Dynamixel X Servo
[dynamixel_x/move_servo.py](dynamixel_x/move_servo.py)

Move a Dynamixel X servo between two angles with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.


### Drive Dynamixel X Servo
[dynamixel_x/drive_servo.py](dynamixel_x/drive_servo.py)

Drive a Dynamixel X servo continuously (aka wheel mode) at a speed with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.


### All Dynamixel X Servos
[dynamixel_x/all_servos.py](dynamixel_x/all_servos.py)

Move a set of Dynamixel X servos attached to a set of Serial Bus Servo modules connected to Slots.
A wave pattern will be played on the attached servos.


### Calibrate Dynamixel X Servo
[dynamixel_x/calibrate_servo.py](dynamixel_x/calibrate_servo.py)

Calibrate a Dynamixel X servo's angle offset with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.
