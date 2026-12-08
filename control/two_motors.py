import math
import time
from yukon_control import YukonControl, YukonControlError

"""
Drive the two motors of a Dual Motor Module connected to Slot1, through the Yukon Control firmware.
Both speeds are sent on one line, so the motors change speed together, as a robot's wheels should.

Run this on a Raspberry Pi or computer connected to Yukon, not on Yukon itself.
Press Ctrl+C, or "Boot/User" on Yukon, to exit the program.
"""

# Constants
PORT = None                             # None to find Yukon over USB, or a port such as "/dev/serial0" for the UART
SLOT = 1                                # The slot the Dual Motor Module is in
SPEED = 0.005                           # How much to advance the motor phase offset by each update
UPDATES = 50                            # How many times to update the motors per second
SPEED_EXTENT = 1.0                      # How far from zero to drive the motors

# Variables
yukon = YukonControl(PORT)              # Connect to the Yukon Control firmware
phase_offset = 0                        # The offset used to animate the motors

# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    yukon.command("reset")              # Start from a known state, with the main output off

    # Register the Dual Motor Module, check it is attached to Yukon, and initialise it
    yukon.command(f"reg {SLOT} dual_motor")
    yukon.command("init")

    yukon.command("on")                 # Turn on power to the module slots
    yukon.command(f"en {SLOT} 1")       # Enable the motor drivers on the Dual Motor Module

    next_update = time.monotonic()      # Record the start time of the program loop

    # Loop until Yukon reports an event, such as "Boot/User" being pressed or a fault
    while not yukon.events:
        # Give both motors a new speed in a single batch, the second running opposite to the first
        speed = math.sin(phase_offset * math.pi * 2) * SPEED_EXTENT
        yukon.command(f"m {SLOT}.1 {speed:.3f}; m {SLOT}.2 {-speed:.3f}")
        print(f"Speed = {speed:.3f}")

        # Advance the phase offset, wrapping if it exceeds 1.0
        phase_offset += SPEED
        if phase_offset >= 1.0:
            phase_offset -= 1.0

        next_update += 1 / UPDATES
        time.sleep(max(0, next_update - time.monotonic()))

    print("Yukon reported:", ", ".join(yukon.events))

# Put Yukon back into a safe state, regardless of how the program may have ended
finally:
    try:
        yukon.command("off")
    except YukonControlError:
        pass                            # Already off, such as after a fault
    yukon.close()
