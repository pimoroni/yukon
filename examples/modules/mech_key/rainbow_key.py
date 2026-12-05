import time
from pimoroni_yukon import Yukon
from pimoroni_yukon import SLOT1 as SLOT
from pimoroni_yukon.modules import MechKeyModule

"""
Show a cycling rainbow on the LED of a Mechanical Key + RGB Module connected to Slot1.
The LED turns white while the key is held.

Press "Boot/User" to exit the program.
"""

# Constants
SPEED = 0.005                           # How much to advance the hue by each update
BRIGHTNESS = 0.5                        # The brightness of the LED, from 0.0 to 1.0
SLEEP = 0.02                            # The time to sleep between each update

# Variables
yukon = Yukon()                         # Create a new Yukon object
module = MechKeyModule()                # Create a MechKeyModule object
hue = 0.0                               # The hue to show on the LED
last_state = False                      # The last state of the key

# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    yukon.register_with_slot(module, SLOT)  # Register the MechKeyModule object with the slot
    yukon.verify_and_initialise()           # Verify that a MechKeyModule is attached to Yukon, and initialise it

    # Loop until the BOOT/USER button is pressed
    while not yukon.is_boot_pressed():
        state = module.is_pressed()         # Read the state of the key

        # Has the key been newly pressed or released?
        if state != last_state:
            print("Pressed" if state else "Released")
            last_state = state

        if state:
            module.set_hsv(0.0, 0.0, BRIGHTNESS)    # Show white while the key is held
        else:
            module.set_hsv(hue, 1.0, BRIGHTNESS)    # Otherwise show the current hue
            hue = (hue + SPEED) % 1.0               # Advance the hue, wrapping back to red

        time.sleep(SLEEP)                           # Sleep for a number of seconds

finally:
    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
