import time
from pimoroni_yukon import Yukon
from pimoroni_yukon import SLOT1 as SLOT
from pimoroni_yukon.modules import MicroSDModule

"""
Log Yukon's input voltage, current and temperature to a file on the card in a
Micro SD Card Module connected to Slot1.

Press "Boot/User" to exit the program.
"""

# Constants
PATH = "/sd"                            # Where to mount the card
FILENAME = "yukon_log.csv"              # The file to add the readings to
INTERVAL = 1.0                          # The time to wait between each reading

# Variables
yukon = Yukon()                         # Create a new Yukon object
module = MicroSDModule()                # Create a MicroSDModule object

# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    yukon.register_with_slot(module, SLOT)  # Register the MicroSDModule object with the slot
    yukon.verify_and_initialise()           # Verify that a MicroSDModule is attached to Yukon, and initialise it
    module.mount(PATH)                      # Mount the card so its files can be accessed

    # Open the file for adding to, and write a heading line
    with open(f"{PATH}/{FILENAME}", "a") as file:
        file.write("Time (s),Voltage (V),Current (A),Temperature (C)\n")
        start = time.ticks_ms()

        # Loop until the BOOT/USER button is pressed
        while not yukon.is_boot_pressed():
            seconds = time.ticks_diff(time.ticks_ms(), start) / 1000
            voltage = yukon.read_input_voltage()
            current = yukon.read_current()
            temperature = yukon.read_temperature()

            line = f"{seconds:.1f},{voltage:.2f},{current:.2f},{temperature:.1f}"
            file.write(line + "\n")
            file.flush()                    # Save the line to the card, in case power is lost
            print(line)

            time.sleep(INTERVAL)            # Sleep for a number of seconds

finally:
    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
