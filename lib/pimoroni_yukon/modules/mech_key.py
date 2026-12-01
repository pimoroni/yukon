# SPDX-FileCopyrightText: 2025 Christopher Parrott for Pimoroni Ltd
#
# SPDX-License-Identifier: MIT

from .common import YukonModule
from pimoroni_yukon.modules import signatures
from machine import Pin
from pimoroni import RGBLED


class MechKeyModule(YukonModule):
    NAME = "Mechanical Key + RGB"

    SIGNATURE = signatures.MECH_KEY
    PWM_FAST_PINS = (1, 2, 3)

    def __init__(self):
        super().__init__()

    def initialise(self, slot, adc1_func, adc2_func):

        # Create the key pin object
        self.__key = slot.FAST4
        self.__key.init(Pin.IN, Pin.PULL_UP)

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

    def is_pressed(self):
        return self.__key.value() != 1
