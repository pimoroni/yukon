import time
from pimoroni import RGBLED, ClusterLED
from pimoroni_yukon import Yukon
from pimoroni_yukon.modules import PotModule
from pwm import PWMCluster

"""
Set the brightness of the LEDs of up to 6 Potentiometer + RGB Modules connected to Slots by turning their potentiometers, using a PWMCluster.
Each module in a Slot shows its own colour.

Press "Boot/User" to exit the program.

The PWMCluster drives the LEDs of every module using PIO, so the modules can be in any Slots.
"""

# Constants
SAMPLES = 10                    # How many readings of each potentiometer to average
SLEEP = 0.05                    # The time to sleep between each update
CLUSTER_PIO = 0                 # The PIO system to use (0 or 1) to drive the LED cluster
CLUSTER_SM = 0                  # The State Machines (SM) to use to drive the LED cluster

# Variables
yukon = Yukon()                 # Create a new Yukon object
modules = []                    # A list to store PotModule objects created later
slot_ids = []                   # The ID of the slot each module is attached to

# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    # Find out which slots of Yukon have PotModule attached
    for slot_id in yukon.find_slots_with(PotModule):
        module = PotModule(init_rgb=False)              # Create a PotModule object, but do not have it create an RGBLED object
        yukon.register_with_slot(module, slot_id)       # Register the PotModule object with the slot
        modules.append(module)                          # Add the object to the module list
        slot_ids.append(slot_id)                        # Record the slot the module is in

    print(f"Found {len(modules)} potentiometers")

    yukon.verify_and_initialise()                   # Verify that PotModules are attached to Yukon, and initialise them

    # Create a PWMCluster object, with a list of LED pins to control, inverted as the LEDs light on a low output.
    # The pin list is created using nested list comprehension
    leds = PWMCluster(CLUSTER_PIO, CLUSTER_SM,
                      pins=[pin for module in modules for pin in module.led_pins], invert=True)

    # Create an RGBLED for each module from its three channels of the cluster.
    # Their changes wait for leds.load(), so every LED updates together
    rgb_leds = [RGBLED(*(ClusterLED(leds, i * 3 + c, load=False) for c in range(3))) for i in range(len(modules))]

    # Loop until the BOOT/USER button is pressed
    while not yukon.is_boot_pressed():

        for i, module in enumerate(modules):
            position = module.read(SAMPLES)             # Read the position of each potentiometer
            hue = i / len(modules)                      # Space the colours evenly across the modules
            rgb_leds[i].set_hsv(hue, 1.0, position)     # Use the position as the brightness of the LED
            print(f"Slot{slot_ids[i]} = {position:.2f}", end=", ")

        leds.load()                                     # Show every LED change at once

        print()
        time.sleep(SLEEP)                               # Sleep for a number of seconds

finally:
    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
