# Serial Bus Servo Module - Micropython Examples <!-- omit in toc -->

<img src="https://shop.pimoroni.com/cdn/shop/files/yukon-serial-servo.jpg?width=1000" width="500">

These are the micropython examples for the [Serial Servo Module for Yukon](https://shop.pimoroni.com/products/serial-servo-module-for-yukon).

- [LX Servos](#lx-servos)
  - [Detect LX Servo](#detect-lx-servo)
  - [Move LX Servo](#move-lx-servo)
  - [Drive LX Servo](#drive-lx-servo)
  - [All LX Servos](#all-lx-servos)
  - [Calibrate LX Servo](#calibrate-lx-servo)
  - [Pot LX Servo](#pot-lx-servo)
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
- [HerkuleX Servos](#herkulex-servos)
  - [Detect HerkuleX Servo](#detect-herkulex-servo)
  - [Move HerkuleX Servo](#move-herkulex-servo)
  - [Drive HerkuleX Servo](#drive-herkulex-servo)
  - [All HerkuleX Servos](#all-herkulex-servos)
  - [Calibrate HerkuleX Servo](#calibrate-herkulex-servo)
- [Feetech Servos](#feetech-servos)
  - [Detect Feetech Servo](#detect-feetech-servo)
  - [Move Feetech Servo](#move-feetech-servo)
  - [Drive Feetech Servo](#drive-feetech-servo)
  - [All Feetech Servos](#all-feetech-servos)
  - [Calibrate Feetech Servo](#calibrate-feetech-servo)
- [Feetech SCS Servos](#feetech-scs-servos)
  - [Detect Feetech SCS Servo](#detect-feetech-scs-servo)
  - [Move Feetech SCS Servo](#move-feetech-scs-servo)
  - [Drive Feetech SCS Servo](#drive-feetech-scs-servo)
  - [All Feetech SCS Servos](#all-feetech-scs-servos)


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


### Pot LX Servo
[lx/pot_servo.py](lx/pot_servo.py)

Move up to five serial servos by turning Potentiometer + RGB Modules connected to Slot6, Slot1, Slot2, Slot3 and Slot4,
one for each servo in that order. This uses a Serial Bus Servo module connected to Slot5.
Each potentiometer's LED shows a colour that matches its servo's angle.
Each servo stays where it is until its potentiometer is turned to the servo's current angle,
with the potentiometer's LED flashing the colour of that angle until then.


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


## HerkuleX Servos

These examples are for HerkuleX servos, such as the DRS-0101. HerkuleX servos send and receive on separate wires, so they connect to the module's 4-pin header rather than its 3-pin connectors, through a cable that crosses the TXD and RXD wires. Their factory ID is 253.


### Detect HerkuleX Servo
[herkulex/detect_servo.py](herkulex/detect_servo.py)

Detect any HerkuleX servos that are attached to a Serial Bus Servo module connected to Slot1.


### Move HerkuleX Servo
[herkulex/move_servo.py](herkulex/move_servo.py)

Move a HerkuleX servo between two angles with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.


### Drive HerkuleX Servo
[herkulex/drive_servo.py](herkulex/drive_servo.py)

Drive a HerkuleX servo continuously (aka wheel mode) at a speed with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.


### All HerkuleX Servos
[herkulex/all_servos.py](herkulex/all_servos.py)

Move a set of HerkuleX servos attached to a set of Serial Bus Servo modules connected to Slots.
A wave pattern will be played on the attached servos.


### Calibrate HerkuleX Servo
[herkulex/calibrate_servo.py](herkulex/calibrate_servo.py)

Calibrate a HerkuleX servo's angle offset with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.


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


## Feetech SCS Servos

These examples are for Feetech SCS servos, such as the SC09. They communicate at 1Mbps, and connect through a cable with its ground and data wires swapped, as STS servos do. SCS servos have no angle offset, so there is no calibrate example.


### Detect Feetech SCS Servo
[feetech_scs/detect_servo.py](feetech_scs/detect_servo.py)

Detect any Feetech SCS servos that are attached to a Serial Bus Servo module connected to Slot1.


### Move Feetech SCS Servo
[feetech_scs/move_servo.py](feetech_scs/move_servo.py)

Move a Feetech SCS servo between two angles with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.


### Drive Feetech SCS Servo
[feetech_scs/drive_servo.py](feetech_scs/drive_servo.py)

Drive a Feetech SCS servo continuously (aka wheel mode) at a speed with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.


### All Feetech SCS Servos
[feetech_scs/all_servos.py](feetech_scs/all_servos.py)

Move a set of Feetech SCS servos attached to a set of Serial Bus Servo modules connected to Slots.
A wave pattern will be played on the attached servos.
