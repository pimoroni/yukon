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

    def __init__(self, init_rgb=True):
        super().__init__()
        self.__init_rgb = init_rgb

    def peripherals(self, slot):
        return super().peripherals(slot) if self.__init_rgb else set()

    def initialise(self, slot, adc1_func, adc2_func):

        # Create the key pin object
        self.__key = slot.FAST4
        self.__key.init(Pin.IN, Pin.PULL_UP)

        # Store the LED pins
        pins = (slot.FAST1, slot.FAST2, slot.FAST3)

        if self.__init_rgb:
            # Create the RGB LED object
            self.__led = RGBLED(*pins, invert=True)
        else:
            self.led_pins = pins

        # Pass the slot and adc functions up to the parent now that module specific initialisation has finished
        super().initialise(slot, adc1_func, adc2_func)

    def reset(self):
        if self.__init_rgb:
            self.__led.set_rgb(0, 0, 0)
        else:
            # Drive the LED pins high, their off level, since a program driving them itself,
            # such as from a PWMCluster, would otherwise leave the LED showing its last colour
            for pin in self.led_pins:
                pin.init(Pin.OUT, value=True)

    def set_rgb(self, r, g, b):
        if not self.__init_rgb:
            raise RuntimeError("set_rgb is only usable if init_rgb was True during initialisation")
        self.__led.set_rgb(r, g, b)

    def set_hsv(self, h, s, v):
        if not self.__init_rgb:
            raise RuntimeError("set_hsv is only usable if init_rgb was True during initialisation")
        self.__led.set_hsv(h, s, v)

    def is_pressed(self):
        return self.__key.value() != 1
