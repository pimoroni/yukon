# Brushless Classes - Library Reference (Experimental) <!-- omit in toc -->

This is the library reference for the `Brushless` and `BrushlessCluster` classes used to drive three-phase brushless motors with Pimoroni Yukon's [Big Motor + Encoder Module](https://pimoroni.com/yukon).

These classes come from the experimental `brushless` module built into Yukon's firmware. Their functions may change in future releases.

- [Wiring](#wiring)
- [Driving a Motor](#driving-a-motor)
  - [Choosing a Drive Level](#choosing-a-drive-level)
  - [Stopping](#stopping)
  - [Reusing Pins](#reusing-pins)
- [Reference](#reference)
  - [Constants](#constants)
  - [Brushless Functions](#brushless-functions)
  - [BrushlessCluster Functions](#brushlesscluster-functions)


## Wiring

A brushless motor has three wires, one per phase. Each phase is driven by its own Big Motor + Encoder Module, with the phase's wire connected to the module's `+` terminal and the `-` terminal left unconnected.

<img src="brushless_wiring.jpg" width="600" alt="A brushless motor's three wires connected to Big Motor + Encoder Modules in Slots 1, 2 and 3 of Yukon">

Create each module with `init_motor=False`, so its pins are left free, and pass their `motor_pins` to the brushless class once Yukon has initialised them:

```python
u_module = BigMotorModule(init_motor=False, init_encoder=False)
v_module = BigMotorModule(init_motor=False, init_encoder=False)
w_module = BigMotorModule(init_motor=False, init_encoder=False)

yukon.register_with_slot(u_module, SLOT1)
yukon.register_with_slot(v_module, SLOT2)
yukon.register_with_slot(w_module, SLOT3)
yukon.verify_and_initialise()

motor = Brushless([u_module.motor_pins, v_module.motor_pins, w_module.motor_pins])
```

`Brushless` uses the RP2040's hardware PWM. Slots 1 and 5 share the same PWM hardware, as do Slots 2 and 6, so a `Brushless` cannot use both slots of either pair and will raise a `ValueError` if asked to. `BrushlessCluster` uses a PIO state machine instead, so it has no such limit, and can drive several motors from one state machine.


## Driving a Motor

The classes do not decide how a motor turns. Instead, the program sets the duty of each of the three phases, from `0.0` to `1.0`, with `0.5` as the neutral point. Setting the three duties from sine waves a third of a revolution apart, and advancing their angle over time, turns the motor:

```python
motor.duties(0.5 + DRIVE * math.sin(angle),
             0.5 + DRIVE * math.sin(angle - math.pi * 2 / 3),
             0.5 + DRIVE * math.sin(angle + math.pi * 2 / 3))
```

One revolution of this angle is an electrical revolution. The motor's shaft turns once for every pole pair the motor has, so a motor with 7 pole pairs needs 7 electrical revolutions per turn of its shaft.

Driven like this, without feedback of where the shaft is, a motor turns at a steady speed but may move in small steps at low speeds, and will lose its place if asked to speed up too quickly or go too fast. Smoother control needs the shaft's angle, such as from a magnetic angle sensor, which is left for the program to provide.

See the [brushless examples](/examples/modules/big_motor/README.md#brushless-motors-experimental) for a complete program.


### Choosing a Drive Level

`DRIVE`, how far each duty swings from `0.5`, sets how much current flows through the motor, and the right level depends on the motor's resistance. Start low and raise it until the motor turns reliably, watching the current drawn from the power supply.

As a guide, from a 12V supply a gimbal motor measuring 10 ohms between two of its wires turned reliably with a `DRIVE` of 0.2, drawing about 0.2A from the supply. A drone motor measuring 1 ohm turned with a `DRIVE` of 0.04, drawing about 0.15A. A lower resistance motor needs a lower `DRIVE` for the same current.


### Stopping

`disable()` drives all three phases low, which brakes the motor, much as shorting its wires together would. The duties are kept, and return on `enable()`.

To let the motor coast instead, call `disable()` on each Big Motor + Encoder Module, which leaves its output unpowered.


### Reusing Pins

When a `Brushless` or `BrushlessCluster` is deleted, it releases its pins. MicroPython only does this when its memory is next collected, which may be well after the program stops using it. If another motor object has taken the same pins by then, its outputs will stop.

Before creating a new motor object on the same pins, delete every reference to the old one and call `gc.collect()`:

```python
del motor
gc.collect()
```


## Reference

### Constants

`NORMAL_DIR` and `REVERSED_DIR` come from the `pimoroni` module. Reversing a motor's direction swaps its second and third phases, so the same program turns it the other way.

```python
NORMAL_DIR = 0
REVERSED_DIR = 1
```


### Brushless Functions

```python
# Initialisation
Brushless(pins: list[tuple[Pin, Pin]],
          direction: int=NORMAL_DIR,
          freq: float=25000)

# Pins
pins() -> tuple[int, int, int]
has_inverses() -> bool

# Power Control
enable() -> None
disable() -> None
is_enabled() -> bool

# Duties
duties(u: float, v: float, w: float) -> None
u_duty() -> float
v_duty() -> float
w_duty() -> float

# Settings
frequency() -> float
frequency(freq: float) -> None      # 10Hz to 400kHz
direction() -> int
direction(direction: int) -> None
```


### BrushlessCluster Functions

`motors` accepts a single motor index, or a list or tuple of them. Passing `load=False` holds back the change until `load()` is called, so several changes can be made at once.

```python
# Initialisation
BrushlessCluster(pio: int,
                 sm: int,
                 pins: list[tuple[tuple[Pin, Pin], tuple[Pin, Pin], tuple[Pin, Pin]]],
                 direction: int=NORMAL_DIR,
                 freq: float=25000,
                 auto_phase: bool=False)

# Motors and Pins
count() -> int
pins(motor: int) -> tuple[int, int, int]
has_inverses() -> bool

# Power Control
enable(motors: int | list | tuple, load: bool=True) -> None
enable_all(load: bool=True) -> None
disable(motors: int | list | tuple, load: bool=True) -> None
disable_all(load: bool=True) -> None
is_enabled(motor: int) -> bool

# Duties
duties(motors: int | list | tuple, u: float, v: float, w: float, load: bool=True) -> None
all_to_duties(u: float, v: float, w: float, load: bool=True) -> None
u_duty(motor: int) -> float
v_duty(motor: int) -> float
w_duty(motor: int) -> float

# Phase
phase(motor: int) -> float
phase(motors: int | list | tuple, phase: float, load: bool=True) -> None
all_to_phase(phase: float, load: bool=True) -> None

# Settings
frequency() -> float
frequency(freq: float) -> None      # 10Hz to 200kHz
direction(motor: int) -> int
direction(motor: int, direction: int) -> None
load() -> None
```
