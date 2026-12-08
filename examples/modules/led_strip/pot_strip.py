from pimoroni_yukon import Yukon
from pimoroni_yukon import SLOT1 as POT1_SLOT
from pimoroni_yukon import SLOT2 as POT2_SLOT
from pimoroni_yukon import SLOT3 as POT3_SLOT
from pimoroni_yukon import SLOT5 as STRIP_SLOT
from pimoroni_yukon.modules import PotModule, LEDStripModule
from pimoroni_yukon.timing import ticks_ms, ticks_add

"""
Set the colour of a Neopixel or Dotstar LED strip by turning three Potentiometer + RGB Modules,
connected to Slot1, Slot2 and Slot3. The strip uses a LED Strip Module connected to Slot5.
The potentiometers set either the red, green and blue of the colour, or its hue, saturation and value.
Each potentiometer's LED shows its part of the colour.

Press "A" to switch between red, green and blue, and hue, saturation and value.
Press "Boot/User" to exit the program.
"""

# Constants
STRIP_TYPE = LEDStripModule.NEOPIXEL    # Change to LEDStripModule.DOTSTAR for APA102 style strips
STRIP_PIO = 0                           # The PIO system to use (0 or 1) to drive the strip
STRIP_SM = 0                            # The State Machines (SM) to use to drive the strip
LEDS_PER_STRIP = 60                     # How many LEDs are on the strip
BRIGHTNESS = 1.0                        # The max brightness of the LEDs (only supported by APA102s)
SAMPLES = 10                            # How many readings of each potentiometer to average
SLEEP = 0.05                            # The time to sleep between each update

# Variables
yukon = Yukon()                         # Create a new Yukon object
pots = [PotModule(), PotModule(), PotModule()]  # Create a PotModule object for each part of the colour
module = LEDStripModule(STRIP_TYPE,     # Create a LEDStripModule object, with the details of the attached strip
                        STRIP_PIO,
                        STRIP_SM,
                        LEDS_PER_STRIP,
                        BRIGHTNESS)
use_hsv = False                         # Whether the potentiometers set hue, saturation and value, or red, green and blue when False
last_button_state = False               # The last state of the A button

# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    yukon.register_with_slot(pots[0], POT1_SLOT)    # Register the first PotModule object with its slot
    yukon.register_with_slot(pots[1], POT2_SLOT)    # Register the second PotModule object with its slot
    yukon.register_with_slot(pots[2], POT3_SLOT)    # Register the third PotModule object with its slot
    yukon.register_with_slot(module, STRIP_SLOT)    # Register the LEDStripModule object with the slot
    yukon.verify_and_initialise()                   # Verify that the modules are attached to Yukon, and initialise them
    yukon.enable_main_output()                      # Turn on power to the module slots
    module.enable()                                 # Enable the LEDStripModule's onboard regulator

    current_time = ticks_ms()               # Record the start time of the program loop

    # Loop until the BOOT/USER button is pressed
    while not yukon.is_boot_pressed():

        # Has the A button been newly pressed? If so, switch to the other colour mode
        button_state = yukon.is_pressed('A')
        if button_state and not last_button_state:
            use_hsv = not use_hsv
            yukon.set_led('A', use_hsv)         # Show the hue, saturation and value mode on LED A
        last_button_state = button_state

        # Read the positions of the three potentiometers
        positions = [pot.read(SAMPLES) for pot in pots]

        if use_hsv:
            h, s, v = positions                 # Use the positions as the hue, saturation and value

            # Show the hue at full saturation, the hue at its saturation, then the whole colour
            pots[0].set_hsv(h, 1.0, 1.0)
            pots[1].set_hsv(h, s, 1.0)
            pots[2].set_hsv(h, s, v)

            # Set every LED on the strip to the colour
            for led in range(module.strip.num_leds()):
                module.strip.set_hsv(led, h, s, v)

            print(f"H = {h:.2f}, S = {s:.2f}, V = {v:.2f}")
        else:
            # Convert the positions to red, green and blue levels, from 0 to 255
            r, g, b = (round(position * 255) for position in positions)

            # Show each potentiometer's own level of red, green or blue
            pots[0].set_rgb(r, 0, 0)
            pots[1].set_rgb(0, g, 0)
            pots[2].set_rgb(0, 0, b)

            # Set every LED on the strip to the colour
            for led in range(module.strip.num_leds()):
                module.strip.set_rgb(led, r, g, b)

            print(f"R = {r}, G = {g}, B = {b}")

        # Send the new colours to the LED strip
        module.strip.update()

        # Advance the current time by a number of seconds
        current_time = ticks_add(current_time, int(SLEEP * 1000))

        # Monitor sensors until the current time is reached, recording the min, max, and average for each
        # This approach accounts for the updates taking a non-zero amount of time to complete
        yukon.monitor_until_ms(current_time)

finally:
    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
