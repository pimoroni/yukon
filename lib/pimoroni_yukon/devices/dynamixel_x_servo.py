# SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
#
# SPDX-License-Identifier: MIT

"""
Classes and functions for controlling Dynamixel X servos (tested on the XL330-M288-T) via Yukon's Serial
Bus Servo module, using Dynamixel Protocol 2.0. The AX servos, which use Protocol 1.0, are in dynamixel_servo.
"""

import struct
from pimoroni_yukon.timing import ticks_add, ticks_diff, ticks_ms
from pimoroni_yukon.errors import TimeoutError
import pimoroni_yukon.logging as logging


# Dynamixel Protocol 2.0
HEADER = b"\xff\xff\xfd\x00"    # Three header bytes, then a reserved zero
HEADER_LENGTH = 7               # The header, ID and two length bytes
STATUS = 0x55                   # The instruction of a reply
BAUD_RATE = 57600

PING = 0x01
READ = 0x02
WRITE = 0x03
REBOOT = 0x08

# Control table. Those before ADDR_TORQUE_ENABLE are in EEPROM, which the servo only writes with its torque off
ADDR_MODEL_NUMBER = 0
ADDR_ID = 7
ADDR_DRIVE_MODE = 10
ADDR_OPERATING_MODE = 11
ADDR_HOMING_OFFSET = 20
ADDR_TEMPERATURE_LIMIT = 31
ADDR_MAX_VOLTAGE_LIMIT = 32
ADDR_MIN_VOLTAGE_LIMIT = 34
ADDR_VELOCITY_LIMIT = 44
ADDR_MAX_POSITION_LIMIT = 48
ADDR_MIN_POSITION_LIMIT = 52
ADDR_TORQUE_ENABLE = 64
ADDR_LED = 65
ADDR_HARDWARE_ERROR_STATUS = 70
ADDR_GOAL_VELOCITY = 104
ADDR_PROFILE_ACCELERATION = 108
ADDR_PROFILE_VELOCITY = 112
ADDR_GOAL_POSITION = 116
ADDR_PRESENT_CURRENT = 126
ADDR_PRESENT_VELOCITY = 128
ADDR_PRESENT_POSITION = 132
ADDR_PRESENT_INPUT_VOLTAGE = 144
ADDR_PRESENT_TEMPERATURE = 146

OPERATING_VELOCITY = 1
OPERATING_POSITION = 3
DRIVE_TIME_BASED_PROFILE = 0x04     # The Drive Mode bit that makes the profile registers times in ms

POSITION_CENTRE = 2048
POSITION_MAX = 4095
DEGREES_PER_POSITION = 360 / 4096
DEGREES_PER_SECOND_PER_VELOCITY = 0.229 * 6     # A velocity unit is 0.229 rpm
VOLTS_PER_UNIT = 0.1
PROFILE_TIME_MAX = 32737                        # The longest time-based profile in ms


def crc16(data):
    # Robotis's CRC-16 (polynomial 0x8005, initial value 0, not reflected), over the packet up to the CRC
    crc = 0
    for byte in data:
        crc ^= byte << 8
        for bit in range(8):
            crc = ((crc << 1) ^ 0x8005) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def stuff(data):
    # Insert 0xFD after every 0xFF 0xFF 0xFD, so the data cannot be read as a header
    out = bytearray()
    for byte in data:
        out.append(byte)
        if byte == 0xFD and len(out) >= 3 and out[-3] == 0xFF and out[-2] == 0xFF:
            out.append(0xFD)
    return out


def unstuff(data):
    # Remove the 0xFD that stuff() inserted after every 0xFF 0xFF 0xFD
    out = bytearray()
    skip = False
    for byte in data:
        if skip:
            skip = False
            continue
        out.append(byte)
        if byte == 0xFD and len(out) >= 3 and out[-3] == 0xFF and out[-2] == 0xFF:
            skip = True
    return out


def make_packet(id, instruction, parameters=b""):
    body = stuff(bytes((instruction,)) + bytes(parameters))

    # Packet: header, ID, length of the instruction, parameters and CRC, then those and the CRC
    packet = bytearray(HEADER)
    packet.append(id)
    packet.extend(struct.pack("<H", len(body) + 2))
    packet.extend(body)
    packet.extend(struct.pack("<H", crc16(packet)))
    return packet


def send_packet(uart, id, duplexer, instruction, parameters=b""):
    packet = make_packet(id, instruction, parameters)

    duplexer.send_on_data()    # Switch to sending data

    # Clear out the receive buffer of anything not in reply to this request
    while uart.any():
        uart.read()

    uart.write(packet)


def send_request(uart, id, duplexer, instruction, parameters=b""):
    # Send a packet the servo replies to, switching to receive the moment it has gone
    duplexer.send_then_receive(uart, make_packet(id, instruction, parameters))


def find_packet(buffer, expected_id):
    # Return (id, error, parameters) of the first whole reply in buffer from expected_id, or None. Each place
    # a header could start is tried, so a stray byte or a bad packet does not hide a good one
    start = buffer.find(HEADER)
    while start >= 0:
        if start + HEADER_LENGTH <= len(buffer):
            id = buffer[start + 4]
            length = buffer[start + 5] | (buffer[start + 6] << 8)
            end = start + HEADER_LENGTH + length

            # Check if the reply arrived whole, its CRC matches, and it is a status from the right servo
            if length >= 4 and end <= len(buffer):
                crc = buffer[end - 2] | (buffer[end - 1] << 8)
                if crc == crc16(buffer[start:end - 2]) and buffer[start + HEADER_LENGTH] == STATUS:
                    if expected_id is None or id == expected_id:
                        body = unstuff(buffer[start + HEADER_LENGTH + 1:end - 2])
                        return id, body[0], bytes(body[1:])
        start = buffer.find(HEADER, start + 1)
    return None


# Receive the reply to a packet sent with send_request(), which has already switched to receive
def receive_packet(uart, expected_id, duplexer, timeout):
    # Calculate how long to wait for data
    ms = int(1000.0 * timeout + 0.5)
    end_ms = ticks_add(ticks_ms(), ms)

    # Gather bytes until they hold a valid reply, or the timeout is reached
    buffer = b""
    reply = None
    while ticks_diff(end_ms, ticks_ms()) > 0:
        count = uart.any()
        if count > 0:
            buffer += uart.read(count)
            reply = find_packet(buffer, expected_id)
            if reply is not None:
                break

    duplexer.send_on_data()             # Switch back to send mode

    # Did nothing arrive at all?
    if reply is None and len(buffer) == 0:
        if expected_id is None:
            raise TimeoutError("Serial servo did not reply within the expected time")
        raise TimeoutError(f"Serial servo #{expected_id} did not reply within the expected time")

    return reply


class XServo:
    SERVO_MODE = 0
    MOTOR_MODE = 1
    DEFAULT_READ_TIMEOUT = 0.05

    # Hardware errors, for read_status()
    OVER_VOLTAGE = 0x01
    OVER_TEMPERATURE = 0x04
    ENCODER_FAULT = 0x08
    ELECTRICAL_SHOCK = 0x10
    OVER_LOADED = 0x20

    FACTORY_ID = 1
    BROADCAST_ID = 0xFE

    def __init__(self, id, uart, duplexer, timeout=DEFAULT_READ_TIMEOUT):
        if id < 0 or id > self.BROADCAST_ID:
            raise ValueError(f"id out of range. Expected 0 to {self.BROADCAST_ID}")

        if timeout <= 0:
            raise ValueError("timeout out of range. Expected greater than 0")

        self.__id = id
        self.__uart = uart
        self.__duplexer = duplexer
        self.__timeout = timeout

        # The operating mode, drive mode, torque state and profile time last set, and the velocity that
        # drive_at(1.0) asks for. None means unknown, so the next use sets it
        self.__mode = None
        self.__drive_mode = None
        self.__enabled = None
        self.__profile_ms = None
        self.__velocity_limit = None

        if self.__id != self.BROADCAST_ID:
            if logging.level >= logging.LOG_INFO:
                print(f"> Searching for Serial Servo #{self.__id} ... ", end="")

            self.verify_id()

            logging.info("found")

            self.__mode = self.mode()
            self.__drive_mode = self.__read(ADDR_DRIVE_MODE, "B")
            self.__enabled = self.is_enabled()
            self.__velocity_limit = self.__read(ADDR_VELOCITY_LIMIT, "<I")

    @property
    def id(self):
        return self.__id

    @staticmethod
    def detect(id, uart, duplexer, timeout=DEFAULT_READ_TIMEOUT):
        if id == XServo.BROADCAST_ID:
            raise ValueError("cannot detect using the broadcast ID")

        send_request(uart, id, duplexer, PING)
        try:
            received = receive_packet(uart, id, duplexer, timeout)
        except TimeoutError:
            return False

        # Check if the reply was invalid, which only a bus fault would give
        if received is None:
            logging.warn(f"Serial Servo #{id} gave an invalid reply")
            return False
        return True

    def verify_id(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot verify the ID when broadcasting")

        self.__send(PING)
        try:
            received = self.__receive()
        except TimeoutError:
            raise RuntimeError(self.__message_header() + "Cannot find servo") from None

        if received is None:
            raise RuntimeError(self.__message_header() + "Gave an invalid reply")

    def change_id(self, new_id):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot change ID when broadcasting")

        if new_id < 0 or new_id >= self.BROADCAST_ID:
            raise ValueError(f"id out of range. Expected 0 to {self.BROADCAST_ID - 1}")

        if logging.level >= logging.LOG_INFO:
            print(self.__message_header() + f"Changing ID to {new_id} ... ", end="")

        self.__write_eeprom(ADDR_ID, "B", new_id)
        self.__id = new_id

        self.verify_id()

        logging.info("success")

    def model_number(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the model number when broadcasting")

        return self.__read(ADDR_MODEL_NUMBER, "<H")

    # Power Control
    def enable(self):
        self.__write(ADDR_TORQUE_ENABLE, "B", 1)
        if self.__id != self.BROADCAST_ID:
            self.__enabled = True

    def disable(self):
        self.__write(ADDR_TORQUE_ENABLE, "B", 0)
        if self.__id != self.BROADCAST_ID:
            self.__enabled = False

    def is_enabled(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the enabled state when broadcasting")

        received = self.__read(ADDR_TORQUE_ENABLE, "B")
        if received is None:
            return None

        return received == 1

    # Movement Control
    def mode(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the mode when broadcasting")

        received = self.__read(ADDR_OPERATING_MODE, "B")
        if received is None:
            return None

        return XServo.MOTOR_MODE if received == OPERATING_VELOCITY else XServo.SERVO_MODE

    def move_to(self, angle, duration):
        position = int((angle / DEGREES_PER_POSITION) + POSITION_CENTRE + 0.5)
        position = min(max(position, 0), POSITION_MAX)

        ms = int(1000.0 * duration + 0.5)
        if ms < 0 or ms > PROFILE_TIME_MAX:
            raise ValueError(f"duration out of range. Expected 0.0s to {PROFILE_TIME_MAX / 1000}s")

        # Make the profile registers take times, rather than a velocity and acceleration
        if self.__id == self.BROADCAST_ID or self.__drive_mode is None or not self.__drive_mode & DRIVE_TIME_BASED_PROFILE:
            drive_mode = (self.__drive_mode or 0) | DRIVE_TIME_BASED_PROFILE
            self.__write_eeprom(ADDR_DRIVE_MODE, "B", drive_mode)
            if self.__id != self.BROADCAST_ID:
                self.__drive_mode = drive_mode

        self.__switch_mode(XServo.SERVO_MODE)

        # Write the profile's acceleration time (none, so the move is at one speed) and total time, if changed
        if self.__id == self.BROADCAST_ID or self.__profile_ms != ms:
            self.__write(ADDR_PROFILE_ACCELERATION, "<II", 0, ms)
            if self.__id != self.BROADCAST_ID:
                self.__profile_ms = ms

        self.__write(ADDR_GOAL_POSITION, "<i", position)

        if logging.level >= logging.LOG_INFO:
            print(self.__message_header() + f"Moving to {(position - POSITION_CENTRE) * DEGREES_PER_POSITION}° in {ms / 1000}s")

    def drive_at(self, speed):
        self.__switch_mode(XServo.MOTOR_MODE)

        speed = min(max(speed, -1.0), 1.0)
        velocity = int(speed * (self.__velocity_limit or 0) + (0.5 if speed >= 0 else -0.5))
        self.__write(ADDR_GOAL_VELOCITY, "<i", velocity)

        if logging.level >= logging.LOG_INFO:
            if velocity == 0:
                print(self.__message_header() + "Stop driving")
            else:
                print(self.__message_header() + f"Driving at {speed}")

    def stop(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot stop when broadcasting")

        if self.__mode == XServo.MOTOR_MODE:
            self.drive_at(0.0)
        else:
            # Clear the profile time, so the servo holds at once rather than easing over the rest of the move
            self.__write(ADDR_PROFILE_ACCELERATION, "<II", 0, 0)
            self.__profile_ms = 0

            # Make the goal the present position
            position = self.__read(ADDR_PRESENT_POSITION, "<i")
            if position is None:
                raise RuntimeError(self.__message_header() + "Gave an invalid reply")
            self.__write(ADDR_GOAL_POSITION, "<i", position)

            if logging.level >= logging.LOG_INFO:
                print(self.__message_header() + "Stop moving")

    # LED Control
    def is_led_on(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the LED state when broadcasting")

        received = self.__read(ADDR_LED, "B")
        if received is None:
            return None

        return received == 1

    def set_led(self, value):
        self.__write(ADDR_LED, "B", 1 if value else 0)

    # Sensing
    def read_angle(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the angle when broadcasting")

        received = self.__read(ADDR_PRESENT_POSITION, "<i")
        if received is None:
            return None

        return (received - POSITION_CENTRE) * DEGREES_PER_POSITION

    def read_speed(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the speed when broadcasting")

        received = self.__read(ADDR_PRESENT_VELOCITY, "<i")
        if received is None:
            return None

        return received * DEGREES_PER_SECOND_PER_VELOCITY

    def read_current(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the current when broadcasting")

        return self.__read(ADDR_PRESENT_CURRENT, "<h")

    def read_voltage(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the voltage when broadcasting")

        received = self.__read(ADDR_PRESENT_INPUT_VOLTAGE, "<H")
        if received is None:
            return None

        return received * VOLTS_PER_UNIT

    def read_temperature(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the temperature when broadcasting")

        return self.__read(ADDR_PRESENT_TEMPERATURE, "B")

    # Fault Status
    def read_status(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the status when broadcasting")

        return self.__read(ADDR_HARDWARE_ERROR_STATUS, "B")

    def reboot(self):
        self.__send(REBOOT)
        if self.__id != self.BROADCAST_ID:
            self.__check_response(self.__receive())
            # A reboot turns the torque off and clears the profile, which the next move or drive sets again
            self.__enabled = False
            self.__profile_ms = None

    # Angle Settings
    def angle_offset(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the angle offset when broadcasting")

        received = self.__read(ADDR_HOMING_OFFSET, "<i")
        if received is None:
            return None

        return received * DEGREES_PER_POSITION

    def set_angle_offset(self, offset):
        raw = int((offset / DEGREES_PER_POSITION) + (0.5 if offset >= 0 else -0.5))
        self.__write_eeprom(ADDR_HOMING_OFFSET, "<i", raw)

    # Limit Settings
    def angle_limits(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the angle limits when broadcasting")

        received = self.__read(ADDR_MAX_POSITION_LIMIT, "<II")
        if received is None:
            return (None, None)

        upper_limit = (received[0] - POSITION_CENTRE) * DEGREES_PER_POSITION
        lower_limit = (received[1] - POSITION_CENTRE) * DEGREES_PER_POSITION
        return lower_limit, upper_limit

    def voltage_limits(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the voltage limits when broadcasting")

        received = self.__read(ADDR_MAX_VOLTAGE_LIMIT, "<HH")
        if received is None:
            return (None, None)

        return received[1] * VOLTS_PER_UNIT, received[0] * VOLTS_PER_UNIT

    def temperature_limit(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the temperature limit when broadcasting")

        return self.__read(ADDR_TEMPERATURE_LIMIT, "B")

    def set_angle_limits(self, lower, upper):
        lower_pos = int((lower / DEGREES_PER_POSITION) + POSITION_CENTRE + 0.5)
        lower_pos = min(max(lower_pos, 0), POSITION_MAX)
        upper_pos = int((upper / DEGREES_PER_POSITION) + POSITION_CENTRE + 0.5)
        upper_pos = min(max(upper_pos, 0), POSITION_MAX)
        lower_pos = min(lower_pos, upper_pos)

        self.__write_eeprom(ADDR_MAX_POSITION_LIMIT, "<II", upper_pos, lower_pos)

    def set_voltage_limits(self, lower, upper):
        lower_raw = int((lower / VOLTS_PER_UNIT) + 0.5)
        upper_raw = int((upper / VOLTS_PER_UNIT) + 0.5)
        lower_raw = min(lower_raw, upper_raw)

        self.__write_eeprom(ADDR_MAX_VOLTAGE_LIMIT, "<HH", upper_raw, lower_raw)

    def set_temperature_limit(self, limit):
        self.__write_eeprom(ADDR_TEMPERATURE_LIMIT, "B", int(limit))

    # Change the operating mode if it differs, which the servo only accepts with its torque off, then make
    # sure the torque is on, as the servo ignores a goal without it
    def __switch_mode(self, mode):
        if self.__id == self.BROADCAST_ID or self.__mode != mode:
            operating = OPERATING_VELOCITY if mode == XServo.MOTOR_MODE else OPERATING_POSITION
            self.__write_eeprom(ADDR_OPERATING_MODE, "B", operating)
            if self.__id != self.BROADCAST_ID:
                self.__mode = mode

        if self.__id == self.BROADCAST_ID or not self.__enabled:
            self.enable()

    # Write to EEPROM, turning the torque off for the write, then back on if it was on before
    def __write_eeprom(self, address, fmt, *values):
        was_enabled = True if self.__id == self.BROADCAST_ID else self.__enabled
        if was_enabled is not False:
            self.disable()

        self.__write(address, fmt, *values)

        if was_enabled:
            self.enable()

    # Read registers, returning the value or a tuple of values fmt gives, or None for an invalid reply
    def __read(self, address, fmt):
        length = struct.calcsize(fmt)
        self.__send(READ, struct.pack("<HH", address, length))
        received = self.__receive()
        if received is None or received[1] & 0x7F != 0 or len(received[2]) != length:
            return None

        data = struct.unpack(fmt, received[2])
        if len(data) == 1:
            return data[0]
        return data

    def __write(self, address, fmt, *values):
        self.__send(WRITE, struct.pack("<H", address) + struct.pack(fmt, *values))
        if self.__id != self.BROADCAST_ID:
            self.__check_response(self.__receive())

    def __check_response(self, response):
        # Check if the status reply to a write was invalid. The write was still sent, so this is not raised
        if response is None:
            return

        # The top bit flags a hardware error, which read_status() reports, so only the rest is an error here
        if response[1] & 0x7F != 0:
            raise ValueError(self.__message_header() + f"Rejected the request with error {response[1] & 0x7F}")

    # Send a packet, switching to receive its reply unless broadcasting, as broadcasts get none
    def __send(self, instruction, parameters=b""):
        if self.__id == self.BROADCAST_ID:
            send_packet(self.__uart, self.__id, self.__duplexer, instruction, parameters)
        else:
            send_request(self.__uart, self.__id, self.__duplexer, instruction, parameters)

    def __receive(self):
        return receive_packet(self.__uart, self.__id, self.__duplexer, self.__timeout)

    def __message_header(self):
        return f"[Servo{self.__id}] "


class XServoBroadcaster:

    def __init__(self, uart, duplexer, timeout=XServo.DEFAULT_READ_TIMEOUT):
        self.__servo = XServo(XServo.BROADCAST_ID, uart, duplexer, timeout)

    # Power Control
    def enable_all(self):
        self.__servo.enable()

    def disable_all(self):
        self.__servo.disable()

    # Movement Control
    def move_all_to(self, angle, duration):
        self.__servo.move_to(angle, duration)

    # LED Control
    def set_all_leds(self, value):
        self.__servo.set_led(value)
