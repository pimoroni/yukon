import time
from pimoroni_yukon import Yukon
from pimoroni_yukon import SLOT1 as SLOT
from pimoroni_yukon.modules import PotModule

"""
Show a colour that matches the angle of a Potentiometer + RGB Module connected to Slot1,
from red at one end of its travel to blue at the other.

Press "Boot/User" to exit the program.
"""

# Constants
HUE_SCALE = 0.667                       # The hue that the maximum potentiometer angle will produce
BRIGHTNESS = 0.5                        # The brightness of the LED, from 0.0 to 1.0
SAMPLES = 10                            # How many readings of the potentiometer to average
SLEEP = 0.05                            # The time to sleep between each update

# Variables
yukon = Yukon()                         # Create a new Yukon object
module = PotModule()                    # Create a PotModule object

# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    yukon.register_with_slot(module, SLOT)  # Register the PotModule object with the slot
    yukon.verify_and_initialise()           # Verify that a PotModule is attached to Yukon, and initialise it

    # Loop until the BOOT/USER button is pressed
    while not yukon.is_boot_pressed():
        position = module.read(SAMPLES)             # Read the position of the potentiometer
        hue = position * HUE_SCALE                  # Scale the position to a hue, so the two ends differ
        module.set_hsv(hue, 1.0, BRIGHTNESS)        # Set the LED to a colour matching the position

        print(f"Position = {position}")
        time.sleep(SLEEP)                           # Sleep for a number of seconds

finally:
    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
