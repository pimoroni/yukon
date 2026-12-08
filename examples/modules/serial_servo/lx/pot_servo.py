from pimoroni import RGBLED, ClusterLED, REVERSED_DIR  # , NORMAL_DIR
from pimoroni_yukon import Yukon
from pimoroni_yukon import SLOT5 as SERVO_SLOT
from pimoroni_yukon.modules import PotModule, SerialServoModule
from pimoroni_yukon.devices.lx_servo import LXServo
from pimoroni_yukon.timing import ticks_ms, ticks_add
from pwm import PWMCluster

"""
Move up to five serial servos by turning Potentiometer + RGB Modules connected to Slot6, Slot1, Slot2, Slot3 and Slot4,
one for each servo in that order. This uses a Serial Bus Servo module connected to Slot5.
Each potentiometer's LED shows a colour that matches its servo's angle.

Each servo stays where it is until its potentiometer is turned to the servo's current angle,
with the potentiometer's LED flashing the colour of that angle until then.

Press "Boot/User" to exit the program.

The PWMCluster drives the LEDs of every potentiometer using PIO, since Slot6 shares its PWM hardware with Slot2.
"""

# Constants
POT_SLOTS = (6, 1, 2, 3, 4)     # The slots to find potentiometers in, in the order of the servos they move
SERVO_IDS = (1, 2, 3, 4, 5)     # The IDs of the servos to control, one for each potentiometer found
DIRECTION = REVERSED_DIR        # The direction to turn the servos in. NORMAL_DIR (0), REVERSED_DIR (1). Reversed turns LX servos the same way as their potentiometers
VOLTAGE_LIMIT = 8.4             # The voltage to not exceed, to protect the servos
ANGLE_EXTENT = 90               # How far from zero (in degrees) the servos will move at either end of their potentiometers
ANGLE_STEP = 1.0                # The smallest change in angle (in degrees) to send to a servo
PICKUP_RANGE = 5.0              # How close (in degrees) a potentiometer must come to its servo's angle to start moving it
HUE_SCALE = 0.667               # The hue that the maximum potentiometer angle will produce
BRIGHTNESS = 0.5                # The brightness of the potentiometers' LEDs, from 0.0 to 1.0
SAMPLES = 10                    # How many readings of each potentiometer to average
POWER_ON_DELAY = 1.0            # The time to sleep after turning on the power, for serial servos to power on
FLASH_INTERVAL = 0.25           # The time between each change of an LED while waiting for its potentiometer to reach its servo
SLEEP = 0.05                   # The time to sleep between each update
CLUSTER_PIO = 0                 # The PIO system to use (0 or 1) to drive the LED cluster
CLUSTER_SM = 0                  # The State Machines (SM) to use to drive the LED cluster

# Variables
yukon = Yukon(voltage_limit=VOLTAGE_LIMIT)  # Create a new Yukon object, with a lower voltage limit set
module = SerialServoModule()                # Create a SerialServoModule object
pots = []                       # A list to store PotModule objects created later
slot_ids = []                   # The ID of the slot each potentiometer is attached to
servos = []                     # A list to store LXServo objects created later
angles = []                     # The angle last sent to each servo, or None before the first
started = []                    # Whether each servo has started following its potentiometer
update = 0                      # How many updates have happened, used to time the LED flashes


# Function to get the position of a potentiometer, flipped if the servos turn in the reversed direction
def read_position(pot):
    position = pot.read(SAMPLES)
    return 1.0 - position if DIRECTION == REVERSED_DIR else position


# Function to convert a position from 0.0 to 1.0 into an angle either side of zero
def angle_from_position(position):
    return (position * 2 - 1) * ANGLE_EXTENT


# Function to convert an angle either side of zero into a position from 0.0 to 1.0
def position_from_angle(angle):
    return (angle / ANGLE_EXTENT + 1) / 2


# Function to limit an angle to those the potentiometers cover
def limit_angle(angle):
    return min(max(angle, -ANGLE_EXTENT), ANGLE_EXTENT)


# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    # Find out which slots of Yukon have PotModule attached
    found_slot_ids = yukon.find_slots_with(PotModule)

    # Take the found slots in the order of POT_SLOTS, so each potentiometer moves the servo its slot is listed for
    for slot_id in POT_SLOTS:
        if slot_id in found_slot_ids:
            pot = PotModule(init_rgb=False)             # Create a PotModule object, but do not have it create an RGBLED object
            yukon.register_with_slot(pot, slot_id)      # Register the PotModule object with the slot
            pots.append(pot)                            # Add the object to the potentiometer list
            slot_ids.append(slot_id)                    # Record the slot the potentiometer is in

    print(f"Found {len(pots)} potentiometers")

    yukon.register_with_slot(module, SERVO_SLOT)    # Register the SerialServoModule object with the slot
    yukon.verify_and_initialise()                   # Verify that the modules are attached to Yukon, and initialise them

    # Create a PWMCluster object, with a list of LED pins to control, inverted as the LEDs light on a low output.
    # The pin list is created using nested list comprehension
    leds = PWMCluster(CLUSTER_PIO, CLUSTER_SM,
                      pins=[pin for pot in pots for pin in pot.led_pins], invert=True)

    # Create an RGBLED for each potentiometer from its three channels of the cluster.
    # Their changes wait for leds.load(), so every LED updates together
    rgb_leds = [RGBLED(*(ClusterLED(leds, i * 3 + c, load=False) for c in range(3))) for i in range(len(pots))]

    yukon.enable_main_output()              # Turn on power to the module slots

    yukon.monitored_sleep(POWER_ON_DELAY)   # Wait for serial servos to power up

    # Create an LXServo object for each potentiometer to interact with its servo,
    # giving it access to the module's UART and Duplexer
    for i in range(len(pots)):
        servos.append(LXServo(SERVO_IDS[i], module.uart, module.duplexer))
        angles.append(None)
        started.append(False)

    print("Turn each potentiometer to its servo's angle, shown by its flashing LED, to start moving that servo")

    current_time = ticks_ms()               # Record the start time of the program loop

    # Loop until the BOOT/USER button is pressed
    while not yukon.is_boot_pressed():

        # Light the waiting LEDs for the first half of each flash
        flash_on = (update // int(FLASH_INTERVAL / SLEEP)) % 2 == 0

        for i, pot in enumerate(pots):
            position = read_position(pot)               # Read the position of the potentiometer
            angle = angle_from_position(position)       # Convert the position to an angle either side of zero

            # Check if the servo is waiting for its potentiometer to reach the servo's angle
            if not started[i]:
                servo_angle = servos[i].read_angle()    # Read the servo's angle, which is None if it did not reply

                # Check if the servo replied with an angle near the potentiometer's
                if servo_angle is not None and abs(angle - limit_angle(servo_angle)) < PICKUP_RANGE:
                    started[i] = True                   # Start following the potentiometer
                else:
                    # Flash the LED in the colour of the servo's angle, to show where to turn the potentiometer to
                    if servo_angle is not None:
                        hue = position_from_angle(limit_angle(servo_angle)) * HUE_SCALE
                        rgb_leds[i].set_hsv(hue, 1.0, BRIGHTNESS if flash_on else 0.0)

                    print(f"Slot{slot_ids[i]} = waiting", end=", ")
                    continue

            # Has the angle changed? If so, move the servo to it over the time until the next update
            if angles[i] is None or abs(angle - angles[i]) >= ANGLE_STEP:
                servos[i].move_to(angle, SLEEP)
                angles[i] = angle

            rgb_leds[i].set_hsv(position * HUE_SCALE, 1.0, BRIGHTNESS)  # Set the LED to a colour matching the position
            print(f"Slot{slot_ids[i]} = {angles[i]:.1f}", end=", ")

        leds.load()                         # Show every LED change at once

        print()
        update += 1

        # Advance the current time by a number of seconds
        current_time = ticks_add(current_time, int(SLEEP * 1000))

        # Monitor sensors until the current time is reached, recording the min, max, and average for each
        # This approach accounts for the updates taking a non-zero amount of time to complete
        yukon.monitor_until_ms(current_time)

finally:
    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
