import time
from yukon_control import YukonControl

"""
Stream Yukon's input voltage, current, temperature and buttons from the Yukon Control firmware, and
print each sample as it arrives. No modules are needed.

Run this on a Raspberry Pi or computer connected to Yukon, not on Yukon itself.
Press Ctrl+C to exit the program.
"""

# Constants
PORT = None                             # None to find Yukon over USB, or a port such as "/dev/serial0" for the UART
RATE = 10                               # How many samples to stream per second

# Variables
yukon = YukonControl(PORT)              # Connect to the Yukon Control firmware

# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    yukon.command("reset")              # Start from a known state, with the main output off

    # Ask Yukon to send the readings at the given rate, until told to stop
    yukon.command(f"stream {RATE} vin cur temp a b")

    while True:
        yukon.poll()                    # Collect any samples that have arrived
        for ms, values in yukon.samples:
            voltage_in, current, temperature, button_a, button_b = values
            print(f"{ms}ms: Vi = {voltage_in}V, C = {current}A, T = {temperature}C, A = {button_a}, B = {button_b}")
        yukon.samples.clear()
        time.sleep(0.05)

# Stop the stream and close the connection, regardless of how the program may have ended
finally:
    yukon.command("stream 0")
    yukon.close()
