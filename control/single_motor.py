import math
import time
from yukon_control import YukonControl, YukonControlError

"""
Drive a single motor from a Big Motor + Encoder Module connected to Slot1, through the Yukon Control
firmware. A wave pattern will be played on the attached motor, and its position printed out.

Run this on a Raspberry Pi or computer connected to Yukon, not on Yukon itself.
Press Ctrl+C, or "Boot/User" on Yukon, to exit the program.
"""

# Constants
PORT = None                             # None to find Yukon over USB, or a port such as "/dev/serial0" for the UART
SLOT = 1                                # The slot the Big Motor + Encoder Module is in
GEAR_RATIO = 30                         # The gear ratio of the motor
ENCODER_CPR = 12                        # The number of counts a single encoder shaft revolution will produce
MOTOR_CPR = GEAR_RATIO * ENCODER_CPR    # The number of counts a single motor shaft revolution will produce
ENCODER_REVERSED = False                # Set to True if the encoder counts down when the motor drives forward

SPEED = 0.005                           # How much to advance the motor phase offset by each update
UPDATES = 50                            # How many times to update the motor per second
SPEED_EXTENT = 1.0                      # How far from zero to drive the motor

# Variables
yukon = YukonControl(PORT)              # Connect to the Yukon Control firmware
phase_offset = 0                        # The offset used to animate the motor

# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    yukon.command("reset")              # Start from a known state, with the main output off

    # Register the Big Motor + Encoder Module, check it is attached to Yukon, and initialise it
    direction = 1 if ENCODER_REVERSED else 0
    yukon.command(f"reg {SLOT} big_motor cpr={MOTOR_CPR} direction={direction}")
    yukon.command("init")

    yukon.command("on")                 # Turn on power to the module slots
    yukon.command(f"en {SLOT} 1")       # Enable the motor driver on the Big Motor + Encoder Module

    next_update = time.monotonic()      # Record the start time of the program loop

    # Loop until Yukon reports an event, such as "Boot/User" being pressed or a fault
    while not yukon.events:
        # Give the motor a new speed, and read back its encoder position
        speed = math.sin(phase_offset * math.pi * 2) * SPEED_EXTENT
        yukon.command(f"m {SLOT} {speed:.3f}")
        count = int(yukon.command(f"r {SLOT}.enc")[0])
        print(f"Speed = {speed:.3f}, Revolutions = {count / MOTOR_CPR:.3f}")

        # Advance the phase offset, wrapping if it exceeds 1.0
        phase_offset += SPEED
        if phase_offset >= 1.0:
            phase_offset -= 1.0

        # Wait until the next update. Each command also resets Yukon's failsafe, which stops the
        # motor if this program stops sending for half a second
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
