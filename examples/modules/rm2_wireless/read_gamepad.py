import time
from pimoroni_yukon import Yukon
from pimoroni_yukon import SLOT5 as SLOT
from pimoroni_yukon.modules import RM2WirelessModule
from bluetooth_controllers.connection import Connection, is_gamepad
from bluetooth_controllers.gamepad_mappings import create_8bitdo_lite_xinput

"""
Read a Bluetooth game pad paired straight to Yukon, using a RM2 Wireless Module connected to Slot 5.

The first time, put the pad into pairing mode and Yukon finds it, pairs, and saves its link key to
a file on the board. From then on switching the pad on is enough. Hold "A" while the program starts
to pair a different pad.

LED A is lit while waiting for the pad, LED B while it is connected, and LED B blinks off on each
button press or axis movement. Every change of a button or axis is printed.

Press "Boot/User" to exit the program.
"""

# Constants
PAD_MAPPING = create_8bitdo_lite_xinput     # The mapping function for the pad in use, see gamepad_mappings.py
KEY_FILE = "/gamepad_key.txt"               # The file holding the paired pad's link key
UPDATE_MS = 10                              # How often to read the pad
BLINK_MS = 100                              # How long LED B goes off for on a press or movement

# Variables
yukon = Yukon()                             # Create a new Yukon object
module = RM2WirelessModule()                # Create a RM2WirelessModule object
connection = Connection(is_gamepad, KEY_FILE)   # Create a Connection that keeps a game pad connected
pad = PAD_MAPPING()                         # The pad's controls, decoded from its reports
blink_until = time.ticks_ms()               # When LED B comes back on after a press


def print_state():
    """Print every held button and every axis away from rest on one line."""
    held = [button.name for button in pad.buttons if button.pressed]
    moved = ["%s %+.2f" % (axis.name, axis.value) for axis in pad.axes if axis.value != 0.0]
    print("Buttons:", ", ".join(held) if held else "-", "|", " ".join(moved) if moved else "-")


def blink_and_print():
    """Blink LED B off and print the pad's state, on a press or movement."""
    global blink_until
    blink_until = time.ticks_add(time.ticks_ms(), BLINK_MS)
    print_state()


for button in pad.buttons:
    pad.on_button(button.name, pressed=blink_and_print, released=print_state)
for axis in pad.axes:
    pad.on_axis(axis.name, lambda value: blink_and_print() if value != 0.0 else print_state())

# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    yukon.register_with_slot(module, SLOT)  # Register the RM2WirelessModule object with the slot
    yukon.verify_and_initialise()           # Verify that a RM2WirelessModule is attached to Yukon, and initialise it

    connection.start(pair=yukon.is_pressed('A'))    # Switch Bluetooth on, pairing a new pad if A is held

    # Loop until the BOOT/USER button is pressed
    while not yukon.is_boot_pressed():
        if connection.update():
            yukon.set_led('A', False)
            pad.update()                    # Decode every report the pad has sent since the last loop
            yukon.set_led('B', time.ticks_diff(time.ticks_ms(), blink_until) >= 0)
        else:
            yukon.set_led('A', True)
            yukon.set_led('B', False)
            pad.reset()

        time.sleep_ms(UPDATE_MS)

finally:
    connection.stop()

    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
