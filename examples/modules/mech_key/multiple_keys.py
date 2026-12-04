import time
from pimoroni_yukon import Yukon
from pimoroni_yukon.modules import MechKeyModule

"""
Toggle the LEDs of a set of Mechanical Key + RGB Modules connected to Slots.
Each key lights its own LED in a different colour.

Press "Boot/User" to exit the program.
"""

# Constants
BRIGHTNESS = 0.5                            # The brightness of the LEDs, from 0.0 to 1.0
SLEEP = 0.02                                # The time to sleep between each update

# Variables
yukon = Yukon()                             # Create a new Yukon object
modules = []                                # A list to store MechKeyModule objects created later
slot_ids = []                               # The ID of the slot each module is attached to
lit = []                                    # Whether each key's LED is lit
last_states = []                            # The last state of each key

# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    # Find out which slots of Yukon have MechKeyModule attached
    for slot_id in yukon.find_slots_with(MechKeyModule):
        module = MechKeyModule()                    # Create a MechKeyModule object
        yukon.register_with_slot(module, slot_id)   # Register the MechKeyModule object with the slot
        modules.append(module)                      # Add the object to the module list
        slot_ids.append(slot_id)                    # Record the slot the module is in
        lit.append(False)
        last_states.append(False)

    print(f"Found {len(modules)} keys")

    yukon.verify_and_initialise()               # Verify that MechKeyModules are attached to Yukon, and initialise them

    # Loop until the BOOT/USER button is pressed
    while not yukon.is_boot_pressed():

        for i, module in enumerate(modules):
            state = module.is_pressed()             # Read the state of each key

            # Has the key been newly pressed?
            if state and not last_states[i]:
                lit[i] = not lit[i]                 # Toggle whether its LED is lit
                hue = i / len(modules)              # Space the colours evenly across the keys
                module.set_hsv(hue, 1.0, BRIGHTNESS if lit[i] else 0.0)
                print(f"Key in Slot{slot_ids[i]} = {'On' if lit[i] else 'Off'}")

            last_states[i] = state                  # Record the key state

        time.sleep(SLEEP)                           # Sleep for a number of seconds

finally:
    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
