import time
from pimoroni import RGBLED, ClusterLED
from pimoroni_yukon import Yukon
from pimoroni_yukon.modules import MechKeyModule
from pwm import PWMCluster

"""
Toggle the LEDs of up to 6 Mechanical Key + RGB Modules connected to Slots, using a PWMCluster.
Each key lights its own LED in a different colour.

Press "Boot/User" to exit the program.

The PWMCluster drives the LEDs of every key using PIO, so the keys can be in any Slots.
"""

# Constants
BRIGHTNESS = 0.5                # The brightness of the LEDs, from 0.0 to 1.0
SLEEP = 0.02                    # The time to sleep between each update
CLUSTER_PIO = 0                 # The PIO system to use (0 or 1) to drive the LED cluster
CLUSTER_SM = 0                  # The State Machines (SM) to use to drive the LED cluster

# Variables
yukon = Yukon()                 # Create a new Yukon object
modules = []                    # A list to store MechKeyModule objects created later
slot_ids = []                   # The ID of the slot each module is attached to
lit = []                        # Whether each key's LED is lit
last_states = []                # The last state of each key

# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    # Find out which slots of Yukon have MechKeyModule attached
    for slot_id in yukon.find_slots_with(MechKeyModule):
        module = MechKeyModule(init_rgb=False)          # Create a MechKeyModule object, but do not have it create an RGBLED object
        yukon.register_with_slot(module, slot_id)       # Register the MechKeyModule object with the slot
        modules.append(module)                          # Add the object to the module list
        slot_ids.append(slot_id)                        # Record the slot the module is in
        lit.append(False)
        last_states.append(False)

    print(f"Found {len(modules)} keys")

    yukon.verify_and_initialise()               # Verify that MechKeyModules are attached to Yukon, and initialise them

    # Create a PWMCluster object, with a list of LED pins to control, inverted as the LEDs light on a low output.
    # The pin list is created using nested list comprehension
    leds = PWMCluster(CLUSTER_PIO, CLUSTER_SM,
                      pins=[pin for module in modules for pin in module.led_pins], invert=True)

    # Create an RGBLED for each key from its three channels of the cluster.
    # Their changes wait for leds.load(), so every LED updates together
    rgb_leds = [RGBLED(*(ClusterLED(leds, i * 3 + c, load=False) for c in range(3))) for i in range(len(modules))]

    # Loop until the BOOT/USER button is pressed
    while not yukon.is_boot_pressed():
        changed = False

        for i, module in enumerate(modules):
            state = module.is_pressed()             # Read the state of each key

            # Has the key been newly pressed?
            if state and not last_states[i]:
                lit[i] = not lit[i]                 # Toggle whether its LED is lit
                hue = i / len(modules)              # Space the colours evenly across the keys
                rgb_leds[i].set_hsv(hue, 1.0, BRIGHTNESS if lit[i] else 0.0)
                changed = True
                print(f"Key in Slot{slot_ids[i]} = {'On' if lit[i] else 'Off'}")

            last_states[i] = state                  # Record the key state

        if changed:
            leds.load()                             # Show every LED change at once

        time.sleep(SLEEP)                           # Sleep for a number of seconds

finally:
    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
