# SPDX-FileCopyrightText: 2025 Christopher Parrott for Pimoroni Ltd
#
# SPDX-License-Identifier: MIT

import vfs
from machine import SPI
from .common import YukonModule
from pimoroni_yukon.modules import signatures


class MicroSDModule(YukonModule):
    NAME = "Micro SD Card"

    CARD_DETECT_LEVEL = 1.65

    SIGNATURE = signatures.MICRO_SD

    def __init__(self):
        super().__init__()

        try:
            from sdcard import SDCard
        except ImportError:
            raise RuntimeError("This build does not contain sd card support. Please flash your Yukon with a build that supports sd cards in order to use this module.")

        self.__sdcard_class = SDCard

    # The SPI bus a slot's fast pins reach, SPI0 for Slots 1, 2, 5 and 6, and SPI1 for Slots 3 and 4
    @staticmethod
    def __spi_id(slot):
        return (((slot.ID - 1) * 4) // 8) % 2

    def peripherals(self, slot):
        return super().peripherals(slot) | {("SPI", self.__spi_id(slot))}

    def initialise(self, slot, adc1_func, adc2_func):
        try:
            # Create the SPI object
            self.__spi = SPI(self.__spi_id(slot), sck=slot.FAST3, mosi=slot.FAST4, miso=slot.FAST1)

        except ValueError as e:
            raise type(e)("SPI peripheral already in use. Check that a module in another slot does not share the same SPI peripheral") from None

        self.__card_cs = slot.FAST2
        self.__sd = None
        self.__path = None

        # Pass the slot and adc functions up to the parent now that module specific initialisation has finished
        super().initialise(slot, adc1_func, adc2_func)

    def reset(self):
        self.umount()

    def mount(self, path="/sd", baudrate=26400000):
        if self.__sd is None:
            self.__sd = self.__sdcard_class(self.__spi, self.__card_cs, baudrate=baudrate)
            self.__path = path
            vfs.mount(self.__sd, self.__path)

    def umount(self):
        if self.__sd is not None:
            vfs.umount(self.__path)
            self.__sd = None
            self.__path = None

    def card_present(self):
        return self.__read_adc2() >= self.CARD_DETECT_LEVEL
