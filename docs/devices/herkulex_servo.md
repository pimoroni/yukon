# HerkuleX Servo Class - Library Reference <!-- omit in toc -->

This is the library reference for the `HerkuleXServo` class used to drive HerkuleX servos (tested with the DRS-0101) with Pimoroni Yukon's [Serial Bus Servo Module](https://pimoroni.com/yukon).

HerkuleX servos send and receive on separate wires, so they connect to the module's 4-pin header rather than its 3-pin connectors. See [Connecting a HerkuleX Servo](/docs/modules/serial_servo.md#connecting-a-herkulex-servo).

A function that reads from a servo returns `None`, or `(None, None)` for one that returns two values, if the servo's reply is invalid. If the servo does not reply at all, it raises a `TimeoutError`.

- [Differences from LX Servos](#differences-from-lx-servos)
- [Reference](#reference)
  - [Constants](#constants)
  - [Functions](#functions)


## Differences from LX Servos

`HerkuleXServo` follows the `LXServo` class where it can, but the servos differ in a few ways:

* The factory ID is 253, which `HerkuleXServo.FACTORY_ID` gives.
* `move_to()` takes a duration of up to 2.856 seconds.
* There is no queued movement. To move several servos together, use `HerkuleXServoBroadcaster`.
* The LED has three colours. `set_led()` takes any combination of `LED_GREEN`, `LED_BLUE` and `LED_RED`, and `0` turns it off.
* `read_temperature_raw()` returns the servo's raw temperature reading, as HerkuleX publish no formula to convert it to degrees.
* `brake()` makes the servo resist being turned without driving it, and `disable()` lets it be turned freely by hand.
* `read_status()` returns the faults the servo has detected, as a combination of the fault constants. A fault may turn off the servo's torque, and the servo stays off until `clear_faults()` and `enable()` are called.
* `configure_faults()` takes two combinations of the fault constants: the faults that flash the servo's LED red, and the faults that turn off its torque.
* A new angle offset takes effect the next time the servo is told to move.
* Settings, such as the ID and limits, apply straight away and are kept when the servo is powered off.


## Reference

### Constants

```python
BAUD_RATE = 115200

SERVO_MODE = 0
MOTOR_MODE = 1
DEFAULT_READ_TIMEOUT = 0.1

OVER_VOLTAGE = 0x01
OUTSIDE_ANGLE_LIMITS = 0x02
OVER_TEMPERATURE = 0x04
INVALID_PACKET = 0x08
OVER_LOADED = 0x10
DRIVER_FAULT = 0x20
EEP_DISTORTED = 0x40

LED_GREEN = 0x01
LED_BLUE = 0x02
LED_RED = 0x04

FACTORY_ID = 0xFD
BROADCAST_ID = 0xFE
```


### Functions

```python
# Initialisation
HerkuleXServo(id: int,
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

# Power Control
enable() -> None
disable() -> None
brake() -> None
is_enabled() -> bool

# Movement Control
mode() -> int
move_to(angle: float, duration: float) -> None
drive_at(speed: float) -> None
stop() -> None

# LED Control
led() -> int
set_led(colour: int) -> None

# Sensing
read_angle() -> float
read_speed() -> float
read_voltage() -> float
read_temperature_raw() -> int

# Fault Status
read_status() -> int
clear_faults() -> None

# Angle Settings
angle_offset() -> float
try_angle_offset(offset: float) -> None
save_angle_offset() -> None

# Limit Settings
angle_limits() -> tuple[float, float]
voltage_limits() -> tuple[float, float]
set_angle_limits(lower: float, upper: float) -> None
set_voltage_limits(lower: float, upper: float) -> None

# Fault Settings
fault_config() -> tuple[int, int]
configure_faults(led_faults: int, shutdown_faults: int) -> None
```

```python
HerkuleXServoBroadcaster(uart: UART,
                         duplexer: Duplexer,
                         timeout: float=DEFAULT_READ_TIMEOUT)

# Power Control
enable_all() -> None
disable_all() -> None
brake_all() -> None

# Movement Control
move_all_to(angle: float, duration: float) -> None
drive_all_at(speed: float) -> None

# LED Control
set_all_leds(colour: int) -> None

# Fault Status
clear_all_faults() -> None

# Angle Settings
try_all_angle_offsets(offset: float) -> None
save_all_angle_offsets() -> None

# Limit Settings
set_all_angle_limits(lower: float, upper: float) -> None
set_all_voltage_limits(lower: float, upper: float) -> None

# Fault Settings
configure_all_faults(led_faults: int, shutdown_faults: int) -> None
```
