# RM2 Wireless Module - Library Reference <!-- omit in toc -->

<img src="https://shop.pimoroni.com/cdn/shop/files/wireless-1.jpg?width=1000" width="500">

This is the library reference for the [RM2 Wireless Module for Yukon](https://shop.pimoroni.com/products/rm2-wireless-module-for-yukon).

- [Getting Started](#getting-started)
- [Initialising the Module](#initialising-the-module)
- [Changing the System Clock](#changing-the-system-clock)
- [Bluetooth Controllers](#bluetooth-controllers)
- [Reference](#reference)
  - [Constants](#constants)
  - [Functions](#functions)


**:information-source: Wireless is a baked-in feature of MicroPython, and Slot 5 is where a wireless build expects to find the module, so the normal import and initialisation steps for Yukon modules are not strictly required to get your project online from that slot. Initialising the module is what points the wireless chip at whichever slot it is actually in, so any other slot does need the steps below.**

## Getting Started

To start using a RM2 Wireless Module, you first need to import the class from `pimoroni_yukon.modules`.

```python
from pimoroni_yukon.modules import RM2WirelessModule
```

Then create an instance of `RM2WirelessModule`. This will also confirm that you have a wireless capable build flashed to your Yukon.

```python
module = RM2WirelessModule()
```


## Initialising the Module

As with all Yukon modules, `RM2WirelessModule` must be initialised before it can be used. This is achieved by first registering the module with the `Yukon` class, with the slot it is attached to.

```python
from pimoroni_yukon import SLOT5 as SLOT    # The RM2 Wireless Module works in any slot

# Import and set up Yukon and RM2WirelessModule instances

yukon.register_with_slot(module, SLOT)
```

Then `Yukon` can verify and initialise its modules.

```python
yukon.verify_and_initialise()
```

This checks each slot on the board to see if the modules expected by your program are physically attached to the board. Only if they match will the `RM2WirelessModule` be initialised.

The RM2 Wireless Module is now ready to use. It can be interacted with using Micropython's `network` libraries, see Raspberry Pi's [Pico W tutorial](https://projects.raspberrypi.org/en/projects/get-started-pico-w/2).

From here you can optionally provide power to all your other modules by calling.
```python
yukon.enable_main_output()
```


## Changing the System Clock

The CYW43 wireless chip is communicated with over an SPI bus clocked from the system clock. When this module initialises the chip, it selects a divider that keeps that bus within the rate the chip accepts. This is a one-time action, so raising the clock afterwards leaves the bus running faster than that rate, and wireless stops working until the chip is next initialised. If your program calls `machine.freq()`, do so **before** `verify_and_initialise()`.

```python
import machine

machine.freq(240_000_000)   # First, so the module picks its divider from this clock

# Import and set up Yukon and RM2WirelessModule instances

yukon.verify_and_initialise()
```


## Bluetooth Controllers

Bluetooth game pads and keyboards can be paired straight to Yukon through this module, to drive a robot with no phone or computer in between. This is covered in its own [Bluetooth Controllers](../bluetooth_controllers.md) reference.


## Reference

### Constants

```python
NAME = "RM2 Wireless"
```


### Functions

```python
# Address Checking
@staticmethod
is_module(adc1_level: int, adc2_level: int, slow1: bool, slow2: bool, slow3: bool) -> bool

# Initialisation
RM2WirelessModule()
initialise(slot: SLOT, adc1_func: Callable, adc2_func: Callable) -> None
```
