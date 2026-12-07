from yukon_control import YukonControl

"""
Find a Yukon running the Yukon Control firmware, then print its firmware version, the module in each
of its slots, and its input voltage and temperature.

Run this on a Raspberry Pi or computer connected to Yukon, not on Yukon itself.
"""

# Constants
PORT = None                             # None to find Yukon over USB, or a port such as "/dev/serial0" for the UART

# Variables
yukon = YukonControl(PORT)              # Connect to the Yukon Control firmware

# Wrap the code in a try block, so the connection is always closed
try:
    print("Connected to", yukon.serial.port, "running", " ".join(yukon.command("?")))

    yukon.command("reset")              # Start from a known state, with the main output off

    # Detect the module in each slot, which replies with a slot number and module name for each
    values = yukon.command("detect")
    for i in range(0, len(values), 2):
        print(f"Slot{values[i]}: {values[i + 1]}")

    voltage_in, temperature = yukon.command("r vin temp")
    print(f"Input voltage = {voltage_in}V, Temperature = {temperature}C")

finally:
    yukon.close()
