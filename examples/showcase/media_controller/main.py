import time
import usb.device
from pimoroni import RGBLED, ClusterLED
from pimoroni_yukon import Yukon
from pimoroni_yukon.modules import MechKeyModule, PotModule
from pwm import PWMCluster
from media import MediaInterface

"""
A showcase of Yukon as a USB media controller for a computer. It uses up to six
Mechanical Key + RGB and Potentiometer + RGB modules, in whichever slots they are in.

Each key sends a media control, such as play/pause or next track, and lights its
LED brightly while held. The first potentiometer sets the volume, and shows its
position on its LED.

The volume is brought to match the potentiometer when the computer connects, and
again whenever the potentiometer reaches either end of its travel.

The computer cannot report its volume, so SYNC_POTS has the program step it down to
zero on connecting, then up to the potentiometer's position, and step it fully at
either end. Set SYNC_POTS to False to count from the potentiometer's position instead.

A PWMCluster drives the LEDs of every module using PIO, so all six slots can be used.

This uses the usb-device-hid package, which Yukon's firmware includes.
Yukon reconnects to the computer as a media controller when the program starts,
keeping its serial port.

Press "Boot/User" to exit the program.
"""

# Constants
KEYS = (                                    # The media control each key sends, in slot order
    MediaInterface.PLAY_PAUSE,
    MediaInterface.PREVIOUS_TRACK,
    MediaInterface.NEXT_TRACK,
    MediaInterface.MUTE,
    MediaInterface.STOP,
)
POTS = (                                    # The controls each potentiometer steps up and down, in slot order
    (MediaInterface.VOLUME_UP, MediaInterface.VOLUME_DOWN),
)
SYNC_POTS = True                            # Whether each potentiometer takes its control to match its position, on connecting and at each end
STEPS = 50                                  # How many steps a potentiometer's full turn covers, for the volume 100 divided by the computer's step in percent, such as 50 for Windows or 16 for macOS
HYSTERESIS = 0.2                            # How far past a step's edge a potentiometer must turn, as a fraction of a step
END_MARGIN = 0.02                           # How far from each end of travel a potentiometer reaches its end step, from 0.0 to 0.5
SAMPLES = 10                                # How many readings of each potentiometer to average
KEY_BRIGHTNESS = 1.0                        # The brightness of a key's LED while held, from 0.0 to 1.0
IDLE_BRIGHTNESS = 0.1                       # The brightness of a key's LED while released, from 0.0 to 1.0
POT_HUE = 1 / 3                             # The hue of the first potentiometer's LED, green, with any others spaced evenly from it
POT_BRIGHTNESS = 0.5                        # The brightness of a potentiometer's LED at its highest position, from 0.0 to 1.0
SLEEP = 0.005                               # The time to sleep between each update
CLUSTER_PIO = 0                             # The PIO system to use (0 or 1) to drive the LED cluster
CLUSTER_SM = 0                              # The State Machines (SM) to use to drive the LED cluster

# Variables
yukon = Yukon()                             # Create a new Yukon object
media = MediaInterface()                    # Create a USB media controller interface
keys = []                                   # A list to store MechKeyModule objects created later
pots = []                                   # A list to store PotModule objects created later
pot_steps = []                              # The step each potentiometer was last at
last_held = []                              # The media controls last sent as held

# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    # Find out which slots of Yukon have MechKeyModule attached
    for slot_id in yukon.find_slots_with(MechKeyModule):
        module = MechKeyModule(init_rgb=False)      # Create a MechKeyModule object, but do not have it create an RGBLED object
        yukon.register_with_slot(module, slot_id)   # Register the MechKeyModule object with the slot
        keys.append(module)                         # Add the object to the key list

    # Find out which slots of Yukon have PotModule attached
    for slot_id in yukon.find_slots_with(PotModule):
        module = PotModule(init_rgb=False)          # Create a PotModule object, but do not have it create an RGBLED object
        yukon.register_with_slot(module, slot_id)   # Register the PotModule object with the slot
        pots.append(module)                         # Add the object to the potentiometer list
        pot_steps.append(None)

    print(f"Found {len(keys)} keys and {len(pots)} potentiometers")

    yukon.verify_and_initialise()               # Verify that the modules are attached to Yukon, and initialise them

    # Create a PWMCluster object, with a list of LED pins to control, inverted as the LEDs light on a low output.
    # The keys' pins come first, then the potentiometers'
    modules = keys + pots
    leds = PWMCluster(CLUSTER_PIO, CLUSTER_SM,
                      pins=[pin for module in modules for pin in module.led_pins], invert=True)

    # Create an RGBLED for each module from its three channels of the cluster.
    # Their changes wait for leds.load(), so every LED updates together
    rgb_leds = [RGBLED(*(ClusterLED(leds, i * 3 + c, load=False) for c in range(3))) for i in range(len(modules))]
    key_leds = rgb_leds[:len(keys)]
    pot_leds = rgb_leds[len(keys):]

    # Reconnect to the computer as a media controller, keeping the serial port for the REPL
    usb.device.get().init(media, builtin_driver=True)

    # Loop until the BOOT/USER button is pressed
    while not yukon.is_boot_pressed():

        held = []
        for i, module in enumerate(keys):
            pressed = module.is_pressed()           # Read the state of each key
            hue = i / len(keys)                     # Space the colours evenly across the keys
            key_leds[i].set_hsv(hue, 1.0, KEY_BRIGHTNESS if pressed else IDLE_BRIGHTNESS)

            # Is the key held, and does it have a media control?
            if pressed and i < len(KEYS):
                held.append(KEYS[i])

        # Check if the held controls have changed, and if the computer is ready to receive them
        if held != last_held and media.is_open():
            if media.send_usages(held):
                last_held = held                    # Record the controls sent, so a failed send is retried

        for i, module in enumerate(pots):
            position = module.read(SAMPLES)         # Read the position of each potentiometer
            hue = (POT_HUE + i / len(pots)) % 1.0   # Space the colours evenly across the potentiometers
            pot_leds[i].set_hsv(hue, 1.0, position * POT_BRIGHTNESS)

            # Scale the position so the end steps are reached a little before each end of travel
            target = min(max((position - END_MARGIN) / (1 - 2 * END_MARGIN), 0.0), 1.0) * STEPS

            # Is the computer not ready, or does the potentiometer have no controls to step?
            if not media.is_open() or i >= len(POTS):
                pot_steps[i] = None                 # Start counting again once the computer is ready
                continue

            increase, decrease = POTS[i]

            # Check if the potentiometer has yet to start counting steps
            if pot_steps[i] is None:
                if SYNC_POTS:
                    # Step the computer's control down to its lowest, so it follows the potentiometer from there
                    for _ in range(STEPS):
                        media.tap(decrease)
                    pot_steps[i] = 0
                else:
                    pot_steps[i] = round(target)    # Start counting from wherever the potentiometer is

            # Check if the potentiometer has turned far enough past a step's edge to change step
            if abs(target - pot_steps[i]) > 0.5 + HYSTERESIS:
                new_step = round(target)
                usage = increase if new_step > pot_steps[i] else decrease
                count = abs(new_step - pot_steps[i])

                # Check if syncing and the potentiometer has reached either end
                if SYNC_POTS and new_step in (0, STEPS):
                    count = STEPS                   # Step a full turn, so the computer's control reaches its end even if changed elsewhere

                for _ in range(count):
                    media.tap(usage)

                pot_steps[i] = new_step

        leds.load()                                 # Show every LED change at once

        time.sleep(SLEEP)                           # Sleep for a number of seconds

finally:
    # Release any held controls, so the computer does not see them stuck down
    if media.is_open():
        media.send_usages(())

    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
