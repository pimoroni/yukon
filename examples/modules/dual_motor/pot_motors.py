from pimoroni_yukon import Yukon
from pimoroni_yukon import SLOT3 as POT1_SLOT
from pimoroni_yukon import SLOT2 as POT2_SLOT
from pimoroni_yukon import SLOT5 as MOTOR_SLOT
from pimoroni_yukon.modules import PotModule, DualMotorModule
from pimoroni_yukon.timing import ticks_ms, ticks_add

"""
Drive 2 motors from a Dual Motor Module connected to Slot5 by turning
two Potentiometer + RGB Modules, connected to Slot3 for the first motor and Slot2 for the second.
The centre of each potentiometer's travel stops its motor, and either end drives it at full speed.
Each potentiometer's LED shows white when its motor is stopped, turning red as it drives forward and blue as it drives backward.

Each motor only starts once its potentiometer is turned to its centre, with that potentiometer's LED flashing white until then.

Press "Boot/User" to exit the program.
"""

# Constants
SPEED_EXTENT = 1.0              # How far from zero to drive the motors at either end of the potentiometers
STOP_RANGE = 0.05               # How far either side of its centre each potentiometer can turn with its motor stopped
CURRENT_LIMIT = 0.5             # The maximum current (in amps) the motors will be driven with
FORWARD_HUE = 0.0               # The LED hue when driving forward (red)
BACKWARD_HUE = 0.667            # The LED hue when driving backward (blue)
BRIGHTNESS = 0.5                # The brightness of the LEDs, from 0.0 to 1.0
FLASH_INTERVAL = 0.25           # The time between each change of an LED while waiting for its potentiometer to be centred
SAMPLES = 10                    # How many readings of each potentiometer to average
UPDATES = 50                    # How many times to update the motors per second

# Variables
yukon = Yukon()                 # Create a new Yukon object
pots = [PotModule(), PotModule()]   # Create a PotModule object for each motor
module = DualMotorModule()      # Create a DualMotorModule object
started = [False, False]        # Whether each motor has started, after its potentiometer was centred
update = 0                      # How many updates have happened, used to time the LED flashes


# Function to check if a potentiometer is near its centre
def is_centred(position):
    return abs(position - 0.5) < STOP_RANGE


# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    yukon.register_with_slot(pots[0], POT1_SLOT)    # Register the first PotModule object with its slot
    yukon.register_with_slot(pots[1], POT2_SLOT)    # Register the second PotModule object with its slot
    yukon.register_with_slot(module, MOTOR_SLOT)    # Register the DualMotorModule object with the slot
    yukon.verify_and_initialise()                   # Verify that the modules are attached to Yukon, and initialise them
    yukon.enable_main_output()                      # Turn on power to the module slots

    module.set_current_limit(CURRENT_LIMIT)     # Change the current limit (in amps) of the motor driver
    module.enable()                             # Enable the motor driver on the DualMotorModule

    print("Turn each potentiometer to its centre to start its motor")

    current_time = ticks_ms()                   # Record the start time of the program loop

    # Loop until the BOOT/USER button is pressed
    while not yukon.is_boot_pressed():

        # Light the waiting LEDs for the first half of each flash
        flash_on = (update // int(FLASH_INTERVAL * UPDATES)) % 2 == 0

        for i, pot in enumerate(pots):
            position = pot.read(SAMPLES)        # Read the position of the potentiometer

            # Check if the motor is waiting for its potentiometer to be centred
            if not started[i]:
                if is_centred(position):
                    started[i] = True           # Start the motor, which begins stopped
                else:
                    pot.set_hsv(0.0, 0.0, BRIGHTNESS if flash_on else 0.0)  # Flash the LED white
                    print(f"Motor{i + 1} = waiting", end=", ")
                    continue

            speed = position * 2 - 1            # Convert the position to a speed either side of zero

            # Check if the potentiometer is near its centre
            if is_centred(position):
                speed = 0.0                     # Stop the motor

            module.motors[i].speed(speed * SPEED_EXTENT)    # Give the potentiometer's motor its new speed

            # Show the direction of the motor as the LED's colour, and its speed as how far the colour is from white
            hue = FORWARD_HUE if speed > 0 else BACKWARD_HUE
            pot.set_hsv(hue, abs(speed), BRIGHTNESS)

            print(f"Motor{i + 1} = {speed:.2f}", end=", ")

        print()
        update += 1

        # Advance the current time by a number of seconds
        current_time = ticks_add(current_time, int(1000 / UPDATES))

        # Monitor sensors until the current time is reached, recording the min, max, and average for each
        # This approach accounts for the updates taking a non-zero amount of time to complete
        yukon.monitor_until_ms(current_time)

finally:
    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
