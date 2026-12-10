# Micro SD Card Module - Library Reference <!-- omit in toc -->

<img src="https://shop.pimoroni.com/cdn/shop/files/micro-sd-card.jpg?width=1000" width="500">

This is the library reference for the [Micro SD Card Module for Yukon](https://shop.pimoroni.com/products/micro-sd-card-module-for-yukon).

- [Getting Started](#getting-started)
- [Initialising the Module](#initialising-the-module)
- [Using the Module](#using-the-module)
  - [Checking for a Card](#checking-for-a-card)
  - [Mounting the Card](#mounting-the-card)
  - [Using More Than One Module](#using-more-than-one-module)
- [Reference](#reference)
  - [Constants](#constants)
  - [Functions](#functions)


## Getting Started

To start using a Micro SD Card Module, you first need to import the class from `pimoroni_yukon.modules`.

```python
from pimoroni_yukon.modules import MicroSDModule
```

Then create an instance of `MicroSDModule`.

```python
module = MicroSDModule()
```


## Initialising the Module

As with all Yukon modules, `MicroSDModule` must be initialised before it can be used. This is achieved by first registering the module with the `Yukon` class, with the slot it is attached to.

```python
from pimoroni_yukon import SLOT1 as SLOT

# Import and set up Yukon and MicroSDModule instances

yukon.register_with_slot(module, SLOT)
```

Then `Yukon` can verify and initialise its modules.

```python
yukon.verify_and_initialise()
```

This checks each slot on the board to see if the modules expected by your program are physically attached to the board. Only if they match will the `MicroSDModule` be initialised, giving it access to the GPIO of the slot it is attached to.

The card is powered from Yukon's 3.3V supply, so the module can be used without enabling the main output.


## Using the Module

### Checking for a Card

Whether a card is in the module's socket can be checked by calling `.card_present()`.

```python
if not module.card_present():
    print("Please insert a card")
```


### Mounting the Card

The card can be mounted by calling `.mount()`, after which its files can be used like any others on Yukon, through `open()` and the `os` module. It is mounted at `/sd` unless another path is given, such as `.mount("/card")`.

```python
module.mount()

with open("/sd/hello.txt", "w") as file:
    file.write("Hello from Yukon!")
```

The card can be unmounted by calling `.umount()`. It is also unmounted when the module is reset, such as when `yukon.reset()` is called at the end of a program, so be sure to close any open files first.

Cards need to be formatted as FAT or FAT32.

Files on a card are read more slowly than those on Yukon itself, at over 600KB per second when read 4KB at a time. The WAV player reads 1KB at a time, at over 300KB per second, which is enough to play 44.1kHz stereo WAV files from a card.


### Using More Than One Module

The module talks to its card over one of RP2040's two SPI buses, chosen by the slot it is in. Slots 1, 2, 5 and 6 share the first bus, and Slots 3 and 4 share the second. Two Micro SD Card Modules on the same bus cannot be used together, and `verify_and_initialise()` will raise an error if they are registered that way, so a pair should be split across them, such as one in Slot 1 and one in Slot 3.


## Reference

### Constants

```python
NAME = "Micro SD Card"
CARD_DETECT_LEVEL = 1.65
```


### Functions

```python
# Address Checking
@classmethod
is_module(adc1_level: int, adc2_level: int, slow1: bool, slow2: bool, slow3: bool) -> bool

# Initialisation
MicroSDModule()
initialise(slot: SLOT, adc1_func: Callable, adc2_func: Callable) -> None
reset() -> None

# Card Access
card_present() -> bool
mount(path: str="/sd", baudrate: int=26400000) -> None
umount() -> None
```
