from pimoroni_yukon import Yukon
from pimoroni_yukon import SLOT5 as SERVO_SLOT
from pimoroni_yukon.modules import PotModule

# Choose one of these two lines to uncomment, depending on the module used
from pimoroni_yukon.modules import QuadServoRegModule as QuadServoModule
# from pimoroni_yukon.modules import QuadServoDirectModule as QuadServoModule

from pimoroni_yukon.timing import ticks_ms, ticks_add
from pimoroni import REVERSED_DIR  # , NORMAL_DIR
from servo import ServoCluster

"""
Move up to four servos on a Quad Servo Module connected to Slot5 by turning
Potentiometer + RGB Modules connected to Slot4, Slot3, Slot1 and Slot6, one for each servo in that order.
Each potentiometer's LED shows a colour that matches its servo's angle.

Press "Boot/User" to exit the program.

The ServoCluster controls the servos using PIO, since Slot5 shares its PWM hardware with Slot1.
"""

# Constants
POT_SLOTS = (4, 3, 1, 6)        # The slots to find potentiometers in, in the order of the servos they move
DIRECTION = REVERSED_DIR        # The direction to turn the servos in. NORMAL_DIR (0), REVERSED_DIR (1). Reversed turns most servos the same way as their potentiometers
HUE_SCALE = 0.667               # The hue that the maximum potentiometer angle will produce
BRIGHTNESS = 0.5                # The brightness of the potentiometers' LEDs, from 0.0 to 1.0
SAMPLES = 10                    # How many readings of each potentiometer to average
UPDATES = 50                    # How many times to update the servos per second
START_DELAY = 0.5               # The time to sleep between activating each servo
CLUSTER_PIO = 0                 # The PIO system to use (0 or 1) to drive the servo cluster
CLUSTER_SM = 0                  # The State Machines (SM) to use to drive the servo cluster

# Variables
yukon = Yukon()                 # Create a new Yukon object
module = QuadServoModule(init_servos=False)     # Create a QuadServoModule object, but do not have it create Servo objects
pots = []                       # A list to store PotModule objects created later
slot_ids = []                   # The ID of the slot each potentiometer is attached to


# Function to get the position of a potentiometer, flipped if the servos turn in the reversed direction
def read_position(pot):
    position = pot.read(SAMPLES)
    return 1.0 - position if DIRECTION == REVERSED_DIR else position


# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    # Find out which slots of Yukon have PotModule attached
    found_slot_ids = yukon.find_slots_with(PotModule)

    # Take the found slots in the order of POT_SLOTS, so each potentiometer moves the servo its slot is listed for
    for slot_id in POT_SLOTS:
        if slot_id in found_slot_ids:
            pot = PotModule()                           # Create a PotModule object
            yukon.register_with_slot(pot, slot_id)      # Register the PotModule object with the slot
            pots.append(pot)                            # Add the object to the potentiometer list
            slot_ids.append(slot_id)                    # Record the slot the potentiometer is in

    print(f"Found {len(pots)} potentiometers")

    yukon.register_with_slot(module, SERVO_SLOT)    # Register the QuadServoModule object with the slot
    yukon.verify_and_initialise()                   # Verify that the modules are attached to Yukon, and initialise them

    # Create a ServoCluster object, with the module's servo pins to control
    servos = ServoCluster(CLUSTER_PIO, CLUSTER_SM, pins=module.servo_pins)

    yukon.enable_main_output()                  # Turn on power to the module slots

    if hasattr(module, 'enable'):
        module.enable()                         # If module is a QuadServoRegModule, enable its onboard regulator

    # Move each servo to the position of its potentiometer
    for i, pot in enumerate(pots):
        servos.to_percent(i, read_position(pot), 0.0, 1.0)
        yukon.monitored_sleep(START_DELAY)      # 'Sleep' for a short time for each servo to reach their position
                                                # This avoids them all drawing peak current at once

    current_time = ticks_ms()                   # Record the start time of the program loop

    # Loop until the BOOT/USER button is pressed
    while not yukon.is_boot_pressed():

        for i, pot in enumerate(pots):
            position = read_position(pot)               # Read the position of the potentiometer
            servos.to_percent(i, position, 0.0, 1.0)    # Move its servo to the same percent of the servo's range
            pot.set_hsv(position * HUE_SCALE, 1.0, BRIGHTNESS)  # Set the LED to a colour matching the position
            print(f"Slot{slot_ids[i]} = {servos.value(i):.1f}", end=", ")

        print()

        # Advance the current time by a number of seconds
        current_time = ticks_add(current_time, int(1000 / UPDATES))

        # Monitor sensors until the current time is reached, recording the min, max, and average for each
        # This approach accounts for the updates taking a non-zero amount of time to complete
        yukon.monitor_until_ms(current_time)

finally:
    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
