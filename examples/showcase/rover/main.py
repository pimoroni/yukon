import time
from machine import Pin
from pimoroni_yukon import Yukon
from pimoroni_yukon import SLOT6 as LEFT_SLOT
from pimoroni_yukon import SLOT1 as RIGHT_SLOT
from pimoroni_yukon import SLOT5 as LED_SLOT
from pimoroni_yukon import SLOT4 as WIRELESS_SLOT
from pimoroni_yukon import SLOT3 as BUZZER_SLOT
from pimoroni_yukon.modules import BigMotorModule, LEDStripModule, RM2WirelessModule
from pimoroni_yukon import ticks_ms, ticks_add
from pimoroni_yukon.logging import LOG_WARN
from bluetooth_controllers.connection import Connection, is_gamepad
from bluetooth_controllers.gamepad_mappings import create_8bitdo_sn30_pro_plus_xinput
from controls import triggers, sticks, mix, usable

"""
A showcase of Yukon as a differential drive rover.
It uses two Big Motor modules, one to control the left side motors,
and the other to control the right side motors.

There is a LED Strip module controlling left and right strips that represent
each side's speed as a colour from green -> blue -> red. Additionally, there is
a proto module wired up to a buzzer to alert the user to the battery voltage getting
too low, and a RM2 Wireless Module for reaching the game pad.

The program is driven by a Bluetooth game pad paired straight to the board. The first time,
put the pad into pairing mode and Yukon finds it, pairs, and saves the link key to a file on
the board. From then on switching the pad on is enough. Hold "A" while the program starts to
pair a different pad. LED A is lit whenever the rover is waiting for the pad, and the motors
coast to a stop while it is.

The pad's Plus button swaps between driving on the sticks and driving on the triggers.

Press "Boot/User" to exit the program, only if the buzzer is not sounding.
If the buzzer sounds, disconnect power as soon as possible!
"""

# Constants
UPDATES = 50                            # How many times to update motors and LEDs per second
TIMESTEP = 1 / UPDATES
TIMESTEP_MS = int(TIMESTEP * 1000)
MOTOR_SPEED = 0.4                       # The top speed to drive each motor at

PAD_MAPPING = create_8bitdo_sn30_pro_plus_xinput    # The mapping function for the pad in use, see gamepad_mappings.py
CONTROL_SCHEMES = (triggers, sticks)    # The ways to drive, the first one to start with, see controls.py
SCHEME_BUTTON = "Plus"                  # The pad button that swaps to the next way of driving
KEY_FILE = "/gamepad_key.txt"           # The file holding the paired pad's link key
SUPERVISION_MS = 2000                   # How long a silent pad may hold the link before it counts as gone

STRIP_TYPE = LEDStripModule.NEOPIXEL    # The type of LED strip being driven
STRIP_PIO = 0                           # The PIO system to use (0 or 1) to drive the strip
STRIP_SM = 0                            # The State Machines (SM) to use to drive the strip
LEDS_PER_STRIP = 120                    # How many LEDs are on the strip
SPEED_HUE_RANGE = 1.5                   # The speed range that will result in the full green -> blue -> red hue range

LOW_VOLTAGE_LEVEL = 10.0                # The voltage below which the program will terminate and start the buzzer
BUZZER_PERIOD = 0.5                     # The time between each buzz of the low voltage alarm
BUZZER_DUTY = 0.5                       # The percentage of the time that the buzz will be on for

# Variables
yukon = Yukon(logging_level=LOG_WARN)               # Create a Yukon object with the logging level set to warnings to reduce print outputs
left_driver = BigMotorModule(init_encoder=False)    # Create the left side BigMotorDriver object, without the encoder
right_driver = BigMotorModule(init_encoder=False)   # Create the right side BigMotorDriver object, without the encoder
led_module = LEDStripModule(STRIP_TYPE,             # Create a LEDStripModule object, with the details of the attached strip
                            STRIP_PIO,
                            STRIP_SM,
                            LEDS_PER_STRIP)
wireless_module = RM2WirelessModule()               # Create a RM2WirelessModule object, which checks this is a wireless build

connection = Connection(is_gamepad, KEY_FILE,      # Create a Connection that keeps the game pad connected
                        supervision_ms=SUPERVISION_MS)
pad = PAD_MAPPING()                     # The pad's controls, decoded from its reports
schemes = [s for s in CONTROL_SCHEMES if usable(s, pad)]  # The ways to drive that this pad has the axes for
buzzer = BUZZER_SLOT.FAST3              # The pin the low voltage buzzer is attached to
exited_due_to_low_voltage = True        # Record if the program exited due to low voltage (assume true to start)
last_speeds = None                      # The speeds the LEDs were last coloured for
scheme = 0                              # Which of schemes is driving

# Check if the pad can drive the rover at all
if not schemes:
    raise ValueError("The pad mapping has none of the axes the control schemes read, see controls.py")


def next_scheme():
    """Swap to the next way of driving, on a press of the pad's scheme button."""
    global scheme
    scheme = (scheme + 1) % len(schemes)
    print("Driving with the", schemes[scheme].__name__)


# Function for mapping a value from one range to another
def map_float(input, in_min, in_max, out_min, out_max):
    return (((input - in_min) * (out_max - out_min)) / (in_max - in_min)) + out_min


def stop_driving():
    """Disable both motors, causing them to coast to a stop, and grey out the LEDs."""
    global last_speeds
    left_driver.motor.disable()
    right_driver.motor.disable()

    if last_speeds is not None:
        last_speeds = None
        for led in range(led_module.strip.num_leds()):
            led_module.strip.set_rgb(led, 128, 128, 128)
        led_module.strip.update()


def drive(forward, steer):
    """Set the motor speeds for a forward and steering input, and colour the LEDs to match."""
    global last_speeds
    left_speed, right_speed = mix(forward, steer)
    left_driver.motor.speed(left_speed * MOTOR_SPEED)
    right_driver.motor.speed(right_speed * MOTOR_SPEED)

    # Redrawing the strip only when a speed changes leaves the loop free at a standstill
    if last_speeds == (left_speed, right_speed):
        return
    last_speeds = (left_speed, right_speed)

    MID_LED = led_module.strip.num_leds() // 2

    # Update the left side LEDs to a colour based on the left speed
    left_hue = map_float(left_speed, SPEED_HUE_RANGE, -SPEED_HUE_RANGE, 0.999, 0.333)
    for led in range(0, MID_LED):
        led_module.strip.set_hsv(led, left_hue, 1.0, 1.0)

    # Update the right side LEDs to a colour based on the right speed
    right_hue = map_float(right_speed, -SPEED_HUE_RANGE, SPEED_HUE_RANGE, 0.999, 0.333)
    for led in range(MID_LED, led_module.strip.num_leds()):
        led_module.strip.set_hsv(led, right_hue, 1.0, 1.0)

    led_module.strip.update()       # Send the new colours to the LEDs


# Ensure the input voltage is above the low level
if yukon.read_input_voltage() > LOW_VOLTAGE_LEVEL:
    exited_due_to_low_voltage = False

    # Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
    try:
        # Register the module objects with their respective slots
        yukon.register_with_slot(left_driver, LEFT_SLOT)
        yukon.register_with_slot(right_driver, RIGHT_SLOT)
        yukon.register_with_slot(led_module, LED_SLOT)
        yukon.register_with_slot(wireless_module, WIRELESS_SLOT)

        yukon.verify_and_initialise()           # Verify that modules are attached to Yukon, and initialise them

        # Switch Bluetooth on, pairing a new pad if A is held. A pad only reports when a control
        # moves, so SUPERVISION_MS decides how long the rover can keep driving on its last report.
        connection.start(pair=yukon.is_pressed('A'))

        pad.on_button(SCHEME_BUTTON, pressed=next_scheme)
        print("Driving with the", schemes[scheme].__name__)

        yukon.enable_main_output()              # Turn on power to the module slots

        # Enable the drivers and regulators on all modules
        left_driver.enable()
        right_driver.enable()
        led_module.enable()

        current_time = ticks_ms()               # Record the start time of the program loop

        # Loop until the BOOT/USER button is pressed
        while not yukon.is_boot_pressed():

            if connection.update():
                yukon.set_led('A', False)
                pad.update()                    # Decode every report the pad has sent since the last loop
                drive(*schemes[scheme](pad))
                print(f"LSpeed = {0.0 - left_driver.motor.speed()}, RSpeed = {right_driver.motor.speed()}", end=", ")
            else:
                # Without a pad the rover must not drive, so it stops while the connection is made
                yukon.set_led('A', True)
                stop_driving()
                pad.reset()
                print("Waiting for a pad", end=", ")

            try:
                # Advance the current time by a number of milliseconds
                current_time = ticks_add(current_time, TIMESTEP_MS)

                # Monitor sensors until the current time is reached, recording the min, max, and average for each
                # This approach accounts for the updates taking a non-zero amount of time to complete
                yukon.monitor_until_ms(current_time)
            except RuntimeError as e:
                left_driver.disable()
                right_driver.disable()
                led_module.disable()
                print(str(e))
                time.sleep(1.0)
                yukon.enable_main_output()
                left_driver.enable()
                right_driver.enable()
                led_module.enable()

            # Get the average voltage recorded from monitoring, and print it out
            readings = yukon.get_readings()
            avg_voltage = readings["Vi_avg"]
            print(f"V = {avg_voltage}")

            # Check if the average input voltage was below the low voltage level
            if avg_voltage < LOW_VOLTAGE_LEVEL:
                exited_due_to_low_voltage = True
                break           # Break out of the loop

    finally:
        connection.stop()           # Disconnect the pad and switch Bluetooth off

        # Put the board back into a safe state, regardless of how the program may have ended
        yukon.reset()
else:
    print(f"> Input voltage below {LOW_VOLTAGE_LEVEL}V!")

# Was the exit caused by the input voltage dropping too low
if exited_due_to_low_voltage:
    buzzer.init(Pin.OUT)    # Set up the buzzer pin as an output

    yukon.set_led('A', True)
    while True:
        # Toggle the buzzer on and off repeatedly
        buzzer.on()
        time.sleep(BUZZER_PERIOD * BUZZER_DUTY)
        buzzer.off()
        time.sleep(BUZZER_PERIOD * (1.0 - BUZZER_DUTY))
