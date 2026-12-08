# SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
#
# SPDX-License-Identifier: MIT

from usb.device.hid import HIDInterface

"""
MediaInterface is a USB HID interface that sends media controls, such as play/pause
and volume up, to a computer. Each control is a HID consumer control usage, and up
to four can be held down at once.

It is built on the HIDInterface class of micropython-lib's usb-device-hid package.
"""


class MediaInterface(HIDInterface):
    # HID consumer control usages
    PLAY_PAUSE = 0xCD
    STOP = 0xB7
    NEXT_TRACK = 0xB5
    PREVIOUS_TRACK = 0xB6
    MUTE = 0xE2
    VOLUME_UP = 0xE9
    VOLUME_DOWN = 0xEA

    MAX_HELD = 4    # How many usages a report holds, which must match the report descriptor's count

    # A HID report descriptor for an array of four 16 bit consumer control usages
    REPORT_DESC = bytes((
        0x05, 0x0C,         # Usage Page (Consumer)
        0x09, 0x01,         # Usage (Consumer Control)
        0xA1, 0x01,         # Collection (Application)
        0x15, 0x00,         # Logical Minimum (0)
        0x26, 0xFF, 0x03,   # Logical Maximum (0x3FF)
        0x19, 0x00,         # Usage Minimum (0)
        0x2A, 0xFF, 0x03,   # Usage Maximum (0x3FF)
        0x75, 0x10,         # Report Size (16)
        0x95, 0x04,         # Report Count (4)
        0x81, 0x00,         # Input (Data, Array, Absolute)
        0xC0,               # End Collection
    ))

    def __init__(self, interface_str="Yukon Media"):
        super().__init__(self.REPORT_DESC, interface_str=interface_str)
        self.__held = ()

    def __send(self, usages):
        # Pack the usages into a new report each time, since a report still being sent must not change
        report = bytearray(self.MAX_HELD * 2)
        for i, usage in enumerate(usages[:self.MAX_HELD]):
            report[i * 2] = usage & 0xFF
            report[i * 2 + 1] = usage >> 8
        return self.send_report(report)

    def send_usages(self, held_usages):
        # Send the usages held down, returning True on success. Usages beyond the first four are not sent
        held = tuple(held_usages)
        if self.__send(held):
            self.__held = held
            return True
        return False

    def tap(self, usage):
        # Press and release a usage, keeping any held usages down so the computer does not see them released
        self.__send(self.__held + (usage,))
        self.__send(self.__held)
