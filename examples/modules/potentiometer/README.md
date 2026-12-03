# Potentiometer + RGB Module - Micropython Examples <!-- omit in toc -->

These are the micropython examples for the [Potentiometer + RGB Module for Yukon](https://pimoroni.com/yukon).

- [Examples](#examples)
  - [Rainbow Pot](#rainbow-pot)
  - [Multiple Pots](#multiple-pots)
  - [All Pots](#all-pots)


## Examples

### Rainbow Pot
[rainbow_pot.py](rainbow_pot.py)

Show a colour that matches the angle of a Potentiometer + RGB Module connected to Slot1,
from red at one end of its travel to blue at the other.


### Multiple Pots
[multiple_pots.py](multiple_pots.py)

Set the brightness of each Potentiometer + RGB Module's LED by turning its potentiometer.
Each module in a Slot shows its own colour.


### All Pots
[all_pots.py](all_pots.py)

Set the brightness of the LEDs of up to 6 Potentiometer + RGB Modules connected to Slots by turning their potentiometers, using a PWMCluster.
Each module in a Slot shows its own colour.
