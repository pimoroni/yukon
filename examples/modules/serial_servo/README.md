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
- [Feetech Servos](#feetech-servos)
  - [Detect Feetech Servo](#detect-feetech-servo)
  - [Move Feetech Servo](#move-feetech-servo)
  - [Drive Feetech Servo](#drive-feetech-servo)
  - [All Feetech Servos](#all-feetech-servos)
  - [Calibrate Feetech Servo](#calibrate-feetech-servo)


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


## Feetech Servos

These examples are for Feetech STS servos, such as the STS3215 and STS3032. They communicate at 1Mbps, so each creates its `SerialServoModule` at that baud rate. Their connectors have their pins in the reverse order to the module's, so swap the cable's ground and data wires first, as described in [Connecting a Feetech Servo](/docs/modules/serial_servo.md#connecting-a-feetech-servo). Feetech sell STS servos for different supplies, so set each example's `VOLTAGE_LIMIT` to suit your servo.


### Detect Feetech Servo
[feetech/detect_servo.py](feetech/detect_servo.py)

Detect any Feetech STS servos that are attached to a Serial Bus Servo module connected to Slot1.


### Move Feetech Servo
[feetech/move_servo.py](feetech/move_servo.py)

Move a Feetech STS servo between two angles with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.


### Drive Feetech Servo
[feetech/drive_servo.py](feetech/drive_servo.py)

Drive a Feetech STS servo continuously (aka wheel mode) at a speed with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.


### All Feetech Servos
[feetech/all_servos.py](feetech/all_servos.py)

Move a set of Feetech STS servos attached to a set of Serial Bus Servo modules connected to Slots.
A wave pattern will be played on the attached servos.


### Calibrate Feetech Servo
[feetech/calibrate_servo.py](feetech/calibrate_servo.py)

Calibrate a Feetech STS servo's angle offset with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.
