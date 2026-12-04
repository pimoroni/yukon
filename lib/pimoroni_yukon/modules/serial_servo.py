# SPDX-FileCopyrightText: 2023 Christopher Parrott for Pimoroni Ltd
#
# SPDX-License-Identifier: MIT

from .common import YukonModule
from pimoroni_yukon.modules import signatures
from machine import Pin, UART


class Duplexer:
    def __init__(self, tx_to_data, rx_to_data, active_low=False):
        self.__tx_to_data_en = tx_to_data
        self.__data_to_rx_en = rx_to_data
        self.__active_low = active_low

    def reset(self):
        self.__tx_to_data_en.init(Pin.OUT, value=self.__active_low)  # Active low
        self.__data_to_rx_en.init(Pin.OUT, value=self.__active_low)  # Active low

    def send_on_data(self):
        self.__data_to_rx_en.value(self.__active_low)
        self.__tx_to_data_en.value(not self.__active_low)

    def receive_on_data(self):
        self.__tx_to_data_en.value(self.__active_low)
        self.__data_to_rx_en.value(not self.__active_low)


class SerialServoModule(YukonModule):
    NAME = "Serial Bus Servo"
    DEFAULT_BAUDRATE = 115200

    SIGNATURE = signatures.SERIAL_SERVO

    def __init__(self, baudrate=DEFAULT_BAUDRATE):
        super().__init__()

        self.__baudrate = baudrate

    # The UART a slot's fast pins reach, UART0 for Slots 1, 4 and 5, and UART1 for Slots 2, 3 and 6
    @staticmethod
    def __uart_id(slot):
        return ((slot.ID * 4) // 8) % 2

    def peripherals(self, slot):
        return super().peripherals(slot) | {("UART", self.__uart_id(slot))}

    def initialise(self, slot, adc1_func, adc2_func):
        try:
            # Create the serial object
            self.uart = UART(self.__uart_id(slot), tx=slot.FAST1, rx=slot.FAST2, baudrate=self.__baudrate)
        except ValueError as e:
            raise type(e)("UART peripheral already in use. Check that a module in another slot does not share the same UART peripheral") from None

        self.duplexer = Duplexer(tx_to_data=slot.FAST3, rx_to_data=slot.FAST4, active_low=True)

        # Pass the slot and adc functions up to the parent now that module specific initialisation has finished
        super().initialise(slot, adc1_func, adc2_func)

    def reset(self):
        while self.uart.any():
            self.uart.read()

        self.duplexer.reset()
