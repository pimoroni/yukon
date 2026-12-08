# Feetech Servo Class - Library Reference <!-- omit in toc -->

This is the library reference for the `STSServo` class used to drive Feetech STS servos (tested with the STS3215 and STS3032) with Pimoroni Yukon's [Serial Bus Servo Module](https://pimoroni.com/yukon), and for the `SCSServo` class used to drive Feetech SCS servos (tested with the SC09).

A Feetech servo's connector has its pins in the reverse order to the module's, so its cable needs two wires swapped. See [Connecting a Feetech Servo](/docs/modules/serial_servo.md#connecting-a-feetech-servo).

A function that reads from a servo returns `None`, or `(None, None)` for one that returns two values, if the servo's reply is invalid. If the servo does not reply at all, it raises a `TimeoutError`.

- [Getting Started](#getting-started)
- [Differences from LX Servos](#differences-from-lx-servos)
- [Reference](#reference)
  - [Constants](#constants)
  - [Functions](#functions)
- [SCS Servos](#scs-servos)
  - [Differences from STS Servos](#differences-from-sts-servos)
  - [SCS Servo Functions](#scs-servo-functions)


## Getting Started

STS servos communicate at 1Mbps, so create the `SerialServoModule` at the `BAUD_RATE` that `pimoroni_yukon.devices.feetech_servo` gives.

```python
from pimoroni_yukon.devices.feetech_servo import STSServo, BAUD_RATE

module = SerialServoModule(BAUD_RATE)
servo = STSServo(1, module.uart, module.duplexer)
```

:warning: Feetech sell STS servos for different supplies, such as 7.4V and 12V versions of the STS3215. Check your servo's rating against your supply, and set Yukon's `voltage_limit` to match.


## Differences from LX Servos

`STSServo` follows the `LXServo` class where it can, but the servos differ in a few ways:

* The factory ID is 1, which `STSServo.FACTORY_ID` gives.
* Positions cover a full turn, at 4096 steps per turn, so `move_to()` takes an angle from -180 to +180 degrees.
* `move_to(angle, duration)` reads the servo's present angle to calculate the speed that covers the distance in the duration. A duration of 0 moves at the servo's top speed, and a move too far for its duration runs at `drive_at(1.0)`'s speed and takes longer.
* `drive_at(1.0)` drives at 3400 steps per second, which is about 300 degrees per second and near an STS3215's top speed. `drive_at()` ramps the servo to a new speed, taking up to 0.7 seconds from a standstill to full speed, while `stop()` stops it at once.
* The ID, mode, angle offset and limits are kept in the servo's EEPROM, so they survive power off. A servo left driving is still in motor mode when next powered on, until it is told to move to an angle.
* Each switch between `move_to()` and `drive_at()` writes to the EEPROM, so avoid switching often. The servo also goes briefly limp during a switch, as `STSServo` turns its torque off while changing the mode. A servo with an angle offset turns by about that offset as it enters motor mode, and `read_angle()` in motor mode leaves the offset out.
* `read_load()` returns the servo's load from -1.0 to 1.0, and `read_current_raw()` returns its raw current reading.
* `is_moving()` reports whether the servo is still moving.
* There is no LED control or queued movement.
* `STSServoBroadcaster` can enable, disable and drive all servos, but not move them to an angle, as each servo's move needs its own present angle.
* `read_status()` returns the faults the servo has detected, as a combination of the fault constants.


## Reference

### Constants

```python
BAUD_RATE = 1000000

SERVO_MODE = 0
MOTOR_MODE = 1
DEFAULT_READ_TIMEOUT = 0.05

OVER_VOLTAGE = 0x01
ANGLE_SENSOR_FAULT = 0x02
OVER_TEMPERATURE = 0x04
OVER_CURRENT = 0x08
OVER_LOADED = 0x20

FACTORY_ID = 1
BROADCAST_ID = 0xFE
```


### Functions

```python
# Initialisation
STSServo(id: int,
         uart: UART,
         duplexer: Duplexer,
         timeout: float=DEFAULT_READ_TIMEOUT)

# Identification
@property
id -> int

@staticmethod
detect(id: int, uart: UART, duplexer: Duplexer, timeout: float=DEFAULT_READ_TIMEOUT) -> bool

verify_id() -> None
change_id(new_id: int) -> None
model_number() -> int

# Power Control
enable() -> None
disable() -> None
is_enabled() -> bool

# Movement Control
mode() -> int
move_to(angle: float, duration: float) -> None
drive_at(speed: float) -> None
stop() -> None
is_moving() -> bool

# Sensing
read_angle() -> float
read_speed() -> float
read_load() -> float
read_current_raw() -> int
read_voltage() -> float
read_temperature() -> int

# Fault Status
read_status() -> int

# Angle Settings
angle_offset() -> float
set_angle_offset(offset: float) -> None

# Limit Settings
angle_limits() -> tuple[float, float]
voltage_limits() -> tuple[float, float]
temperature_limit() -> int
set_angle_limits(lower: float, upper: float) -> None
set_voltage_limits(lower: float, upper: float) -> None
set_temperature_limit(limit: int) -> None
```

```python
STSServoBroadcaster(uart: UART,
                    duplexer: Duplexer,
                    timeout: float=DEFAULT_READ_TIMEOUT)

# Power Control
enable_all() -> None
disable_all() -> None

# Movement Control
drive_all_at(speed: float) -> None
```


## SCS Servos

Feetech SCS servos, such as the SC09, are driven by the `SCSServo` class, imported from the same module. They share the STS servos' baud rate, factory ID and wiring.

```python
from pimoroni_yukon.devices.feetech_servo import SCSServo, BAUD_RATE

module = SerialServoModule(BAUD_RATE)
servo = SCSServo(1, module.uart, module.duplexer)
```


### Differences from STS Servos

* Positions cover 300 degrees at 1024 steps, so `move_to()` takes an angle from -150 to +150 degrees, within the servo's angle limits of -144 to +144 degrees from the factory.
* `move_to(angle, duration)` passes the duration to the servo, up to 9.999 seconds, so it needs no present angle, and `SCSServoBroadcaster` can move all servos together.
* `drive_at()` sets an open-loop power rather than a speed, so the speed depends on the load and the supply, and there is no ramp. An SC09 at 7.4V turned at about 300 degrees per second at `drive_at(0.5)`.
* Motor mode is both angle limits set to 0 in the servo's EEPROM. `SCSServo` remembers the limits it read when created, or that `set_angle_limits()` set, and writes them back when the servo leaves motor mode. A servo created in motor mode gets the factory limits back.
* As with STS servos, each switch between `move_to()` and `drive_at()` writes to the EEPROM and turns the torque off briefly.
* There is no angle offset, so `angle_offset()` and `set_angle_offset()` raise a `NotImplementedError`.
* An SC09 reads 0 from `read_current_raw()`.


### SCS Servo Functions

`SCSServo` has the same functions as `STSServo`, apart from those for the angle offset.

```python
SCSServoBroadcaster(uart: UART,
                    duplexer: Duplexer,
                    timeout: float=DEFAULT_READ_TIMEOUT)

# Power Control
enable_all() -> None
disable_all() -> None

# Movement Control
move_all_to(angle: float, duration: float) -> None
drive_all_at(speed: float) -> None
```
