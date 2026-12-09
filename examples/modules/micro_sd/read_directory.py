import os
from pimoroni_yukon import Yukon
from pimoroni_yukon import SLOT1 as SLOT
from pimoroni_yukon.modules import MicroSDModule

"""
List all the files and folders on the card in a Micro SD Card Module connected to Slot1.
"""

# Constants
PATH = "/sd"                # Where to mount the card

# Variables
yukon = Yukon()             # Create a new Yukon object
module = MicroSDModule()    # Create a MicroSDModule object


# Function to print the contents of a folder, and of every folder within it
def print_directory(path, tabs=0):
    # Read each entry's name, type and size in one go, as calling os.stat() on every file is slow in large folders
    for name, entry_type, _, filesize in os.ilistdir(path):
        is_folder = entry_type & 0x4000

        if is_folder:
            size = ""
        elif filesize < 1000:
            size = f"{filesize} B"
        elif filesize < 1000000:
            size = f"{filesize / 1000:.1f} KB"
        else:
            size = f"{filesize / 1000000:.1f} MB"

        # Indent the name to show how deep it is, and mark folders with a slash
        pretty_name = ("   " * tabs) + name + ("/" if is_folder else "")
        print(f"{pretty_name:<40} {size:>10}")

        # Print the contents of the folder too
        if is_folder:
            print_directory(path + "/" + name, tabs + 1)


# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    yukon.register_with_slot(module, SLOT)  # Register the MicroSDModule object with the slot
    yukon.verify_and_initialise()           # Verify that a MicroSDModule is attached to Yukon, and initialise it

    if module.card_present():
        module.mount(PATH)                  # Mount the card so its files can be accessed

        print("Files on card:")
        print("==============")
        print_directory(PATH)
    else:
        print("No card detected. Insert a card and run the program again")

finally:
    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
