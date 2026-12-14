import time
import usb.device
from usb.device.keyboard import KeyboardInterface, KeyCode
from pimoroni_yukon import Yukon
from pimoroni_yukon.modules import MechKeyModule

"""
Turn a set of Mechanical Key + RGB Modules connected to Slots into a USB keyboard.
Each key sends its own key combination to the computer, and brightens its LED while held.

This uses the usb-device-keyboard package, which Yukon's firmware includes.
Yukon reconnects to the computer as a keyboard when the program starts, keeping its serial port.

Press "Boot/User" to exit the program.
"""

# Constants
KEYS = (                                    # The keys each module sends, in slot order
    (KeyCode.LEFT_CTRL, KeyCode.X),         # Cut
    (KeyCode.LEFT_CTRL, KeyCode.C),         # Copy
    (KeyCode.LEFT_CTRL, KeyCode.V),         # Paste
    (KeyCode.LEFT_CTRL, KeyCode.Z),         # Undo
    (KeyCode.LEFT_CTRL, KeyCode.Y),         # Redo
    (KeyCode.LEFT_CTRL, KeyCode.S),         # Save
)
BRIGHTNESS = 1.0                            # The brightness of a key's LED while held, from 0.0 to 1.0
IDLE_BRIGHTNESS = 0.1                       # The brightness of a key's LED while released, from 0.0 to 1.0
SLEEP = 0.005                               # The time to sleep between each update

# Variables
yukon = Yukon()                             # Create a new Yukon object
keyboard = KeyboardInterface()              # Create a USB keyboard interface
modules = []                                # A list to store MechKeyModule objects created later
last_down = []                              # The keys last sent to the computer

# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    # Find out which slots of Yukon have MechKeyModule attached
    for slot_id in yukon.find_slots_with(MechKeyModule):
        module = MechKeyModule()                    # Create a MechKeyModule object
        yukon.register_with_slot(module, slot_id)   # Register the MechKeyModule object with the slot
        modules.append(module)                      # Add the object to the module list

    print(f"Found {len(modules)} keys")

    yukon.verify_and_initialise()               # Verify that MechKeyModules are attached to Yukon, and initialise them

    # Reconnect to the computer as a keyboard, keeping the serial port for the REPL
    usb.device.get().init(keyboard, builtin_driver=True)

    # Loop until the BOOT/USER button is pressed
    while not yukon.is_boot_pressed():

        down = []
        for i, module in enumerate(modules):
            pressed = module.is_pressed()           # Read the state of each key
            hue = i / len(modules)                  # Space the colours evenly across the keys
            module.set_hsv(hue, 1.0, BRIGHTNESS if pressed else IDLE_BRIGHTNESS)

            # Is the key held, and does it have a key combination?
            if pressed and i < len(KEYS):
                down.extend(KEYS[i])

        # Check if the held keys have changed, and if the computer is ready to receive them
        if down != last_down and keyboard.is_open():
            if keyboard.send_keys(down):
                last_down = down                    # Record the keys sent, so a failed send is retried

        time.sleep(SLEEP)                           # Sleep for a number of seconds

finally:
    # Release any held keys, so the computer does not see them stuck down
    if keyboard.is_open():
        keyboard.send_keys(())

    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
