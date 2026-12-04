# SPDX-FileCopyrightText: 2023 Christopher Parrott for Pimoroni Ltd
#
# SPDX-License-Identifier: MIT

from .common import YukonModule
from pimoroni_yukon.modules import signatures
from machine import Pin, UART, mem32, disable_irq, enable_irq
from micropython import const

SIO_GPIO_OUT = const(0xd0000010)
SIO_GPIO_OUT_XOR = const(0xd000001c)

UART_BASES = (0x40034000, 0x40038000)   # RP2040's UART0 and UART1
UART_DR = const(0x00)                   # Data register, which writes into the TX FIFO
UART_FR = const(0x18)                   # Flag register
UART_FR_TXFE = const(0x80)              # The TX FIFO is empty
UART_FR_TXFF = const(0x20)              # The TX FIFO is full
UART_FR_BUSY = const(0x08)              # The UART is still sending, until the last stop bit has gone


class Duplexer:
    def __init__(self, tx_to_data, rx_to_data, active_low=False, uart_id=None):
        self.__tx_to_data_en = tx_to_data
        self.__data_to_rx_en = rx_to_data
        self.__active_low = active_low

        # The registers of the UART the data line belongs to, for send_then_receive(), or None if not known
        self.__uart_base = None if uart_id is None else UART_BASES[uart_id]

        # The SIO output bits of the two enable pins, and their levels when receiving, for send_then_receive()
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

    def send_then_receive(self, uart, packet):
        # Send packet, then switch to receiving the moment its last stop bit has gone. The packet goes straight
        # into the UART's FIFO with interrupts off, and the switch follows the UART's own busy flag, so neither
        # an interrupt nor a garbage collection can delay it past the start of a reply
        if self.__uart_base is None:
            raise ValueError("send_then_receive() needs a Duplexer created with the uart_id of its UART")

        self.send_on_data()

        # Clear out the receive buffer of anything not in reply to this request
        while uart.any():
            uart.read()

        # Let anything uart is still sending finish, so the FIFO holds only this packet
        while not uart.txdone():
            pass

        out = mem32
        data = self.__uart_base + UART_DR
        flags = self.__uart_base + UART_FR
        flip = (out[SIO_GPIO_OUT] ^ self.__receive_levels) & self.__enable_mask

        state = disable_irq()
        for byte in packet:
            # Wait for room in the FIFO, which a packet longer than the FIFO needs
            while out[flags] & UART_FR_TXFF:
                pass
            out[data] = byte
        while (out[flags] & (UART_FR_TXFE | UART_FR_BUSY)) != UART_FR_TXFE:
            pass
        out[SIO_GPIO_OUT_XOR] = flip    # Release the data line and connect it to RX in a single write
        enable_irq(state)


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

        self.duplexer = Duplexer(tx_to_data=slot.FAST3, rx_to_data=slot.FAST4, active_low=True, uart_id=self.__uart_id(slot))

        # Pass the slot and adc functions up to the parent now that module specific initialisation has finished
        super().initialise(slot, adc1_func, adc2_func)

    def reset(self):
        # Let a request still being sent finish, or releasing the data line would cut it short
        while not self.uart.txdone():
            pass

        while self.uart.any():
            self.uart.read()

        self.duplexer.reset()
