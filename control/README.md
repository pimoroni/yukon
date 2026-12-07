# Yukon Control Examples <!-- omit in toc -->

These are Python examples for driving Yukon from a Raspberry Pi or computer, with Yukon running the [Yukon Control firmware](/docs/yukon_control.md). Unlike the MicroPython examples in [/examples](/examples), these run on the Pi or computer, not on Yukon.

**:warning: The Yukon Control firmware is experimental. Its commands and replies may change in a later release.**

- [Getting Started](#getting-started)
- [Examples](#examples)
  - [Detect Modules](#detect-modules)
  - [Stream Readings](#stream-readings)
  - [Single Motor](#single-motor)
  - [Two Motors](#two-motors)
- [The Helper](#the-helper)


## Getting Started

Install the Yukon Control firmware on Yukon, as described in the [Yukon Control protocol reference](/docs/yukon_control.md#installing-the-firmware), and connect Yukon to your Pi or computer over USB.

The examples need Python 3 and [pyserial](https://pypi.org/project/pyserial/):

```bash
python3 -m pip install pyserial
```

Then run an example from this folder, such as:

```bash
python3 detect_modules.py
```

Each example finds Yukon over USB by itself. To use the UART on Yukon's expansion header instead, wired as the [protocol reference](/docs/yukon_control.md#connecting-over-uart) describes, change the example's `PORT` constant to the UART's port, which is `"/dev/serial0"` on a Raspberry Pi.


## Examples

### Detect Modules
[detect_modules.py](detect_modules.py)

Find a Yukon running the Yukon Control firmware, then print its firmware version, the module in each of its slots, and its input voltage and temperature.


### Stream Readings
[stream_readings.py](stream_readings.py)

Stream Yukon's input voltage, current, temperature and buttons, and print each sample as it arrives. No modules are needed.


### Single Motor
[single_motor.py](single_motor.py)

Drive a single motor from a Big Motor + Encoder Module connected to Slot1. A wave pattern will be played on the attached motor, and its position printed out.


### Two Motors
[two_motors.py](two_motors.py)

Drive the two motors of a Dual Motor Module connected to Slot1. Both speeds are sent on one line, so the motors change speed together, as a robot's wheels should.


## The Helper

[yukon_control.py](yukon_control.py) holds the small `YukonControl` class the examples share. It finds Yukon's protocol port, sends commands and returns their replies, raises a `YukonControlError` when Yukon replies with an error, and keeps any events and stream samples that arrive in its `events` and `samples` lists. Copy it beside your own program to use it there.
