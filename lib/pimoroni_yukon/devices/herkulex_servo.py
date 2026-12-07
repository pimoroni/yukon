# SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
#
# SPDX-License-Identifier: MIT

"""
Classes and functions for controlling HerkuleX servos (tested on the DRS-0101) via Yukon's Serial Bus
Servo module. HerkuleX servos are full duplex, so they connect to the module's 4-pin header through a
cable that crosses the TXD and RXD wires.
"""

import struct
from pimoroni_yukon.timing import ticks_add, ticks_diff, ticks_ms
from pimoroni_yukon.errors import TimeoutError
import pimoroni_yukon.logging as logging


# HerkuleX Protocol
FRAME_HEADER = 0xFF
FRAME_HEADER_LENGTH = 7     # Two header bytes, then size, ID, command and two checksums
REPLY_FLAG = 0x40           # Added to a request's command to give its reply's command
BAUD_RATE = 115200

EEP_WRITE = 0x01
EEP_READ = 0x02
RAM_WRITE = 0x03
RAM_READ = 0x04
I_JOG = 0x05
STAT = 0x07

# RAM registers. Those up to RAM_CALIBRATION_DIFFERENCE are loaded at power on from the EEP register
# EEP_OFFSET higher, so a setting is written to both to apply it now and keep it
EEP_OFFSET = 6
RAM_ID = 0
RAM_ALARM_LED_POLICY = 2
RAM_TORQUE_POLICY = 3
RAM_MIN_VOLTAGE = 6
RAM_MAX_VOLTAGE = 7
RAM_MIN_POSITION = 20
RAM_MAX_POSITION = 22
RAM_CALIBRATION_DIFFERENCE = 47
RAM_STATUS_ERROR = 48
RAM_TORQUE_CONTROL = 52
RAM_LED_CONTROL = 53
RAM_VOLTAGE = 54
RAM_TEMPERATURE = 55
RAM_CONTROL_MODE = 56
RAM_CALIBRATED_POSITION = 58
RAM_DIFFERENTIAL_POSITION = 62

TORQUE_FREE = 0x00
TORQUE_BRAKE = 0x40
TORQUE_ON = 0x60

# The SET byte of an I_JOG
SET_STOP = 0x01
SET_TURN_MODE = 0x02
SET_LED_SHIFT = 2

JOG_REVERSE = 0x4000        # The sign bit of a speed in turn mode

POSITION_CENTRE = 512
POSITION_MAX = 1023
POSITION_MASK = 0x03FF      # The calibrated position's 10 bits. The servo has been seen to set bits above them
DEGREES_PER_POSITION = 0.325
VOLTS_PER_UNIT = 0.074
TICK_TIME = 0.0112          # Seconds per unit of an I_JOG's play time, and per differential position sample
SPEED_MAX = 1023


def checksums(size, id, command, data):
    # [From the HerkuleX manual]
    # Checksum1 = (PacketSize ^ pID ^ CMD ^ Data[0] ^ ... ^ Data[n]) & 0xFE
    # Checksum2 = (~Checksum1) & 0xFE
    value = size ^ id ^ command
    for byte in data:
        value ^= byte

    checksum1 = value & 0xFE
    return checksum1, (~checksum1) & 0xFE


def send(id, uart, duplexer, command, data=b""):
    size = FRAME_HEADER_LENGTH + len(data)
    checksum1, checksum2 = checksums(size, id, command, data)

    buffer = bytearray((FRAME_HEADER, FRAME_HEADER, size, id, command, checksum1, checksum2))
    buffer.extend(data)

    # Drive the data line from TX with the RX buffer off. Replies come back on the 4-pin header's own wire
    duplexer.send_on_data()

    # Clear out the receive buffer of anything not in reply to this request
    while uart.any():
        uart.read()

    uart.write(buffer)


def find_frame(buffer, id, command):
    # Return the data of the first reply in buffer from servo id to command, or None if there is no
    # whole one. Each byte is tried as the start, so a stray byte or a bad frame does not hide a good one
    for start in range(len(buffer) - FRAME_HEADER_LENGTH + 1):
        if buffer[start] != FRAME_HEADER or buffer[start + 1] != FRAME_HEADER:
            continue

        size = buffer[start + 2]
        if size < FRAME_HEADER_LENGTH or start + size > len(buffer):
            continue

        frame_id, frame_command, checksum1, checksum2 = buffer[start + 3:start + FRAME_HEADER_LENGTH]
        if frame_id != id or frame_command != command | REPLY_FLAG:
            continue

        data = buffer[start + FRAME_HEADER_LENGTH:start + size]
        if (checksum1, checksum2) == checksums(size, frame_id, frame_command, data):
            return data

    return None


def receive(id, uart, timeout, command):
    # Calculate how long to wait for data
    ms = int(1000.0 * timeout + 0.5)
    end_ms = ticks_add(ticks_ms(), ms)

    # Gather bytes until they hold a valid reply, or the timeout is reached
    buffer = b""
    while ticks_diff(end_ms, ticks_ms()) > 0:
        count = uart.any()
        if count > 0:
            buffer += uart.read(count)
            data = find_frame(buffer, id, command)
            if data is not None:
                return data

    # Did nothing arrive at all?
    if len(buffer) == 0:
        raise TimeoutError(f"Serial servo #{id} did not reply within the expected time")

    return None


class HerkuleXServo:
    SERVO_MODE = 0
    MOTOR_MODE = 1
    DEFAULT_READ_TIMEOUT = 0.1

    # Faults, for read_status() and configure_faults()
    OVER_VOLTAGE = 0x01
    OUTSIDE_ANGLE_LIMITS = 0x02
    OVER_TEMPERATURE = 0x04
    INVALID_PACKET = 0x08
    OVER_LOADED = 0x10
    DRIVER_FAULT = 0x20
    EEP_DISTORTED = 0x40

    # LED colours, for set_led(). Combine them for other colours
    LED_GREEN = 0x01
    LED_BLUE = 0x02
    LED_RED = 0x04

    FACTORY_ID = 0xFD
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

        # The LED colour, which every I_JOG also sets
        self.__led = 0

        # The raw angle offset last tried, for save_angle_offset()
        self.__offset = 0

        self.__mode = None
        if self.__id != self.BROADCAST_ID:
            if logging.level >= logging.LOG_INFO:
                print(f"> Searching for Serial Servo #{self.__id} ... ", end="")

            self.verify_id()

            logging.info("found")

            self.__mode = self.mode()
            self.__led = self.led()
            self.__offset = self.__read(RAM_READ, RAM_CALIBRATION_DIFFERENCE, "b") or 0

    @property
    def id(self):
        return self.__id

    @staticmethod
    def detect(id, uart, duplexer, timeout=DEFAULT_READ_TIMEOUT):
        if id == HerkuleXServo.BROADCAST_ID:
            raise ValueError("cannot detect using the broadcast ID")

        send(id, uart, duplexer, STAT)
        try:
            received = receive(id, uart, timeout, STAT)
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

        self.__send(STAT)
        try:
            received = self.__receive(STAT)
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

        self.__write_setting(RAM_ID, "B", new_id)
        self.__id = new_id

        self.verify_id()

        logging.info("success")

    # Power Control
    def enable(self):
        self.__write(RAM_WRITE, RAM_TORQUE_CONTROL, "B", TORQUE_ON)

    def disable(self):
        self.__write(RAM_WRITE, RAM_TORQUE_CONTROL, "B", TORQUE_FREE)

    def brake(self):
        self.__write(RAM_WRITE, RAM_TORQUE_CONTROL, "B", TORQUE_BRAKE)

    def is_enabled(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the enabled state when broadcasting")

        return self.__read(RAM_READ, RAM_TORQUE_CONTROL, "B") == TORQUE_ON

    # Movement Control
    def mode(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the mode when broadcasting")

        received = self.__read(RAM_READ, RAM_CONTROL_MODE, "B")
        if received is None:
            return None

        return HerkuleXServo.MOTOR_MODE if received == 1 else HerkuleXServo.SERVO_MODE

    def move_to(self, angle, duration):
        position = int((angle / DEGREES_PER_POSITION) + POSITION_CENTRE + 0.5)
        position = min(max(position, 0), POSITION_MAX)

        play_time = int((duration / TICK_TIME) + 0.5)
        if play_time < 0 or play_time > 255:
            raise ValueError(f"duration out of range. Expected 0.0s to {255 * TICK_TIME:.3f}s")

        self.__jog(position, 0, play_time, HerkuleXServo.SERVO_MODE)

        if logging.level >= logging.LOG_INFO:
            print(self.__message_header() + f"Moving to {(position - POSITION_CENTRE) * DEGREES_PER_POSITION}° in {play_time * TICK_TIME}s")

    def drive_at(self, speed):
        value = int(abs(speed) * SPEED_MAX)
        value = min(value, SPEED_MAX)
        jog = value | JOG_REVERSE if speed < 0 else value

        self.__jog(jog, SET_TURN_MODE, 0, HerkuleXServo.MOTOR_MODE)

        if logging.level >= logging.LOG_INFO:
            if value == 0:
                print(self.__message_header() + "Stop driving")
            else:
                print(self.__message_header() + f"Driving at {-value / SPEED_MAX if speed < 0 else value / SPEED_MAX}")

    def stop(self):
        if self.__mode == HerkuleXServo.MOTOR_MODE:
            self.drive_at(0.0)
        else:
            self.__jog(0, SET_STOP, 0, HerkuleXServo.SERVO_MODE)
            if logging.level >= logging.LOG_INFO:
                print(self.__message_header() + "Stop moving")

    # LED Control
    def led(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the LED state when broadcasting")

        return self.__read(RAM_READ, RAM_LED_CONTROL, "B")

    def set_led(self, colour):
        self.__led = colour & (HerkuleXServo.LED_GREEN | HerkuleXServo.LED_BLUE | HerkuleXServo.LED_RED)
        self.__write(RAM_WRITE, RAM_LED_CONTROL, "B", self.__led)

    # Sensing
    def read_angle(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the angle when broadcasting")

        received = self.__read(RAM_READ, RAM_CALIBRATED_POSITION, "H")
        if received is None:
            return None

        return ((received & POSITION_MASK) - POSITION_CENTRE) * DEGREES_PER_POSITION

    def read_speed(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the speed when broadcasting")

        received = self.__read(RAM_READ, RAM_DIFFERENTIAL_POSITION, "h")
        if received is None:
            return None

        return received * DEGREES_PER_POSITION / TICK_TIME

    def read_voltage(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the voltage when broadcasting")

        received = self.__read(RAM_READ, RAM_VOLTAGE, "B")
        if received is None:
            return None

        return received * VOLTS_PER_UNIT

    def read_temperature_raw(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the temperature when broadcasting")

        return self.__read(RAM_READ, RAM_TEMPERATURE, "B")

    # Fault Status
    def read_status(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the status when broadcasting")

        return self.__read(RAM_READ, RAM_STATUS_ERROR, "B")

    def clear_faults(self):
        self.__write(RAM_WRITE, RAM_STATUS_ERROR, "BB", 0, 0)

    # Angle Settings
    def angle_offset(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the angle offset when broadcasting")

        received = self.__read(RAM_READ, RAM_CALIBRATION_DIFFERENCE, "b")
        if received is None:
            return None

        return received * DEGREES_PER_POSITION

    def try_angle_offset(self, offset):
        self.__offset = self.__offset_to_raw(offset)
        self.__write(RAM_WRITE, RAM_CALIBRATION_DIFFERENCE, "b", self.__offset)

    def save_angle_offset(self):
        self.__write(EEP_WRITE, RAM_CALIBRATION_DIFFERENCE + EEP_OFFSET, "b", self.__offset)

    # Limit Settings
    def angle_limits(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the angle limits when broadcasting")

        received = self.__read(RAM_READ, RAM_MIN_POSITION, "HH")
        if received is None:
            return (None, None)

        lower_limit = (received[0] - POSITION_CENTRE) * DEGREES_PER_POSITION
        upper_limit = (received[1] - POSITION_CENTRE) * DEGREES_PER_POSITION
        return lower_limit, upper_limit

    def voltage_limits(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the voltage limits when broadcasting")

        received = self.__read(RAM_READ, RAM_MIN_VOLTAGE, "BB")
        if received is None:
            return (None, None)

        return received[0] * VOLTS_PER_UNIT, received[1] * VOLTS_PER_UNIT

    def set_angle_limits(self, lower, upper):
        lower_pos = int((lower / DEGREES_PER_POSITION) + POSITION_CENTRE + 0.5)
        lower_pos = max(lower_pos, 0)
        upper_pos = int((upper / DEGREES_PER_POSITION) + POSITION_CENTRE + 0.5)
        upper_pos = min(max(upper_pos, 0), POSITION_MAX)
        lower_pos = min(lower_pos, upper_pos)

        self.__write_setting(RAM_MIN_POSITION, "HH", lower_pos, upper_pos)

    def set_voltage_limits(self, lower, upper):
        lower_raw = int((lower / VOLTS_PER_UNIT) + 0.5)
        lower_raw = max(lower_raw, 0)
        upper_raw = int((upper / VOLTS_PER_UNIT) + 0.5)
        upper_raw = min(max(upper_raw, 0), 254)
        lower_raw = min(lower_raw, upper_raw)

        self.__write_setting(RAM_MIN_VOLTAGE, "BB", lower_raw, upper_raw)

    # Fault Settings
    def fault_config(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the fault configuration when broadcasting")

        return self.__read(RAM_READ, RAM_ALARM_LED_POLICY, "BB")

    def configure_faults(self, led_faults, shutdown_faults):
        led_faults &= 0x7F
        shutdown_faults &= 0x7F
        self.__write_setting(RAM_ALARM_LED_POLICY, "BB", led_faults, shutdown_faults)

    # Send an I_JOG in the given mode, turning the torque on first since the servo ignores one otherwise
    def __jog(self, jog, flags, play_time, mode):
        set_byte = flags | (self.__led << SET_LED_SHIFT)
        data = struct.pack("<HBBB", jog, set_byte, self.__id, play_time)

        # Check if the servo may need to change mode. It only does so from an I_JOG while its torque is off,
        # and does not then act on that I_JOG, so the I_JOG is sent again once the torque is on
        if self.__id == self.BROADCAST_ID or self.__mode != mode:
            self.disable()
            self.__send(I_JOG, data)

        self.enable()
        self.__send(I_JOG, data)

        if self.__id != self.BROADCAST_ID:
            self.__mode = mode

    @staticmethod
    def __offset_to_raw(offset):
        raw = int((offset / DEGREES_PER_POSITION) + (0.5 if offset >= 0 else -0.5))
        return min(max(raw, -128), 127)

    # Read registers, returning the value or a tuple of values fmt gives, or None for an invalid reply
    def __read(self, command, address, fmt):
        length = struct.calcsize("<" + fmt)
        self.__send(command, bytes((address, length)))
        received = self.__receive(command)

        # Check if the reply is the address, the length, the registers, then the two status bytes
        if received is None or len(received) != length + 4 or received[0] != address or received[1] != length:
            return None

        data = struct.unpack("<" + fmt, received[2:2 + length])
        if len(fmt) == 1:
            return data[0]
        return data

    def __write(self, command, address, fmt, *values):
        length = struct.calcsize("<" + fmt)
        self.__send(command, struct.pack("<BB" + fmt, address, length, *values))

    # Write a setting to RAM to apply it now, and to EEP to keep it after power off
    def __write_setting(self, address, fmt, *values):
        self.__write(EEP_WRITE, address + EEP_OFFSET, fmt, *values)
        self.__write(RAM_WRITE, address, fmt, *values)

    def __send(self, command, data=b""):
        send(self.__id, self.__uart, self.__duplexer, command, data)

    def __receive(self, command):
        return receive(self.__id, self.__uart, self.__timeout, command)

    def __message_header(self):
        return f"[Servo{self.__id}] "


class HerkuleXServoBroadcaster:

    def __init__(self, uart, duplexer, timeout=HerkuleXServo.DEFAULT_READ_TIMEOUT):
        self.__servo = HerkuleXServo(HerkuleXServo.BROADCAST_ID, uart, duplexer, timeout)

    # Power Control
    def enable_all(self):
        self.__servo.enable()

    def disable_all(self):
        self.__servo.disable()

    def brake_all(self):
        self.__servo.brake()

    # Movement Control
    def move_all_to(self, angle, duration):
        self.__servo.move_to(angle, duration)

    def drive_all_at(self, speed):
        self.__servo.drive_at(speed)

    # LED Control
    def set_all_leds(self, colour):
        self.__servo.set_led(colour)

    # Fault Status
    def clear_all_faults(self):
        self.__servo.clear_faults()

    # Angle Settings
    def try_all_angle_offsets(self, offset):
        self.__servo.try_angle_offset(offset)

    def save_all_angle_offsets(self):
        self.__servo.save_angle_offset()

    # Limit Settings
    def set_all_angle_limits(self, lower, upper):
        self.__servo.set_angle_limits(lower, upper)

    def set_all_voltage_limits(self, lower, upper):
        self.__servo.set_voltage_limits(lower, upper)

    # Fault Settings
    def configure_all_faults(self, led_faults, shutdown_faults):
        self.__servo.configure_faults(led_faults, shutdown_faults)
