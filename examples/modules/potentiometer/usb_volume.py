import time
import usb.device
from usb.device.hid import HIDInterface
from pimoroni_yukon import Yukon
from pimoroni_yukon import SLOT1 as SLOT
from pimoroni_yukon.modules import PotModule

"""
Turn a Potentiometer + RGB Module connected to Slot1 into a USB volume knob.
Turning the potentiometer steps the computer's volume up or down, and its LED shows the position.
The volume is brought to match the potentiometer when the computer connects, and at either end of its travel.

The computer cannot report its volume, so SYNC_VOLUME has the program step it down to zero on
connecting, then up to the potentiometer's position, and step it fully at either end.
Set SYNC_VOLUME to False to count from the potentiometer's position instead.

This uses the usb-device-hid package, which Yukon's firmware includes.
Yukon reconnects to the computer as a media controller when the program starts, keeping its serial port.

Press "Boot/User" to exit the program.
"""

# Constants
SYNC_VOLUME = True                          # Whether to take the computer's volume to match the potentiometer, on connecting and at each end
STEPS = 50                                  # How many volume steps the full turn covers, 100 divided by the computer's step in percent, such as 50 for Windows or 16 for macOS
HYSTERESIS = 0.2                            # How far past a step's edge the potentiometer must turn, as a fraction of a step
END_MARGIN = 0.02                           # How far from each end of travel the potentiometer reaches its end step, from 0.0 to 0.5
SAMPLES = 10                                # How many readings of the potentiometer to average
BRIGHTNESS = 0.5                            # The brightness of the LED, from 0.0 to 1.0
HUE = 0.6                                   # The colour of the LED, from 0.0 to 1.0
SLEEP = 0.01                                # The time to sleep between each update

VOLUME_UP = 0xE9                            # The HID consumer control usage for volume up
VOLUME_DOWN = 0xEA                          # The HID consumer control usage for volume down

# A HID report descriptor for a media controller that sends one 16 bit consumer control usage at a time
CONSUMER_REPORT_DESC = bytes((
    0x05, 0x0C,         # Usage Page (Consumer)
    0x09, 0x01,         # Usage (Consumer Control)
    0xA1, 0x01,         # Collection (Application)
    0x15, 0x00,         # Logical Minimum (0)
    0x26, 0xFF, 0x03,   # Logical Maximum (0x3FF)
    0x19, 0x00,         # Usage Minimum (0)
    0x2A, 0xFF, 0x03,   # Usage Maximum (0x3FF)
    0x75, 0x10,         # Report Size (16)
    0x95, 0x01,         # Report Count (1)
    0x81, 0x00,         # Input (Data, Array, Absolute)
    0xC0,               # End Collection
))

# Variables
yukon = Yukon()                             # Create a new Yukon object
module = PotModule()                        # Create a PotModule object
media = HIDInterface(CONSUMER_REPORT_DESC, interface_str="Yukon Volume")    # Create a USB media controller interface
step = None                                 # The volume step the potentiometer was last at


# Send a consumer control usage to the computer as a press and release
def tap(usage):
    media.send_report(usage.to_bytes(2, "little"))
    media.send_report(b"\x00\x00")


# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    yukon.register_with_slot(module, SLOT)  # Register the PotModule object with the slot
    yukon.verify_and_initialise()           # Verify that a PotModule is attached to Yukon, and initialise it

    # Reconnect to the computer as a media controller, keeping the serial port for the REPL
    usb.device.get().init(media, builtin_driver=True)

    # Loop until the BOOT/USER button is pressed
    while not yukon.is_boot_pressed():
        position = module.read(SAMPLES)     # Read the position of the potentiometer
        module.set_hsv(HUE, 1.0, position * BRIGHTNESS)

        # Scale the position so the end steps are reached a little before each end of travel
        target = min(max((position - END_MARGIN) / (1 - 2 * END_MARGIN), 0.0), 1.0) * STEPS

        # Is the computer not ready?
        if not media.is_open():
            step = None                     # Start counting again once the computer is ready

        # Has the potentiometer yet to start counting steps?
        elif step is None:
            if SYNC_VOLUME:
                # Step the computer's volume down to zero, so it follows the potentiometer from there
                for _ in range(STEPS):
                    tap(VOLUME_DOWN)
                step = 0
            else:
                step = round(target)        # Start counting from wherever the potentiometer is

        # Check if the potentiometer has turned far enough past a step's edge to change step
        if step is not None and abs(target - step) > 0.5 + HYSTERESIS:
            new_step = round(target)
            usage = VOLUME_UP if new_step > step else VOLUME_DOWN
            count = abs(new_step - step)

            # Check if syncing and the potentiometer has reached either end
            if SYNC_VOLUME and new_step in (0, STEPS):
                count = STEPS               # Step a full turn, so the computer's volume reaches its end even if changed elsewhere

            for _ in range(count):
                tap(usage)
            step = new_step

        time.sleep(SLEEP)                   # Sleep for a number of seconds

finally:
    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
