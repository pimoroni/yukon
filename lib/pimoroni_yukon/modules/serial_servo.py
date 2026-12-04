# SPDX-FileCopyrightText: 2023 Christopher Parrott for Pimoroni Ltd
#
# SPDX-License-Identifier: MIT

from .common import YukonModule
from pimoroni_yukon.modules import signatures
from machine import Pin, UART, mem32
from micropython import const

SIO_GPIO_OUT = const(0xd0000010)
SIO_GPIO_OUT_XOR = const(0xd000001c)


class Duplexer:
    def __init__(self, tx_to_data, rx_to_data, active_low=False):
        self.__tx_to_data_en = tx_to_data
        self.__data_to_rx_en = rx_to_data
        self.__active_low = active_low

        # The SIO output bits of the two enable pins, and their levels when receiving, for receive_after_send()
        tx_bit = 1 << self.__gpio(tx_to_data)
        rx_bit = 1 << self.__gpio(rx_to_data)
        self.__enable_mask = tx_bit | rx_bit
        self.__receive_levels = tx_bit if active_low else rx_bit

    # Find the GPIO number of a pin. MicroPython keeps one object per GPIO, which Pin(n) returns unchanged
    @staticmethod
    def __gpio(pin):
        for gpio in range(30):
            if Pin(gpio) is pin:
                return gpio
        raise ValueError("duplexer enable pins must be GPIO pins")

    def reset(self):
        self.__tx_to_data_en.init(Pin.OUT, value=self.__active_low)  # Active low
        self.__data_to_rx_en.init(Pin.OUT, value=self.__active_low)  # Active low

    def send_on_data(self):
        self.__data_to_rx_en.value(self.__active_low)
        self.__tx_to_data_en.value(not self.__active_low)

    def receive_on_data(self):
        self.__tx_to_data_en.value(self.__active_low)
        self.__data_to_rx_en.value(not self.__active_low)

    def receive_after_send(self, uart):
        # Switch to receiving the moment uart has sent its last stop bit. An LX-16A can start its reply
        # about 40 us after a request ends, sooner than receive_on_data() after a txdone() loop.
        out = mem32

        # Calculate which enable bits must change while the request is still being sent
        flip = (out[SIO_GPIO_OUT] ^ self.__receive_levels) & self.__enable_mask

        # Wait without allocating, so a garbage collection cannot delay the switch past the reply's start
        while not uart.txdone():
            pass
        out[SIO_GPIO_OUT_XOR] = flip    # Release the data line and connect it to RX in a single write


class SerialServoModule(YukonModule):
    NAME = "Serial Bus Servo"
    DEFAULT_BAUDRATE = 115200

    SIGNATURE = signatures.SERIAL_SERVO

    def __init__(self, baudrate=DEFAULT_BAUDRATE):
        super().__init__()

        self.__baudrate = baudrate

    def initialise(self, slot, adc1_func, adc2_func):
        try:
            # Create the serial object
            uart_id = ((slot.ID * 4) // 8) % 2
            self.uart = UART(uart_id, tx=slot.FAST1, rx=slot.FAST2, baudrate=self.__baudrate)
        except ValueError as e:
            raise type(e)("UART perhiperal already in use. Check that a module in another slot does not share the same UART perhiperal") from None

        self.duplexer = Duplexer(tx_to_data=slot.FAST3, rx_to_data=slot.FAST4, active_low=True)

        # Pass the slot and adc functions up to the parent now that module specific initialisation has finished
        super().initialise(slot, adc1_func, adc2_func)

    def reset(self):
        # Let a request still being sent finish, or releasing the data line would cut it short
        while not self.uart.txdone():
            pass

        while self.uart.any():
            self.uart.read()

        self.duplexer.reset()
