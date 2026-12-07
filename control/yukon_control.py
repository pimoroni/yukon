"""
A small helper for talking to a Yukon running the Yukon Control firmware, shared by the examples in
this folder. It finds Yukon's protocol port, sends commands and returns their replies, and keeps
aside the events and stream samples Yukon sends between them. The commands are described in
docs/yukon_control.md.

This runs on a Raspberry Pi or computer, not on Yukon, and needs pyserial:

    python3 -m pip install pyserial
"""
import serial
from serial.tools import list_ports

YUKON_VID = 0x2E8A
YUKON_PID = 0x105B


class YukonControlError(Exception):
    """An error Yukon replied with. Its name attribute holds the error's name, such as NotReady."""

    def __init__(self, name, text):
        super().__init__(f"{name}: {text}" if text else name)
        self.name = name


def find_port(timeout=0.5):
    """Return the USB serial port of the first Yukon found running the Yukon Control firmware."""
    for port in list_ports.comports():
        if port.vid == YUKON_VID and port.pid == YUKON_PID:
            try:
                with serial.Serial(port.device, 115200, timeout=timeout) as candidate:
                    candidate.write(b"?\n")
                    if candidate.readline().startswith(b"ok yukon-control"):
                        return port.device
            except serial.SerialException:
                pass    # The port is in use by another program, so try the next
    raise RuntimeError("No Yukon running the Yukon Control firmware was found")


class YukonControl:
    """
    A connection to the Yukon Control firmware, over USB or a UART. With no port given, it finds
    Yukon over USB. For the UART on a Raspberry Pi, give the port as "/dev/serial0".
    """

    def __init__(self, port=None, baudrate=115200, timeout=1.0):
        self.serial = serial.Serial(port or find_port(), baudrate, timeout=timeout)
        self.serial.reset_input_buffer()
        self.events = []        # The events received, oldest first, such as "failsafe"
        self.samples = []       # The stream samples received, oldest first, as (time in ms, values)

    def command(self, text):
        """
        Send a command, or several separated by ';', and return the reply's values as a list of
        strings, which is empty for a plain "ok". Raises YukonControlError if Yukon replies with an error.
        """
        self.serial.write((text + "\n").encode())
        while True:
            line = self._read_line()
            if line is None:
                raise TimeoutError(f"Yukon did not reply to {text!r}")
            if line == "ok" or line.startswith("ok "):
                return line[3:].split()
            if line.startswith("err "):
                name, _, message = line[4:].partition(" ")
                raise YukonControlError(name, message)
            self._keep(line)

    def poll(self):
        """Read any events and stream samples waiting, without waiting for more."""
        while self.serial.in_waiting:
            line = self._read_line()
            if line:
                self._keep(line)

    def close(self):
        self.serial.close()

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.close()

    def _read_line(self):
        raw = self.serial.readline()
        if not raw:
            return None
        return raw.decode(errors="replace").strip()

    def _keep(self, line):
        if line.startswith("ev "):
            self.events.append(line[3:])
        elif line.startswith("st "):
            parts = line[3:].split()
            self.samples.append((int(parts[0]), parts[1:]))
