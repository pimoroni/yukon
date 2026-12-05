import time
from pimoroni_yukon import Yukon
from pimoroni_yukon.modules import PotModule

"""
Set the brightness of each Potentiometer + RGB Module's LED by turning its potentiometer.
Each module in a Slot shows its own colour.

Press "Boot/User" to exit the program.
"""

# Constants
SAMPLES = 10                                # How many readings of each potentiometer to average
SLEEP = 0.05                                # The time to sleep between each update

# Variables
yukon = Yukon()                             # Create a new Yukon object
modules = []                                # A list to store PotModule objects created later
slot_ids = []                               # The ID of the slot each module is attached to

# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    # Find out which slots of Yukon have PotModule attached
    for slot_id in yukon.find_slots_with(PotModule):
        module = PotModule()                        # Create a PotModule object
        yukon.register_with_slot(module, slot_id)   # Register the PotModule object with the slot
        modules.append(module)                      # Add the object to the module list
        slot_ids.append(slot_id)                    # Record the slot the module is in

    print(f"Found {len(modules)} potentiometers")

    yukon.verify_and_initialise()                   # Verify that PotModules are attached to Yukon, and initialise them

    # Loop until the BOOT/USER button is pressed
    while not yukon.is_boot_pressed():

        for i, module in enumerate(modules):
            position = module.read(SAMPLES)         # Read the position of each potentiometer
            hue = i / len(modules)                  # Space the colours evenly across the modules
            module.set_hsv(hue, 1.0, position)      # Use the position as the brightness of the LED
            print(f"Slot{slot_ids[i]} = {position:.2f}", end=", ")

        print()
        time.sleep(SLEEP)                           # Sleep for a number of seconds

finally:
    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
