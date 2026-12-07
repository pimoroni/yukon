# SPDX-FileCopyrightText: 2023 Christopher Parrott for Pimoroni Ltd
#
# SPDX-License-Identifier: MIT

from collections import OrderedDict
from pimoroni_yukon.conversion import analog_to_temp
import pimoroni_yukon.logging as logging

from pimoroni_yukon.modules.signatures import ADC_LOW, ADC_HIGH, ADC_FLOAT  # noqa: F401
from pimoroni_yukon.modules.signatures import IO_LOW, IO_HIGH  # noqa: F401
from pimoroni_yukon.modules.signatures import matches


class YukonModule:
    NAME = "Unknown"
    SIGNATURE = None        # The reading that identifies this module, from signatures.py
    PWM_FAST_PINS = ()      # The fast pins, numbered 1 to 4, that the module drives with hardware PWM

    # | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
    # |-------|-------|-------|-------|-------|----------------------|-----------------------------|
    # | FLOAT | HIGH  | 1     | 1     | 1     | Empty                |                             |
    @classmethod
    def is_module(cls, adc1_level, adc2_level, slow1, slow2, slow3):
        if cls.SIGNATURE is not None:
            return matches(cls.SIGNATURE, adc1_level, adc2_level, slow1, slow2, slow3)

        # This base carries no signature, so it reports only whether the slot is occupied. That is
        # what lets an unrecognised module be reported instead of passing as empty
        return adc1_level is not ADC_FLOAT or adc2_level is not ADC_HIGH or slow1 is not IO_HIGH or slow2 is not IO_HIGH or slow3 is not IO_HIGH

    def __init__(self):
        self.slot = None
        self.__adc1_func = None
        self.__adc2_func = None

        self.clear_readings()

        self.__monitor_action_callback = None

    def initialise(self, slot, adc1_func, adc2_func):
        # Record the slot we are in, and the ADC functions to call
        self.slot = slot
        self.__adc1_func = adc1_func
        self.__adc2_func = adc2_func

        # Put any objects created during initialisation into a known state
        self.reset()

    def peripherals(self, slot):
        claims = set()
        for fast in self.PWM_FAST_PINS:
            gpio = (slot.ID - 1) * 4 + fast - 1     # Each slot's fast pins run on from the last slot's
            claims.add(("PWM slice", (gpio >> 1) & 7))
        return claims

    def is_initialised(self):
        return self.slot is not None

    def deregister(self):
        self.slot = None
        self.__adc1_func = None
        self.__adc2_func = None

    def reset(self):
        # Override this to reset the module back into a default state post-initialisation
        pass

    def __read_adc1(self, samples=1):
        return self.__adc1_func(self.slot, samples)

    def __read_adc2(self, samples=1):
        return self.__adc2_func(self.slot, samples)

    def __read_adc2_as_temp(self, samples=1):
        return analog_to_temp(self.__adc2_func(self.slot, samples))

    def assign_monitor_action(self, callback_function):
        if callback_function is not None and not callable(callback_function):
            raise TypeError("callback is not callable or None")

        self.__monitor_action_callback = callback_function

    def monitor(self):
        # Override this to perform any module specific monitoring
        pass

    def get_readings(self):
        # Override this to return any readings obtained during monitoring
        return OrderedDict()

    def get_formatted_readings(self, allowed=None, excluded=None):
        return logging.format_dict(f"[Slot{self.slot.ID}]", self.get_readings(), allowed, excluded)

    def print_readings(self, allowed=None, excluded=None):
        print(self.get_formatted_readings(allowed, excluded))

    def process_readings(self):
        # Override this to calculate averages, or do other post-processing on readings after monitor
        pass

    def clear_readings(self):
        # Override this to clear any readings that may accumulate, such as min, max, or average
        pass

    def __message_header(self):
        return f"[Slot{self.slot.ID} '{self.NAME}'] "
