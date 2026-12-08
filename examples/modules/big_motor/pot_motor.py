from pimoroni_yukon import Yukon
from pimoroni_yukon import SLOT2 as POT_SLOT
from pimoroni_yukon import SLOT5 as MOTOR_SLOT
from pimoroni_yukon.modules import PotModule, BigMotorModule
from pimoroni_yukon.timing import ticks_ms, ticks_add

"""
Drive a motor from a Big Motor + Encoder Module connected to Slot5 by turning
a Potentiometer + RGB Module connected to Slot2.
The centre of the potentiometer's travel stops the motor, and either end drives it at full speed.
The potentiometer's LED shows white when stopped, turning red as the motor drives forward and blue as it drives backward.

The motor only starts once the potentiometer is turned to its centre, with its LED flashing white until then.

Press "Boot/User" to exit the program.
"""

# Constants
SPEED_EXTENT = 1.0                      # How far from zero to drive the motor at either end of the potentiometer
STOP_RANGE = 0.05                       # How far either side of its centre the potentiometer can turn with the motor stopped
FORWARD_HUE = 0.0                       # The LED hue when driving forward (red)
BACKWARD_HUE = 0.667                    # The LED hue when driving backward (blue)
BRIGHTNESS = 0.5                        # The brightness of the LED, from 0.0 to 1.0
FLASH_INTERVAL = 0.25                   # The time between each change of the LED while waiting
SAMPLES = 10                            # How many readings of the potentiometer to average
UPDATES = 50                            # How many times to update the motor per second

# Variables
yukon = Yukon()                         # Create a new Yukon object
pot = PotModule()                       # Create a PotModule object
module = BigMotorModule(init_encoder=False)     # Create a BigMotorModule object, without an encoder
flash_on = False                        # Whether the LED is lit during its current flash


# Function to check if the potentiometer is near its centre
def is_centred(position):
    return abs(position - 0.5) < STOP_RANGE


# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    yukon.register_with_slot(pot, POT_SLOT)         # Register the PotModule object with the slot
    yukon.register_with_slot(module, MOTOR_SLOT)    # Register the BigMotorModule object with the slot
    yukon.verify_and_initialise()                   # Verify that the two modules are attached to Yukon, and initialise them
    yukon.enable_main_output()                      # Turn on power to the module slots

    # Wait for the potentiometer to be centred, so the motor does not start at the speed it was left at
    print("Turn the potentiometer to its centre to start the motor")
    while not yukon.is_boot_pressed() and not is_centred(pot.read(SAMPLES)):
        flash_on = not flash_on
        pot.set_hsv(0.0, 0.0, BRIGHTNESS if flash_on else 0.0)  # Flash the LED white
        yukon.monitored_sleep(FLASH_INTERVAL)

    module.enable()                             # Enable the motor driver on the BigMotorModule

    current_time = ticks_ms()                   # Record the start time of the program loop

    # Loop until the BOOT/USER button is pressed
    while not yukon.is_boot_pressed():

        position = pot.read(SAMPLES)            # Read the position of the potentiometer
        speed = position * 2 - 1                # Convert the position to a speed either side of zero

        # Check if the potentiometer is near its centre
        if is_centred(position):
            speed = 0.0                         # Stop the motor

        module.motor.speed(speed * SPEED_EXTENT)    # Give the motor its new speed

        # Show the direction of the motor as the LED's colour, and its speed as how far the colour is from white
        hue = FORWARD_HUE if speed > 0 else BACKWARD_HUE
        pot.set_hsv(hue, abs(speed), BRIGHTNESS)

        print(f"Position = {position:.2f}, Speed = {speed:.2f}")

        # Advance the current time by a number of seconds
        current_time = ticks_add(current_time, int(1000 / UPDATES))

        # Monitor sensors until the current time is reached, recording the min, max, and average for each
        # This approach accounts for the updates taking a non-zero amount of time to complete
        yukon.monitor_until_ms(current_time)

finally:
    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
