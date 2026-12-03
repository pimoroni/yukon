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

    def __init__(self, init_rgb=True):
        super().__init__()
        self.__init_rgb = init_rgb

    def peripherals(self, slot):
        return super().peripherals(slot) if self.__init_rgb else set()

    def initialise(self, slot, adc1_func, adc2_func):

        # Drive one end of the potentiometer low and the other high, so its wiper spans the ADC's range
        self.__pot_a = slot.SLOW1
        self.__pot_b = slot.SLOW2
        self.__pot_a.init(Pin.OUT, value=True)
        self.__pot_b.init(Pin.OUT, value=False)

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

    def read(self, samples=1):
        return self.__read_adc1(samples) / 3.3
