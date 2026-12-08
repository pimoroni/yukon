# LED Strip Module - Micropython Examples <!-- omit in toc -->

<img src="https://shop.pimoroni.com/cdn/shop/files/yukon-19.jpg?width=1000" width="500">

These are the micropython examples for the [LED Strip Module for Yukon](https://shop.pimoroni.com/products/led-strip-module-for-yukon).

- [Examples](#examples)
  - [Single Strip](#single-strip)
  - [Multiple Strips](#multiple-strips)
  - [Pot Strip](#pot-strip)


## Examples

### Single Strip
[single_strip.py](single_strip.py)

Drive a Neopixel or Dotstar LED strip with a LED Strip Module connected to Slot1.
A cycling rainbow pattern will be played on the attached strip(s).


### Multiple Strips
[multiple_strips.py](multiple_strips.py)

Drive multiple Neopixel or Dotstar LED strips with a set of LED Strip Modules connected to slots.
A cycling rainbow pattern will be played on the attached strips.


### Pot Strip
[pot_strip.py](pot_strip.py)

Set the colour of a Neopixel or Dotstar LED strip by turning three Potentiometer + RGB Modules,
connected to Slot1, Slot2 and Slot3. The strip uses a LED Strip Module connected to Slot5.
The potentiometers set either the red, green and blue of the colour, or its hue, saturation and value,
with Yukon's "A" button switching between the two. Each potentiometer's LED shows its part of the colour.
