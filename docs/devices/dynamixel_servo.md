# Dynamixel Servo Class - Library Reference <!-- omit in toc -->

This is the library reference for the `AXServo` class used to drive Dynamixel AX-series servos (for example, AX-12W) with Pimoroni Yukon's [Serial Bus Servo Module](https://pimoroni.com/yukon), and for the `XServo` class used to drive Dynamixel X-series servos (for example, XL330-M288-T), which use Dynamixel Protocol 2.0.

A function that reads from a servo returns `None`, or `(None, None)` for one that returns two values, if the servo's reply is invalid. If the servo does not reply at all, it raises a `TimeoutError`.

- [Reference](#reference)
  - [Constants](#constants)
  - [Functions](#functions)
- [X Servos](#x-servos)
  - [Differences from AX Servos](#differences-from-ax-servos)
  - [X Servo Constants](#x-servo-constants)
  - [X Servo Functions](#x-servo-functions)

## Reference

### Constants

```python
BAUD_RATE = 1000000
SERVO_MODE = 0
MOTOR_MODE = 1
DEFAULT_READ_TIMEOUT = 0.05
```

### Functions

```python
# Initialisation
AXServo(id: int, uart, duplexer, timeout: float=AXServo.DEFAULT_READ_TIMEOUT, debug_pin=None)

# Identification
id -> int

@staticmethod
detect(id: int, uart, duplexer, timeout: float=AXServo.DEFAULT_READ_TIMEOUT) -> bool

verify_id() -> None
change_id(new_id: int) -> None

# Power Control
enable() -> None
disable() -> None
is_enabled() -> int

# Movement Control
mode() -> int
move_to(angle: float, deg_per_sec: float) -> None
queue_move(angle: float, deg_per_sec: float) -> None
start_queued() -> None
drive_at(speed: float) -> None
last_move() -> tuple[float, float]
last_speed() -> float
stop() -> None

# LED Control
is_led_on() -> int
set_led(value: int) -> None

# Sensing
read_angle() -> float
read_voltage() -> float
read_temperature() -> int

# Limit Settings
angle_limits() -> tuple[float, float]
voltage_limits() -> tuple[float, float]
temperature_limit() -> int
torque_limit() -> int
punch() -> int
set_angle_limits(lower_degrees: float, upper_degrees: float) -> None
set_voltage_limits(low_v: float, high_v: float) -> None
set_temperature_limit(limit: int) -> None
set_torque_limit(torque_limit: int) -> None
set_punch(punch: int) -> None

# Fault Settings
fault_config() -> tuple[int, int]
configure_faults(led_bits: int=None, shutdown_bits: int=None) -> None


```

```python
AXServoBroadcaster(uart: UART,
                   duplexer: Duplexer,
                   timeout: float=DEFAULT_READ_TIMEOUT,
                   debug_pin: Pin=None)

# Power Control
enable_all() -> None
disable_all() -> None

# Movement Control
move_all_to(angle: float, deg_per_sec: float) -> None
queue_move_all(angle: float, deg_per_sec: float) -> None
start_all_queued() -> None
drive_all_at(speed: float) -> None

# LED Control
set_all_leds(value: int) -> None

# Limit Settings
set_all_angle_limits(lower: float, upper: float) -> None
set_all_voltage_limits(lower: float, upper: float) -> None
set_all_temperature_limits(limit: int) -> None
set_all_torque_limit(torque_limit: int) -> None
set_all_punch(punch: int) -> None

# Fault Settings
configure_all_faults(led_bits: int, shutdown_bits: int) -> None
```

#### Notes

- `AXServo.detect()` checks whether a servo with the specified ID is present on the bus.
- `move_to()` and `queue_move()` operate in servo mode, while `drive_at()` operates in motor mode.
- `angle_limits()` returns `(-150.0, -150.0)` when the servo is in motor mode.
- Broadcasting operations are limited; some reads and actions are not allowed when using `AXServo.BROADCAST_ID`.


## X Servos

Dynamixel X-series servos, such as the XL330, XL430 and XM430, use Dynamixel Protocol 2.0 and are driven by the `XServo` class, imported from `pimoroni_yukon.devices.dynamixel_x_servo`. Only their TTL versions, whose names end in `-T`, connect to the Serial Bus Servo Module. Their `-R` versions use RS-485.

```python
from pimoroni_yukon.devices.dynamixel_x_servo import XServo, BAUD_RATE

module = SerialServoModule(BAUD_RATE)
servo = XServo(1, module.uart, module.duplexer)
```

:warning: X servos differ widely in the voltage they accept. An XL330 takes 3.7V to 6.0V, while an XL430 takes 6.5V to 12V. Check your servo's rating against your supply, and set Yukon's `voltage_limit` to match.


### Differences from AX Servos

* The factory ID is 1 and the factory baud rate is 57600, which `XServo.FACTORY_ID` and `BAUD_RATE` give.
* `move_to(angle, duration)` takes a duration in seconds, up to 32.7 seconds, as `LXServo` does. To do this, it sets the servo's Drive Mode to a time-based profile, which the servo keeps.
* Positions cover a full turn, at 4096 steps per turn. In motor mode, `read_angle()` counts whole turns, so it can go beyond 180 degrees.
* `drive_at(1.0)` drives at the servo's velocity limit.
* `read_current()` returns the servo's current, on servos that measure it, such as the XL330.
* The ID, mode, angle offset and limits are kept in the servo's EEPROM, which it only writes with its torque off. `XServo` turns the torque off for these writes, so the servo goes briefly limp, and on again if it was on.
* There is no queued movement, punch or torque limit.
* `read_status()` returns the servo's hardware errors, as a combination of the error constants. A hardware error turns the servo's torque off, and `reboot()` clears it.


### X Servo Constants

```python
BAUD_RATE = 57600

SERVO_MODE = 0
MOTOR_MODE = 1
DEFAULT_READ_TIMEOUT = 0.05

OVER_VOLTAGE = 0x01
OVER_TEMPERATURE = 0x04
ENCODER_FAULT = 0x08
ELECTRICAL_SHOCK = 0x10
OVER_LOADED = 0x20

FACTORY_ID = 1
BROADCAST_ID = 0xFE
```


### X Servo Functions

```python
# Initialisation
XServo(id: int,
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

# LED Control
is_led_on() -> bool
set_led(value: bool) -> None

# Sensing
read_angle() -> float
read_speed() -> float
read_current() -> int
read_voltage() -> float
read_temperature() -> int

# Fault Status
read_status() -> int
reboot() -> None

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
XServoBroadcaster(uart: UART,
                  duplexer: Duplexer,
                  timeout: float=DEFAULT_READ_TIMEOUT)

# Power Control
enable_all() -> None
disable_all() -> None

# Movement Control
move_all_to(angle: float, duration: float) -> None

# LED Control
set_all_leds(value: bool) -> None
```
