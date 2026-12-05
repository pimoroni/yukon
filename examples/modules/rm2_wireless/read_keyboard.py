import time
from pimoroni_yukon import Yukon
from pimoroni_yukon import SLOT5 as SLOT
from pimoroni_yukon.modules import RM2WirelessModule
from bluetooth_controllers.connection import Connection, is_keyboard
from bluetooth_controllers.keyboard import Keyboard

"""
Type into Yukon from a Bluetooth keyboard paired straight to the board, using a RM2 Wireless Module
connected to Slot 5.

The first time, put the keyboard into pairing mode and Yukon finds it, pairs, and saves its link
key to a file on the board. From then on switching the keyboard on is enough. Hold "A" while the
program starts to pair a different keyboard.

LED A is lit while waiting for the keyboard, LED B while it is connected, and LED B blinks off on
each key press. Every press and release is printed by name, and each line typed is printed when
Enter is pressed.

Press "Boot/User" to exit the program.
"""

# Constants
KEY_FILE = "/keyboard_key.txt"              # The file holding the paired keyboard's link key
UPDATE_MS = 10                              # How often to read the keyboard
BLINK_MS = 100                              # How long LED B goes off for on a key press

# Variables
yukon = Yukon()                             # Create a new Yukon object
module = RM2WirelessModule()                # Create a RM2WirelessModule object
connection = Connection(is_keyboard, KEY_FILE)  # Create a Connection that keeps a keyboard connected
keyboard = Keyboard()                       # The keyboard's keys, decoded from its reports
blink_until = time.ticks_ms()               # When LED B comes back on after a press
line = ""                                   # The characters typed since the last Enter


def key_changed(name, pressed):
    """Blink LED B off on a key press, and print every press and release."""
    global blink_until
    if pressed:
        blink_until = time.ticks_add(time.ticks_ms(), BLINK_MS)
    print(name, "down" if pressed else "up")


keyboard.on_key(key_changed)

# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    yukon.register_with_slot(module, SLOT)  # Register the RM2WirelessModule object with the slot
    yukon.verify_and_initialise()           # Verify that a RM2WirelessModule is attached to Yukon, and initialise it

    connection.start(pair=yukon.is_pressed('A'))    # Switch Bluetooth on, pairing a new keyboard if A is held

    # Loop until the BOOT/USER button is pressed
    while not yukon.is_boot_pressed():
        if connection.update():
            yukon.set_led('A', False)
            keyboard.update()               # Decode every report the keyboard has sent since the last loop
            for character in keyboard.typed():
                if character == "\n":
                    print("Typed:", line)
                    line = ""
                else:
                    line += character
            yukon.set_led('B', time.ticks_diff(time.ticks_ms(), blink_until) >= 0)
        else:
            yukon.set_led('A', True)
            yukon.set_led('B', False)
            keyboard.reset()

        time.sleep_ms(UPDATE_MS)

finally:
    connection.stop()

    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
