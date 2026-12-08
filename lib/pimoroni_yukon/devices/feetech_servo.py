# SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
#
# SPDX-License-Identifier: MIT

"""
Classes and functions for controlling Feetech STS and SCS serial bus servos via Yukon's Serial
Bus Servo module. STS support is tested with STS3215 and STS3032 servos sharing one bus, and
SCS support with an SC09. Both series frame packets as Dynamixel Protocol 1.0 does, with
Feetech's own control table. STS values are little-endian and SCS values big-endian, and those
that can be negative use a sign bit rather than two's complement.

Feetech connectors carry their pins in the reverse order to the module's, so a servo's cable
needs its ground and data wires swapped before it is plugged in.
"""

import struct
from time import sleep_ms
from pimoroni_yukon.timing import ticks_add, ticks_diff, ticks_ms
from pimoroni_yukon.errors import TimeoutError
import pimoroni_yukon.logging as logging


# Feetech Protocol
HEADER = b"\xff\xff"
HEADER_LENGTH = 4               # Two header bytes, then ID and length
BAUD_RATE = 1000000

PING = 0x01
READ = 0x02
WRITE = 0x03

# Control table, shared by both series unless named. Those before ADDR_TORQUE_ENABLE are in EEPROM, which
# the servo only writes, and so saves, while the series' lock register is 0. Locked, it acknowledges a write
# there but ignores it
ADDR_MODEL_NUMBER = 3
ADDR_ID = 5
ADDR_MIN_ANGLE_LIMIT = 9        # Then the max angle limit
ADDR_MAX_TEMPERATURE = 13
ADDR_MAX_VOLTAGE = 14           # Then the min voltage
ADDR_STS_OFFSET = 31
ADDR_STS_MODE = 33
ADDR_TORQUE_ENABLE = 40
ADDR_STS_ACCELERATION = 41      # Then goal position, goal time and goal speed, written together by an STS move
ADDR_GOAL_POSITION = 42         # Then goal time and goal speed, written together by an SCS move
ADDR_GOAL_TIME = 44
ADDR_GOAL_SPEED = 46
ADDR_SCS_LOCK = 48
ADDR_STS_LOCK = 55
ADDR_PRESENT_POSITION = 56      # Then present speed, present load, voltage and temperature
ADDR_STATUS = 65
ADDR_MOVING = 66
ADDR_PRESENT_CURRENT = 69

STS_MODE_POSITION = 0
STS_MODE_WHEEL = 1

SIGN_BIT = 0x8000               # The sign of a position or speed
LOAD_SIGN_BIT = 0x0400          # The sign of a load, and of an SCS servo's PWM in wheel mode
OFFSET_SIGN_BIT = 0x0800        # The sign of an STS servo's offset

VOLTS_PER_UNIT = 0.1


def checksum(id, length, instruction, parameters):
    # The ones' complement of the sum of everything after the header
    return (~(id + length + instruction + sum(parameters))) & 0xFF


def to_sign_magnitude(value, sign_bit):
    # Encode value as a magnitude with sign_bit set when negative, as the servo stores it
    return (-value) | sign_bit if value < 0 else value


def from_sign_magnitude(raw, sign_bit):
    return -(raw & ~sign_bit) if raw & sign_bit else raw


def make_packet(id, instruction, parameters=b""):
    length = len(parameters) + 2    # The instruction, parameters and checksum
    packet = bytearray(HEADER)
    packet.extend((id, length, instruction))
    packet.extend(parameters)
    packet.append(checksum(id, length, instruction, parameters))
    return packet


# Send a packet that gets no reply, such as a broadcast
def send_packet(uart, id, duplexer, instruction, parameters=b""):
    packet = make_packet(id, instruction, parameters)

    duplexer.send_on_data()    # Switch to sending data

    # Clear out the receive buffer of anything not in reply to this request
    while uart.any():
        uart.read()

    uart.write(packet)


# Send a request, switching to receive the moment it has gone, as an STS3215 replies about 24 us after it
def send_request(uart, id, duplexer, instruction, parameters=b""):
    duplexer.send_then_receive(uart, make_packet(id, instruction, parameters))


def __reply_at(buffer, start, expected_id):
    # Return (id, error, parameters) of a reply whose ID byte is at start, or None if it is not whole and valid
    if start + 3 > len(buffer):
        return None
    id = buffer[start]
    length = buffer[start + 1]
    end = start + 2 + length

    # Check if the reply arrived whole and its checksum matches. An ID of 0xFF is the header continuing
    if id == 0xFF or length < 2 or end > len(buffer):
        return None
    error = buffer[start + 2]
    parameters = bytes(buffer[start + 3:end - 1])
    if buffer[end - 1] != checksum(id, length, error, parameters):
        return None
    if expected_id is not None and id != expected_id:
        return None
    return id, error, parameters


def find_packet(buffer, expected_id, expected_length=None):
    # Return (id, error, parameters) of the first whole reply in buffer from expected_id, or None. Each place
    # a header could start is tried, so a stray byte or a bad packet does not hide a good one
    start = buffer.find(HEADER)
    while start >= 0:
        reply = __reply_at(buffer, start + 2, expected_id)
        if reply is not None:
            return reply
        start = buffer.find(HEADER, start + 1)

    # A servo with a short return delay can start replying before the switch to receive, losing one or both
    # header bytes, so accept a reply at the start whose ID and length are the ones expected
    if expected_id is not None and expected_length is not None:
        for start in (0, 1):
            if start == 1 and (len(buffer) == 0 or buffer[0] != 0xFF):
                continue
            if start + 1 < len(buffer) and buffer[start] == expected_id and buffer[start + 1] == expected_length:
                reply = __reply_at(buffer, start, expected_id)
                if reply is not None:
                    return reply
    return None


def receive_packet(uart, expected_id, duplexer, timeout, expected_length=None):
    # Receive the reply to a request sent with send_request(), which has already switched to receive.
    # expected_length= is the reply's length byte, 2 more than the parameters, which lets a reply missing its
    # header bytes be recognised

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
            reply = find_packet(buffer, expected_id, expected_length)
            if reply is not None:
                break

    duplexer.send_on_data()             # Switch back to send mode

    # Did nothing arrive at all?
    if reply is None and len(buffer) == 0:
        if expected_id is None:
            raise TimeoutError("Serial servo did not reply within the expected time")
        raise TimeoutError(f"Serial servo #{expected_id} did not reply within the expected time")

    return reply


class STSServo:
    SERVO_MODE = 0
    MOTOR_MODE = 1
    DEFAULT_READ_TIMEOUT = 0.05

    # Faults, for read_status()
    OVER_VOLTAGE = 0x01
    ANGLE_SENSOR_FAULT = 0x02
    OVER_TEMPERATURE = 0x04
    OVER_CURRENT = 0x08
    OVER_LOADED = 0x20

    FACTORY_ID = 1
    BROADCAST_ID = 0xFE

    # What differs between the series. SCSServo replaces these
    BYTE_ORDER = "<"
    ADDR_LOCK = ADDR_STS_LOCK
    POSITION_CENTRE = 2048
    POSITION_MAX = 4095
    DEGREES_PER_POSITION = 360 / 4096
    SPEED_MAX = 3400                # Steps per second at drive_at(1.0), near an STS3215's top speed

    # The ramp drive_at() gives a change of speed, in units of 100 steps per second squared. With no ramp, at 0,
    # a drive overshoots its speed before settling
    DRIVE_ACCELERATION = 50

    # Attempts at a read or ping whose reply is invalid or missing. An STS3215 replies about 24 us after a
    # request whatever its return delay, so a switch to receive that an interrupt delays can lose some or all
    # of the reply
    ATTEMPTS = 2

    # How long a broadcast waits after writing to EEPROM, as a servo ignores requests while it saves. A
    # write to one servo waits for its reply instead. An SC09 missed requests sent 10 ms after, but not 20 ms
    EEPROM_SAVE_MS = 30

    def __init__(self, id, uart, duplexer, timeout=DEFAULT_READ_TIMEOUT):
        if id < 0 or id > self.BROADCAST_ID:
            raise ValueError(f"id out of range. Expected 0 to {self.BROADCAST_ID}")

        if timeout <= 0:
            raise ValueError("timeout out of range. Expected greater than 0")

        self.__id = id
        self.__uart = uart
        self.__duplexer = duplexer
        self.__timeout = timeout

        # The mode and torque state last set. None means unknown, so the next use sets it
        self.__mode = None
        self.__enabled = None

        if self.__id != self.BROADCAST_ID:
            if logging.level >= logging.LOG_INFO:
                print(f"> Searching for Serial Servo #{self.__id} ... ", end="")

            self.verify_id()

            logging.info("found")

            self.__mode = self.mode()
            self.__enabled = self.is_enabled()

    @property
    def id(self):
        return self.__id

    @staticmethod
    def detect(id, uart, duplexer, timeout=DEFAULT_READ_TIMEOUT):
        if id == STSServo.BROADCAST_ID:
            raise ValueError("cannot detect using the broadcast ID")

        any_reply = False
        for attempt in range(STSServo.ATTEMPTS):
            send_request(uart, id, duplexer, PING)
            try:
                received = receive_packet(uart, id, duplexer, timeout, 2)
            except TimeoutError:
                continue

            if received is not None:
                return True
            any_reply = True

        # Check if replies came but none was valid, which a late switch to receive alone rarely gives
        if any_reply:
            logging.warn(f"Serial Servo #{id} gave an invalid reply")
        return False

    def verify_id(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot verify the ID when broadcasting")

        any_reply = False
        for attempt in range(self.ATTEMPTS):
            self.__send(PING)
            try:
                received = self.__receive()
            except TimeoutError:
                continue

            if received is not None:
                return
            any_reply = True

        if any_reply:
            raise RuntimeError(self.__message_header() + "Gave an invalid reply")
        raise RuntimeError(self.__message_header() + "Cannot find servo")

    def change_id(self, new_id):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot change ID when broadcasting")

        if new_id < 0 or new_id >= self.BROADCAST_ID:
            raise ValueError(f"id out of range. Expected 0 to {self.BROADCAST_ID - 1}")

        if logging.level >= logging.LOG_INFO:
            print(self.__message_header() + f"Changing ID to {new_id} ... ", end="")

        # The servo answers the ID write, and the lock after it, at its new ID
        self.__write(self.ADDR_LOCK, "B", 0)
        self.__send(WRITE, struct.pack("BB", ADDR_ID, new_id))
        self.__id = new_id
        self.__check_response(self.__receive())
        self.__write(self.ADDR_LOCK, "B", 1)

        self.verify_id()

        logging.info("success")

    def model_number(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the model number when broadcasting")

        # The STS3215 reports 777, the STS3032 521 and the SC09 1284
        return self.__read(ADDR_MODEL_NUMBER, "H")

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

        received = self.__read(ADDR_STS_MODE, "B")
        if received is None:
            return None

        return STSServo.MOTOR_MODE if received == STS_MODE_WHEEL else STSServo.SERVO_MODE

    def move_to(self, angle, duration):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot move to an angle over a duration when broadcasting, as each servo's start is needed")

        if duration < 0:
            raise ValueError("duration out of range. Expected 0.0s or more")

        position = self.__angle_to_position(angle)
        self.__switch_mode(STSServo.SERVO_MODE)

        # Calculate the speed that covers the distance in the duration. A speed of 0 is the servo's top speed
        speed = 0
        if duration > 0:
            start = self.__read(ADDR_PRESENT_POSITION, "H")
            if start is None:
                raise RuntimeError(self.__message_header() + "Gave an invalid reply")
            distance = abs(position - from_sign_magnitude(start, SIGN_BIT))
            speed = min(max(int(distance / duration + 0.5), 1), self.SPEED_MAX)

        # Write the acceleration (none, so the move is at one speed), goal position, goal time and goal speed,
        # then turn the torque on, so the servo heads for this goal and not the one it last had
        self.__write(ADDR_STS_ACCELERATION, "BHHH", 0, position, 0, speed)
        self.__enable_if_disabled()

        if logging.level >= logging.LOG_INFO:
            print(self.__message_header() + f"Moving to {self.__position_to_angle(position)}° in {duration}s")

    def drive_at(self, speed):
        speed = min(max(speed, -1.0), 1.0)
        value = int(speed * self.SPEED_MAX + (0.5 if speed >= 0 else -0.5))

        self.__switch_mode(STSServo.MOTOR_MODE)

        # Write the speed, then turn the torque on, so the servo drives at this speed and not one a move left
        self.__write_drive(self.DRIVE_ACCELERATION, value)
        self.__enable_if_disabled()

        if logging.level >= logging.LOG_INFO:
            if value == 0:
                print(self.__message_header() + "Stop driving")
            else:
                print(self.__message_header() + f"Driving at {speed}")

    def stop(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot stop when broadcasting")

        if self.__mode == STSServo.MOTOR_MODE:
            self.__write_drive(0, 0)    # With no ramp, so it stops at once

            if logging.level >= logging.LOG_INFO:
                print(self.__message_header() + "Stop driving")
        else:
            # Make the goal the present position, at top speed
            position = self.__read(ADDR_PRESENT_POSITION, "H")
            if position is None:
                raise RuntimeError(self.__message_header() + "Gave an invalid reply")
            self.__write_goal(from_sign_magnitude(position, SIGN_BIT))

            if logging.level >= logging.LOG_INFO:
                print(self.__message_header() + "Stop moving")

    def is_moving(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read whether moving when broadcasting")

        received = self.__read(ADDR_MOVING, "B")
        if received is None:
            return None

        return received != 0

    # Sensing
    def read_angle(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the angle when broadcasting")

        received = self.__read(ADDR_PRESENT_POSITION, "H")
        if received is None:
            return None

        return self.__position_to_angle(from_sign_magnitude(received, SIGN_BIT))

    def read_speed(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the speed when broadcasting")

        received = self.__read(ADDR_PRESENT_POSITION + 2, "H")
        if received is None:
            return None

        return from_sign_magnitude(received, SIGN_BIT) * self.DEGREES_PER_POSITION

    def read_load(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the load when broadcasting")

        received = self.__read(ADDR_PRESENT_POSITION + 4, "H")
        if received is None:
            return None

        return from_sign_magnitude(received, LOAD_SIGN_BIT) / 1000

    def read_current_raw(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the current when broadcasting")

        received = self.__read(ADDR_PRESENT_CURRENT, "H")
        if received is None:
            return None

        return from_sign_magnitude(received, SIGN_BIT)

    def read_voltage(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the voltage when broadcasting")

        received = self.__read(ADDR_PRESENT_POSITION + 6, "B")
        if received is None:
            return None

        return received * VOLTS_PER_UNIT

    def read_temperature(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the temperature when broadcasting")

        return self.__read(ADDR_PRESENT_POSITION + 7, "B")

    # Fault Status
    def read_status(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the status when broadcasting")

        return self.__read(ADDR_STATUS, "B")

    # Angle Settings
    def angle_offset(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the angle offset when broadcasting")

        received = self.__read(ADDR_STS_OFFSET, "H")
        if received is None:
            return None

        return from_sign_magnitude(received, OFFSET_SIGN_BIT) * self.DEGREES_PER_POSITION

    def set_angle_offset(self, offset):
        raw = int((offset / self.DEGREES_PER_POSITION) + (0.5 if offset >= 0 else -0.5))
        raw = min(max(raw, -(OFFSET_SIGN_BIT - 1)), OFFSET_SIGN_BIT - 1)
        self.__write_eeprom(ADDR_STS_OFFSET, "H", to_sign_magnitude(raw, OFFSET_SIGN_BIT))

    # Limit Settings
    def angle_limits(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the angle limits when broadcasting")

        received = self.__read(ADDR_MIN_ANGLE_LIMIT, "HH")
        if received is None:
            return (None, None)

        return self.__position_to_angle(received[0]), self.__position_to_angle(received[1])

    def voltage_limits(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the voltage limits when broadcasting")

        received = self.__read(ADDR_MAX_VOLTAGE, "BB")
        if received is None:
            return (None, None)

        return received[1] * VOLTS_PER_UNIT, received[0] * VOLTS_PER_UNIT

    def temperature_limit(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the temperature limit when broadcasting")

        return self.__read(ADDR_MAX_TEMPERATURE, "B")

    def set_angle_limits(self, lower, upper):
        lower_pos = self.__angle_to_position(lower)
        upper_pos = self.__angle_to_position(upper)
        lower_pos = min(lower_pos, upper_pos)

        self.__write_eeprom(ADDR_MIN_ANGLE_LIMIT, "HH", lower_pos, upper_pos)

    def set_voltage_limits(self, lower, upper):
        lower_raw = int((lower / VOLTS_PER_UNIT) + 0.5)
        upper_raw = int((upper / VOLTS_PER_UNIT) + 0.5)
        lower_raw = min(lower_raw, upper_raw)

        self.__write_eeprom(ADDR_MAX_VOLTAGE, "BB", upper_raw, lower_raw)

    def set_temperature_limit(self, limit):
        self.__write_eeprom(ADDR_MAX_TEMPERATURE, "B", int(limit))

    def __angle_to_position(self, angle):
        position = int((angle / self.DEGREES_PER_POSITION) + self.POSITION_CENTRE + 0.5)
        return min(max(position, 0), self.POSITION_MAX)

    def __position_to_angle(self, position):
        return (position - self.POSITION_CENTRE) * self.DEGREES_PER_POSITION

    # Hold at a position, at top speed
    def __write_goal(self, position):
        self.__write(ADDR_STS_ACCELERATION, "BHHH", 0, position, 0, 0)

    # Set the acceleration and the speed wheel mode drives at, as a signed number of steps per second
    def __write_drive(self, acceleration, value):
        self.__write(ADDR_STS_ACCELERATION, "B", acceleration)
        self.__write(ADDR_GOAL_SPEED, "H", to_sign_magnitude(value, SIGN_BIT))

    # Change the mode if it differs. The mode is in EEPROM, so the servo keeps it after power off, and each
    # change wears the EEPROM. A goal written before a change is not kept, so the torque goes off for it,
    # and the caller turns it on again once the goal for the new mode is written
    def __switch_mode(self, mode):
        if self.__id == self.BROADCAST_ID or self.__mode != mode:
            self.disable()
            self.__write_eeprom(ADDR_STS_MODE, "B", STS_MODE_WHEEL if mode == STSServo.MOTOR_MODE else STS_MODE_POSITION)
            if self.__id != self.BROADCAST_ID:
                self.__mode = mode

    def __enable_if_disabled(self):
        if self.__id == self.BROADCAST_ID or not self.__enabled:
            self.enable()

    # Write to EEPROM, unlocking it so the write is kept through a power cycle, then locking it again
    def __write_eeprom(self, address, fmt, *values):
        self.__write(self.ADDR_LOCK, "B", 0)
        self.__write(address, fmt, *values)
        if self.__id == self.BROADCAST_ID:
            sleep_ms(self.EEPROM_SAVE_MS)   # A broadcast gets no reply, so wait out the save before locking
        self.__write(self.ADDR_LOCK, "B", 1)

    # Read registers, returning the value or a tuple of values fmt gives, in the series' byte order. Returns
    # None if a reply came but none was valid, and raises TimeoutError if no attempt got a reply
    def __read(self, address, fmt):
        fmt = self.BYTE_ORDER + fmt
        length = struct.calcsize(fmt)
        any_reply = False
        for attempt in range(self.ATTEMPTS):
            self.__send(READ, struct.pack("BB", address, length))
            try:
                received = self.__receive(length)
            except TimeoutError:
                continue

            if received is not None and len(received[2]) == length:
                data = struct.unpack(fmt, received[2])
                if len(data) == 1:
                    return data[0]
                return data
            any_reply = True

        if any_reply:
            return None
        raise TimeoutError(f"Serial servo #{self.__id} did not reply within the expected time")

    def __write(self, address, fmt, *values):
        self.__send(WRITE, struct.pack("B", address) + struct.pack(self.BYTE_ORDER + fmt, *values))
        if self.__id != self.BROADCAST_ID:
            self.__check_response(self.__receive())

    def __check_response(self, response):
        # Check if the status reply to a write was invalid. The write was still sent, so this is not raised
        if response is None:
            return

        if response[1] != 0:
            raise ValueError(self.__message_header() + f"Reported error {response[1]:#04x} on a write")

    # Send a request, switching to receive its reply unless broadcasting, as broadcasts get none
    def __send(self, instruction, parameters=b""):
        if self.__id == self.BROADCAST_ID:
            send_packet(self.__uart, self.__id, self.__duplexer, instruction, parameters)
        else:
            send_request(self.__uart, self.__id, self.__duplexer, instruction, parameters)

    # Receive a reply carrying parameter_count bytes, which a ping and a write's status do not
    def __receive(self, parameter_count=0):
        return receive_packet(self.__uart, self.__id, self.__duplexer, self.__timeout, parameter_count + 2)

    def __message_header(self):
        return f"[Servo{self.__id}] "


# SCS servos replace the methods and settings that differ from STS. MicroPython does not mangle double
# underscore names, so the replaced private methods are the ones STSServo's own methods call
class SCSServo(STSServo):
    BYTE_ORDER = ">"
    ADDR_LOCK = ADDR_SCS_LOCK
    POSITION_CENTRE = 512
    POSITION_MAX = 1023
    DEGREES_PER_POSITION = 300 / 1024   # An SC09's range, which other SCS servos may not share
    PWM_MAX = 1000                      # The PWM at drive_at(1.0)
    GOAL_TIME_MAX = 9999                # The longest timed move in ms

    def __init__(self, id, uart, duplexer, timeout=STSServo.DEFAULT_READ_TIMEOUT):
        # The angle limits to restore when leaving wheel mode, which zeroes them. The factory's, until read
        self.__position_limits = (20, 1003)

        super().__init__(id, uart, duplexer, timeout)

        # Check if the servo is in position mode, so its angle limits are its own and not wheel mode's zeroes
        if self.id != self.BROADCAST_ID and self.mode() == STSServo.SERVO_MODE:
            limits = self.__read(ADDR_MIN_ANGLE_LIMIT, "HH")
            if limits is not None:
                self.__position_limits = limits

    def mode(self):
        if self.id == self.BROADCAST_ID:
            raise ValueError("cannot read the mode when broadcasting")

        received = self.__read(ADDR_MIN_ANGLE_LIMIT, "HH")
        if received is None:
            return None

        return STSServo.MOTOR_MODE if received == (0, 0) else STSServo.SERVO_MODE

    def move_to(self, angle, duration):
        ms = int(1000.0 * duration + 0.5)
        if ms < 0 or ms > self.GOAL_TIME_MAX:
            raise ValueError(f"duration out of range. Expected 0.0s to {self.GOAL_TIME_MAX / 1000}s")

        position = self.__angle_to_position(angle)
        self.__switch_mode(STSServo.SERVO_MODE)

        # Write the goal position and time, then turn the torque on. The servo only keeps to the time when
        # the goal speed is 0
        self.__write(ADDR_GOAL_POSITION, "HHH", position, ms, 0)
        self.__enable_if_disabled()

        if logging.level >= logging.LOG_INFO:
            print(self.__message_header() + f"Moving to {self.__position_to_angle(position)}° in {ms / 1000}s")

    def drive_at(self, speed):
        speed = min(max(speed, -1.0), 1.0)
        value = int(speed * self.PWM_MAX + (0.5 if speed >= 0 else -0.5))

        self.__switch_mode(STSServo.MOTOR_MODE)
        self.__write_drive(0, value)
        self.__enable_if_disabled()

        if logging.level >= logging.LOG_INFO:
            if value == 0:
                print(self.__message_header() + "Stop driving")
            else:
                print(self.__message_header() + f"Driving at {speed}")

    def angle_offset(self):
        raise NotImplementedError("SCS servos have no angle offset")

    def set_angle_offset(self, offset):
        raise NotImplementedError("SCS servos have no angle offset")

    def set_angle_limits(self, lower, upper):
        super().set_angle_limits(lower, upper)
        lower_pos = self.__angle_to_position(lower)
        upper_pos = self.__angle_to_position(upper)
        self.__position_limits = (min(lower_pos, upper_pos), upper_pos)

        # New limits also leave wheel mode, so the next move or drive sets the mode again
        if self.id != self.BROADCAST_ID:
            self.__mode = None

    # Hold at a position, at top speed
    def __write_goal(self, position):
        self.__write(ADDR_GOAL_POSITION, "HHH", position, 0, 0)

    # Wheel mode is open loop, so the goal time register takes a PWM, with its sign at bit 10. An SC09 turns
    # towards lower positions with the sign bit clear, so the PWM is negated for a positive value to raise the
    # angle, as the other series do. SCS servos have no acceleration, so acceleration= is unused
    def __write_drive(self, acceleration, value):
        self.__write(ADDR_GOAL_TIME, "H", to_sign_magnitude(-value, LOAD_SIGN_BIT))

    # Change the mode if it differs, with the torque off as STSServo does. Wheel mode is both angle limits
    # at 0, and position mode their remembered values. The limits are in EEPROM, so the servo keeps them
    # after power off, and each change wears the EEPROM
    def __switch_mode(self, mode):
        if self.id == self.BROADCAST_ID or self.__mode != mode:
            self.disable()
            limits = (0, 0) if mode == STSServo.MOTOR_MODE else self.__position_limits
            self.__write_eeprom(ADDR_MIN_ANGLE_LIMIT, "HH", *limits)
            if self.id != self.BROADCAST_ID:
                self.__mode = mode


class STSServoBroadcaster:
    SERVO_CLASS = STSServo      # The class whose broadcast ID the commands go through. SCSServoBroadcaster replaces it

    def __init__(self, uart, duplexer, timeout=STSServo.DEFAULT_READ_TIMEOUT):
        self.__servo = self.SERVO_CLASS(self.SERVO_CLASS.BROADCAST_ID, uart, duplexer, timeout)

    # Power Control
    def enable_all(self):
        self.__servo.enable()

    def disable_all(self):
        self.__servo.disable()

    # Movement Control
    def drive_all_at(self, speed):
        self.__servo.drive_at(speed)


# SCS servos take a move's duration rather than a speed, so unlike STS servos they can all be moved by one
# broadcast. MicroPython does not mangle double underscore names, so __servo is the one the base class creates
class SCSServoBroadcaster(STSServoBroadcaster):
    SERVO_CLASS = SCSServo

    # Movement Control
    def move_all_to(self, angle, duration):
        self.__servo.move_to(angle, duration)
