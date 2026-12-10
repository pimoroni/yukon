# Potentiometer + RGB Module - Library Reference <!-- omit in toc -->

<img src="https://shop.pimoroni.com/cdn/shop/files/potentiometer-rgb.jpg?width=1000" width="500">

This is the library reference for the [Potentiometer + RGB Module for Yukon](https://shop.pimoroni.com/products/potentiometer-rgb-module-for-yukon).

- [Getting Started](#getting-started)
- [Initialising the Module](#initialising-the-module)
- [Using the Module](#using-the-module)
  - [Reading the Potentiometer](#reading-the-potentiometer)
  - [Setting the LED](#setting-the-led)
  - [Using Without the LED](#using-without-the-led)
- [Reference](#reference)
  - [Constants](#constants)
  - [Functions](#functions)


## Getting Started

To start using a Potentiometer + RGB Module, you first need to import the class from `pimoroni_yukon.modules`.

```python
from pimoroni_yukon.modules import PotModule
```

Then create an instance of `PotModule`.

```python
module = PotModule()
```


## Initialising the Module

As with all Yukon modules, `PotModule` must be initialised before it can be used. This is achieved by first registering the module with the `Yukon` class, with the slot it is attached to.

```python
from pimoroni_yukon import SLOT1 as SLOT

# Import and set up Yukon and PotModule instances

yukon.register_with_slot(module, SLOT)
```

Then `Yukon` can verify and initialise its modules.

```python
yukon.verify_and_initialise()
```

This checks each slot on the board to see if the modules expected by your program are physically attached to the board. Only if they match will the `PotModule` be initialised, giving it access to the GPIO of the slot it is attached to.

The potentiometer and its LED are powered from Yukon's 3.3V supply, so the module can be used without enabling the main output.


## Using the Module

### Reading the Potentiometer

The position of the potentiometer can be read by calling `.read()`, which returns a value from `0.0` at one end of its travel to `1.0` at the other. To smooth out noise, the number of readings to average can be given, such as `.read(samples=10)`.

Here is an example that prints the position of the potentiometer.

```python
while True:
    print(f"Position = {module.read()}")
    time.sleep(0.1)
```


### Setting the LED

The module has an RGB LED. Its colour can be set by calling `.set_rgb(r, g, b)`, with each component from `0` to `255`, or by calling `.set_hsv(h, s, v)`, with each component from `0.0` to `1.0`.

```python
module.set_rgb(255, 0, 0)       # Red
module.set_hsv(0.33, 1.0, 0.5)  # Green, at half brightness
```

The LED is turned off when the module is reset, such as when `yukon.reset()` is called at the end of a program.

:information_source: **The LED is driven by hardware PWM. Slots 1 and 5 share the same PWM hardware, as do Slots 2 and 6, so Yukon will not set up this module in one of those slots if a module using PWM is registered in the other. To use more than four of these modules, see [Using Without the LED](#using-without-the-led).**


### Using Without the LED

To use the module in any slot, such as six of them at once, instruct it to *not* create its LED, by providing it with the `init_rgb=False` parameter.

```python
module = PotModule(init_rgb=False)
```

The potentiometer is read as normal, but `.set_rgb()` and `.set_hsv()` become unusable, and instead a `.led_pins` tuple of the LED's red, green and blue pins is made available. The LED stays off unless those pins are driven by your own program, and is turned off again when the module is reset, such as when `yukon.reset()` is called at the end of a program.

To light the LEDs of these modules, drive them together from one PIO state machine with a `PWMCluster`, giving each module an `RGBLED` made of `ClusterLED` channels. The LEDs light on a low output, so the cluster is created with `invert=True`. Each `ClusterLED` created with `load=False` waits for the cluster's `.load()`, so every LED changes at once.

```python
from pimoroni import RGBLED, ClusterLED
from pwm import PWMCluster

# After yukon.verify_and_initialise()
leds = PWMCluster(0, 0, pins=[pin for module in modules for pin in module.led_pins], invert=True)
rgb_leds = [RGBLED(*(ClusterLED(leds, i * 3 + c, load=False) for c in range(3))) for i in range(len(modules))]

rgb_leds[0].set_hsv(0.33, 1.0, 0.5)  # Green, at half brightness
leds.load()                          # Show the change
```

For a complete program, refer to the [all_pots.py](/examples/modules/potentiometer/all_pots.py) example.


## Reference

### Constants

```python
NAME = "Potentiometer + RGB"
```


### Functions

```python
# Address Checking
@classmethod
is_module(adc1_level: int, adc2_level: int, slow1: bool, slow2: bool, slow3: bool) -> bool

# Initialisation
PotModule(init_rgb: bool=True)
initialise(slot: SLOT, adc1_func: Callable, adc2_func: Callable) -> None
reset() -> None

# Access
read(samples: int=1) -> float
set_rgb(r: int, g: int, b: int) -> None
set_hsv(h: float, s: float, v: float) -> None
```
