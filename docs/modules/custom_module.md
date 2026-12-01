# Pimoroni Yukon - Custom Module <!-- omit in toc -->

This is instructions for defining a custom module for the [Pimoroni Yukon](https://pimoroni.com/yukon), a high-power modular robotics and engineering platform, powered by the Raspberry Pi RP2040.

- [Creating the Class](#creating-the-class)
  - [Adding the Module to the Library](#adding-the-module-to-the-library)
  - [Updating an Existing Custom Module](#updating-an-existing-custom-module)
- [Expanding the Class](#expanding-the-class)
- [Adding Monitoring](#adding-monitoring)
  - [Analog](#analog)
  - [Digital](#digital)


## Creating the Class

To have a custom module work with the Yukon library's verification and initialisation procedure, a new class should be created. For the purpose of this explanation it will be called `CustomModule`.

This class should do the following:

* Inherit from `YukonModule` e.g. `class CustomModule(YukonModule):`
* Have a constant within it called `NAME` with a user friendly name to describe the module, e.g. `Custom`
* Have a constant within it called `SIGNATURE`, naming the unique address the module reports as.
* Implement `def __init__(self):` and immediately call `super().__init__()` on the line below.

The signature lists the values the module's address accepts for ADC1, ADC2, SLOW1, SLOW2 and SLOW3, in that order, using the constants in `pimoroni_yukon.modules.signatures`. A reading matches when all five are accepted, and a field listing every value is one the module does not care about.

Below is an example of a minimal viable module class, that will be recognised by Yukon but not perform any function. It can be saved in a file of your own, such as `custom.py` in Yukon's `lib` folder:

```python
from pimoroni_yukon.modules.common import YukonModule
from pimoroni_yukon.modules.signatures import ADC_LOW, ADC_FLOAT, ADC_HIGH, IO_LOW, IO_HIGH

class CustomModule(YukonModule):
    NAME = "Custom"

    # | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
    # |-------|-------|-------|-------|-------|----------------------|-----------------------------|
    # | ?     | ?     | ?     | ?     | ?     | Custom               |                             |
    SIGNATURE = ((?,), (?,), (?,), (?,), (?,))

    def __init__(self):
        super().__init__()
```

The signature is intentionally missing ADC and IO states (as noted by `?`). To understand more about module addresses, refer to the [Module Detection](../module_detection.md) page.

Finally, before your program registers the module, tell Yukon about it with `add_known_module()`:

```python
from pimoroni_yukon.modules import add_known_module
from custom import CustomModule

add_known_module(CustomModule)
```

If your module shares an address with one Yukon already knows, `add_known_module()` raises an error. To have your module detected at that address instead, use `add_known_module(CustomModule, first=True)`. The module stays known until Yukon is reset, so call `add_known_module()` each time your program starts.

### Adding the Module to the Library

A module can instead be made part of the library itself, as Yukon's own modules are, though updating the library will then overwrite it. Save the class in `pimoroni_yukon/modules/`, move its signature into `pimoroni_yukon/modules/signatures.py` beside the others, and give the `KNOWN_MODULES` list in `pimoroni_yukon/modules/__init__.py` a row naming the class, the file it lives in and its signature. Order matters, because the first signature to match wins:

```python
("CustomModule", "custom", signatures.CUSTOM),
```

A signature accepts every combination of the values it lists. Where that would claim addresses the module does not have, give it a row per address instead, all naming the same class.

### Updating an Existing Custom Module

Detection now reads signatures rather than calling each class's `is_module()`, so a class that supplies only an `is_module()` of its own is never matched. Give it a `SIGNATURE` with the same address and add it with `add_known_module()`, or add it to the library as described above. The `is_module()` can then be deleted, being inherited from `YukonModule` and answered from `SIGNATURE`.


## Expanding the Class

To make the new `CustomModule` class control hardware, it should implement the `.initialise()` and `.reset()` functions, along with any other functions to interact with the hardware. Note that `super().initialise(slot, adc1_func, adc2_func)` must be called as the last line of `.initialise()`.

For example, here our custom module is set up with a push button and a mono LED:
```python
def initialise(self, slot, adc1_func, adc2_func):

    # Create the button pin object
    self.__button = slot.FAST1
    self.__button.init(Pin.IN, Pin.PULL_UP)

    # Create the LED pin object
    self.__led = slot.FAST2
    self.__led.init(Pin.OUT)

    # Pass the slot and adc functions up to the parent now that module specific initialisation has finished
    super().initialise(slot, adc1_func, adc2_func)

def reset(self):
    self.__led.value(False)

def is_pressed(self):
    return self.__button.value() != 1

def led_on(self):
    self.__led.value(True)

def led_off(self):
    self.__led.value(False)
```

If the module drives any of its fast pins with hardware PWM, such as through `machine.PWM`, `Servo` or `Motor`, list them by number in a `PWM_FAST_PINS` constant. Yukon then checks that no module registered in another slot needs the same PWM hardware. For an LED dimmed with PWM on FAST2, that would be:

```python
PWM_FAST_PINS = (2,)
```

A module using another shared peripheral, such as a UART or SPI bus, can report it by extending `.peripherals()`, returning a set of `(name, number)` pairs that includes those of `super().peripherals(slot)`.

## Adding Monitoring

If the custom module has any sensors onboard that should be monitored along with Yukon's internal sensors, `.monitor()`, `.get_readings()`, `process_readings()` and `.clear_readings()` should be implemented.

### Analog

Here's an example of the `CustomModule` class monitoring an analog sensor connected to ADC1:
```python
def read_sensor(self, samples=1):
    return self.__read_adc1(samples)

def monitor(self):
    value = self.read_sensor()

    # Run some user action based on the latest readings
    if self.__monitor_action_callback is not None:
        self.__monitor_action_callback(value)

    self.__max_value = max(value, self.__max_value)
    self.__min_value = min(value, self.__min_value)
    self.__avg_value += value
    self.__count_avg += 1

def get_readings(self):
    return OrderedDict({
        "max": self.__max_value,
        "min": self.__min_value,
        "avg": self.__avg_value
    })

def process_readings(self):
    if self.__count_avg > 0:
        self.__avg_value /= self.__count_avg
        self.__count_avg = 0    # Clear the count to prevent process readings acting more than once

def clear_readings(self):
    self.__max_value = float('-inf')
    self.__min_value = float('inf')
    self.__avg_value = 0
    self.__count_avg = 0
```

### Digital

Here's an example of the `CustomModule` class monitoring the button:
```python
def monitor(self):
    pressed = self.is_pressed()

    # Run some user action based on the latest readings
    if self.__monitor_action_callback is not None:
        self.__monitor_action_callback(pressed)

    self.__was_pressed = self.__was_pressed or pressed

def get_readings(self):
    return OrderedDict({
        "Pressed": self.__was_pressed
    })

def clear_readings(self):
    self.__was_pressed = False
```
