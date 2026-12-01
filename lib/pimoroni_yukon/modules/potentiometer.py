# SPDX-FileCopyrightText: 2023 Christopher Parrott for Pimoroni Ltd
#
# SPDX-License-Identifier: MIT

from .common import YukonModule
from pimoroni_yukon.modules import signatures
from machine import Pin
from pimoroni import RGBLED


class PotModule(YukonModule):
    NAME = "Potentiometer + RGB"

    SIGNATURE = signatures.POTENTIOMETER
    PWM_FAST_PINS = (1, 2, 3)

    def __init__(self):
        super().__init__()

    def initialise(self, slot, adc1_func, adc2_func):

        # Drive one end of the potentiometer low and the other high, so its wiper spans the ADC's range
        self.__pot_a = slot.SLOW1
        self.__pot_b = slot.SLOW2
        self.__pot_a.init(Pin.OUT, value=True)
        self.__pot_b.init(Pin.OUT, value=False)

        # Create the RGB LED object
        self.__led = RGBLED(slot.FAST1, slot.FAST2, slot.FAST3, invert=True)

        # Pass the slot and adc functions up to the parent now that module specific initialisation has finished
        super().initialise(slot, adc1_func, adc2_func)

    def reset(self):
        self.__led.set_rgb(0, 0, 0)

    def set_rgb(self, r, g, b):
        self.__led.set_rgb(r, g, b)

    def set_hsv(self, h, s, v):
        self.__led.set_hsv(h, s, v)

    def read(self, samples=1):
        return self.__read_adc1(samples) / 3.3
