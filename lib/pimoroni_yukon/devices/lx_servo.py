# SPDX-FileCopyrightText: 2023 Christopher Parrott for Pimoroni Ltd
#
# SPDX-License-Identifier: MIT

import time
import struct
from machine import Pin
from pimoroni_yukon.timing import ticks_add, ticks_diff, ticks_ms
from pimoroni_yukon.errors import TimeoutError
import pimoroni_yukon.logging as logging
from ucollections import namedtuple

"""
Classes and functions for controlling LewanSoul/HiWonder
LX servos (tested on LX-16A and LX-224HV) via Yukon's
Serial Bus Servo module.
"""


Command = namedtuple("Command", ("value", "length"))

# LX Servo Protocol
FRAME_HEADER = 0x55
FRAME_HEADER_LENGTH = 3
FRAME_LENGTH_INDEX = 3
FRAME_MAX_LENGTH = 7        # The largest length byte of any reply, such as SERVO_MOVE_TIME_READ's
FRAME_GAP_US = 1000         # How long a reply can pause between bytes before it is taken to have ended
REPLY_GAP_US = 100          # How long the bus stays quiet after a reply. A servo can miss a request sent sooner
BAUD_RATE = 115200

SERVO_MOVE_TIME_WRITE = Command(1, 7)
SERVO_MOVE_TIME_READ = Command(2, 3)
SERVO_MOVE_TIME_WAIT_WRITE = Command(7, 7)
# SERVO_MOVE_TIME_WAIT_READ = Command(8, 3)  # Does not appear to be implemented on the LX-16A
SERVO_MOVE_START = Command(11, 3)
SERVO_MOVE_STOP = Command(12, 3)
SERVO_ID_WRITE = Command(13, 4)
SERVO_ID_READ = Command(14, 3)
SERVO_ANGLE_OFFSET_ADJUST = Command(17, 4)
SERVO_ANGLE_OFFSET_WRITE = Command(18, 3)
SERVO_ANGLE_OFFSET_READ = Command(19, 3)
SERVO_ANGLE_LIMIT_WRITE = Command(20, 7)
SERVO_ANGLE_LIMIT_READ = Command(21, 3)
SERVO_VIN_LIMIT_WRITE = Command(22, 7)
SERVO_VIN_LIMIT_READ = Command(23, 3)
SERVO_TEMP_MAX_LIMIT_WRITE = Command(24, 4)
SERVO_TEMP_MAX_LIMIT_READ = Command(25, 3)
SERVO_TEMP_READ = Command(26, 3)
SERVO_VIN_READ = Command(27, 3)
SERVO_POS_READ = Command(28, 3)
SERVO_OR_MOTOR_MODE_WRITE = Command(29, 7)
SERVO_OR_MOTOR_MODE_READ = Command(30, 3)
SERVO_LOAD_OR_UNLOAD_WRITE = Command(31, 4)
SERVO_LOAD_OR_UNLOAD_READ = Command(32, 3)
SERVO_LED_CTRL_WRITE = Command(33, 4)
SERVO_LED_CTRL_READ = Command(34, 3)
SERVO_LED_ERROR_WRITE = Command(35, 4)
SERVO_LED_ERROR_READ = Command(36, 3)


def checksum(buffer):
    # [From the LX protocol datasheet]
    # The calculation method is as follows:
    #
    # Checksum = ~(ID + Length + Cmd + Prm1 + ... PrmN)
    #
    # If the numbers in the brackets are calculated and exceeded 255,
    # then take the lowest one byte, "~" means negation.
    checksum = 0
    length = buffer[FRAME_LENGTH_INDEX]
    last = length + 2
    for i in range(2, last):
        checksum += buffer[i]

    return (~checksum) & 0xFF


def make_frame(id, command, fmt="", *data):
    # Create a buffer of the correct length
    buffer = bytearray(FRAME_HEADER_LENGTH + command.length)

    # Populate the buffer with the required header values and command data
    struct.pack_into("<BBBBB" + fmt + "B", buffer, 0,  # fmt, buffer, offset
                     FRAME_HEADER,
                     FRAME_HEADER,
                     id,
                     command.length,
                     command.value,
                     *data,
                     0)  # where the checksum will go

    # Calculate the checksum and update the last byte of the buffer
    buffer[-1] = checksum(buffer)
    return buffer


def send(id, uart, duplexer, command, fmt="", *data):
    buffer = make_frame(id, command, fmt, *data)

    duplexer.send_on_data()    # Switch to sending data

    # Clear out the receive buffer since we are now in send mode
    while uart.any():
        uart.read()

    uart.write(buffer)          # Write out the buffer


def send_request(id, uart, duplexer, command, fmt="", *data):
    # Send a command the servo replies to, switching to receive the moment it has gone
    duplexer.send_then_receive(uart, make_frame(id, command, fmt, *data))


def wait_for_send(uart):
    # As of MicroPython 1.24 txdone now waits for all data to be transmitted:
    # https://github.com/micropython/micropython/commit/97af1001ae07c573bf432b9923dcdf78055a508c

    # Wait for all the data to be sent from the buffer.
    while not uart.txdone():
        pass


def __find_frame(buffer, id, payload_length):
    # Try each place in the buffer that a frame could start, oldest first
    start = 0
    while start + FRAME_LENGTH_INDEX < len(buffer):
        # Check if a header starts here, followed by a length that a reply can have
        length = buffer[start + FRAME_LENGTH_INDEX]
        if buffer[start] != FRAME_HEADER or buffer[start + 1] != FRAME_HEADER or length < 3 or length > FRAME_MAX_LENGTH:
            start += 1
            continue

        # Check if the rest of this frame is still to arrive
        end = start + length + 3
        if end > len(buffer):
            break

        # Check if the frame is intact, from the expected servo, and carries the expected amount of data
        frame = buffer[start:end]
        if checksum(frame) == frame[-1] and (id is None or frame[2] == id) and (payload_length is None or length - 3 == payload_length):
            return frame[5:-1], end

        start += 1

    # Return no payload, and how many bytes from the front of the buffer can never be part of one
    return None, start


def handle_receive(uart, id=None, payload_length=None, end_ms=None):
    rx_buffer = bytearray()
    last_us = time.ticks_us()
    while end_ms is None or ticks_diff(end_ms, ticks_ms()) > 0:
        # Check if any bytes are waiting, giving up once the bus has been quiet for longer than a reply can pause
        if uart.any() == 0:
            if time.ticks_diff(time.ticks_us(), last_us) > FRAME_GAP_US:
                break
            continue

        # Add the waiting bytes to the buffer, and look for a reply among them
        rx_buffer.extend(uart.read(uart.any()))
        last_us = time.ticks_us()
        payload, used = __find_frame(rx_buffer, id, payload_length)
        if payload is not None:
            return payload

        rx_buffer = rx_buffer[used:]

    return None


# Receive the reply to a command sent with send_request(), which has already switched to receive
def receive(id, uart, duplexer, timeout, fmt=""):
    # Calculate how long to wait for data
    ms = int(1000.0 * timeout + 0.5)
    end_ms = ticks_add(ticks_ms(), ms)

    # Wait for data to start coming in
    while uart.any() == 0:
        remaining_ms = ticks_diff(end_ms, ticks_ms())

        # Has the timeout been reached?
        if remaining_ms <= 0:
            duplexer.send_on_data()     # Switch back to send mode before throwing the error
            raise TimeoutError(f"Serial servo #{id} did not reply within the expected time")

    # Handle the received data, accepting only a reply from this servo with the data the format expects
    data_buffer = handle_receive(uart, id, struct.calcsize("<" + fmt), end_ms)

    # Was valid data received?
    data = None
    if data_buffer is not None:
        data = struct.unpack("<" + fmt, data_buffer)

        # If there is only one piece of data expected, extract it
        if len(fmt) == 1:
            data = data[0]

        time.sleep_us(REPLY_GAP_US)     # Hold the bus quiet after the reply's last byte, before any next request

    duplexer.send_on_data()             # Switch back to send mode
    return data


class LXServo:
    SERVO_MODE = 0
    MOTOR_MODE = 1
    DEFAULT_READ_TIMEOUT = 1.0

    OVER_TEMPERATURE = 0b001
    OVER_VOLTAGE = 0b010
    OVER_LOADED = 0b100

    BROADCAST_ID = 0xFE

    def __init__(self, id, uart, duplexer, timeout=DEFAULT_READ_TIMEOUT, debug_pin=None):
        if id < 0 or id > self.BROADCAST_ID:
            raise ValueError(f"id out of range. Expected 0 to {self.BROADCAST_ID}")

        if timeout <= 0:
            raise ValueError("timeout out or range. Expected greater than 0")

        self.__id = id
        self.__uart = uart
        self.__duplexer = duplexer
        self.__timeout = timeout

        self.__debug_pin = debug_pin
        if self.__debug_pin is not None:
            self.__debug_pin.init(Pin.OUT)

        if self.__id != self.BROADCAST_ID:
            if logging.level >= logging.LOG_INFO:
                print(f"> Searching for Serial Servo #{self.__id} ... ", end="")

            self.verify_id()

            logging.info("found")

            self.__mode = self.__read_mode_and_speed()[0]

    @property
    def id(self):
        return self.__id

    @staticmethod
    def detect(id, uart, duplexer, timeout=DEFAULT_READ_TIMEOUT):
        if id == LXServo.BROADCAST_ID:
            raise ValueError("cannot detect using the broadcast ID")

        send_request(id, uart, duplexer, SERVO_ID_READ)
        try:
            received = receive(id, uart, duplexer, timeout, "B")
        except TimeoutError:
            return False

        # Check if the reply was invalid, since receive() only accepts one carrying this ID
        if received is None:
            logging.warn(f"Serial Servo #{id} gave an invalid reply when asked for its ID")
            return False
        return True

    def verify_id(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot verify the ID when broadcasting")

        self.__request(SERVO_ID_READ)
        try:
            received = self.__receive("B")
            if received is None:
                raise RuntimeError(self.__message_header() + "Gave an invalid reply when asked for its ID")
        except TimeoutError:
            raise RuntimeError(self.__message_header() + "Cannot find servo") from None

    def change_id(self, new_id):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot change ID when broadcasting")

        if new_id < 0 or new_id >= self.BROADCAST_ID:
            raise ValueError(f"id out of range. Expected 0 to {self.BROADCAST_ID - 1}")

        if logging.level >= logging.LOG_INFO:
            print(self.__message_header() + f"Changing ID to {new_id} ... ", end="")

        self.__send(SERVO_ID_WRITE, "B", new_id)
        self.__id = new_id

        self.verify_id()

        logging.info("success")

    # Power Control
    def enable(self):
        self.__send(SERVO_LOAD_OR_UNLOAD_WRITE, "B", 1)

    def disable(self):
        self.__send(SERVO_LOAD_OR_UNLOAD_WRITE, "B", 0)

    def is_enabled(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the enabled state when broadcasting")

        self.__request(SERVO_LOAD_OR_UNLOAD_READ)
        return self.__receive("B") == 1

    # Movement Control
    def mode(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the mode when broadcasting")

        return self.__read_mode_and_speed()[0]

    def move_to(self, angle, duration):
        if self.__id == self.BROADCAST_ID or self.__mode != LXServo.SERVO_MODE:
            self.__switch_to_servo_mode()

        position = int(((angle / 90) * 360) + 500)
        position = min(max(position, 0), 1000)

        ms = int(1000.0 * duration + 0.5)
        if ms < 0 or ms > 30000:
            raise ValueError("duration out of range. Expected 0.0s to 30.0s")

        self.__send(SERVO_MOVE_TIME_WRITE, "HH", position, ms)

        if logging.level >= logging.LOG_INFO:
            print(self.__message_header() + f"Moving to {(position - 500) * 90 / 360}° in {duration}s")

    def queue_move(self, angle, duration):
        position = int(((angle / 90) * 360) + 500)
        position = min(max(position, 0), 1000)

        ms = int(1000.0 * duration + 0.5)
        if ms < 0 or ms > 30000:
            raise ValueError("duration out of range. Expected 0.0s to 30.0s")

        self.__send(SERVO_MOVE_TIME_WAIT_WRITE, "HH", position, ms)

        if logging.level >= logging.LOG_INFO:
            print(self.__message_header() + f"Queued movement to {(position - 500) * 90 / 360}° in {duration}s")

    def start_queued(self):
        if self.__id == self.BROADCAST_ID or self.__mode != LXServo.SERVO_MODE:
            self.__switch_to_servo_mode()

        self.__send(SERVO_MOVE_START)

    def drive_at(self, speed):
        value = int(speed * 1000)
        value = min(max(value, -1000), 1000)
        self.__send(SERVO_OR_MOTOR_MODE_WRITE, "BBh", LXServo.MOTOR_MODE, 0, value)

        if self.__id != self.BROADCAST_ID:
            self.__mode = LXServo.MOTOR_MODE

        if logging.level >= logging.LOG_INFO:
            if value == 0:
                print(self.__message_header() + "Stop driving")
            else:
                print(self.__message_header() + f"Driving at {value / 1000}")

    def last_move(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the last move when broadcasting")

        self.__request(SERVO_MOVE_TIME_READ)
        received = self.__receive("HH")
        if received is None:
            return (float("NAN"), float("NAN"))

        angle = ((received[0] - 500) / 360) * 90
        duration = received[1] / 1000.0
        return angle, duration

    def last_speed(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the last speed when broadcasting")

        return self.__read_mode_and_speed()[1]

    def stop(self):
        if self.__id == self.BROADCAST_ID:
            self.__send(SERVO_MOVE_STOP)
            if logging.level >= logging.LOG_INFO:
                print(self.__message_header() + "Stop moving")
            self.drive_at(0.0)
        else:
            if self.__mode == LXServo.SERVO_MODE:
                self.__send(SERVO_MOVE_STOP)
                if logging.level >= logging.LOG_INFO:
                    print(self.__message_header() + "Stop moving")
            else:
                self.drive_at(0.0)

    # LED Control
    def is_led_on(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the LED state when broadcasting")

        self.__request(SERVO_LED_CTRL_READ)
        return self.__receive("B") == 0  # LED state is inverted

    def set_led(self, value):
        self.__send(SERVO_LED_CTRL_WRITE, "B", 0 if value else 1)  # LED state is inverted

    # Sensing
    def read_angle(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the angle when broadcasting")

        self.__request(SERVO_POS_READ)
        received = self.__receive("h")  # Angle reports full 360 degree range as signed
        if received is None:
            return float("NAN")

        return ((received - 500) / 360) * 90

    def read_voltage(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the voltage when broadcasting")

        self.__request(SERVO_VIN_READ)
        received = self.__receive("H")
        if received is None:
            return float("NAN")

        return received / 1000

    def read_temperature(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the temperature when broadcasting")

        self.__request(SERVO_TEMP_READ)
        return self.__receive("B")

    # Angle Settings
    def angle_offset(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the angle offset when broadcasting")

        self.__request(SERVO_ANGLE_OFFSET_READ)
        received = self.__receive("b")
        if received is None:
            return float("NAN")

        return (received / 360) * 90

    def try_angle_offset(self, offset):
        int_offset = int((offset / 90) * 360)
        int_offset = min(max(int_offset, -125), 125)

        self.__send(SERVO_ANGLE_OFFSET_ADJUST, "b", int_offset)

    def save_angle_offset(self):
        self.__send(SERVO_ANGLE_OFFSET_WRITE)

    # Limit Settings
    def angle_limits(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the angle limits when broadcasting")

        self.__request(SERVO_ANGLE_LIMIT_READ)
        received = self.__receive("HH")
        if received is None:
            return (float("NAN"), float("NAN"))

        lower_limit = ((received[0] - 500) / 360) * 90
        upper_limit = ((received[1] - 500) / 360) * 90
        return lower_limit, upper_limit

    def voltage_limits(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the voltage limits when broadcasting")

        self.__request(SERVO_VIN_LIMIT_READ)
        received = self.__receive("HH")
        if received is None:
            return (float("NAN"), float("NAN"))

        lower_limit = received[0] / 1000
        upper_limit = received[1] / 1000
        return lower_limit, upper_limit

    def temperature_limit(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the temperature limit when broadcasting")

        self.__request(SERVO_TEMP_MAX_LIMIT_READ)
        return self.__receive("B")

    def set_angle_limits(self, lower, upper):
        lower_pos = int(((lower / 90) * 360) + 500)
        lower_pos = max(lower_pos, 0)
        upper_pos = int(((upper / 90) * 360) + 500)
        upper_pos = min(max(upper_pos, 0), 1000)
        lower_pos = min(lower_pos, upper_pos)

        self.__send(SERVO_ANGLE_LIMIT_WRITE, "HH", lower_pos, upper_pos)

    def set_voltage_limits(self, lower, upper):
        lower_mv = int(lower * 1000)
        lower_mv = max(lower_mv, 4500)
        upper_mv = int(upper * 1000)
        upper_mv = min(max(upper_mv, 4500), 14000)  # Servos from factor had 14V set
        lower_mv = min(lower_mv, upper_mv)

        self.__send(SERVO_VIN_LIMIT_WRITE, "HH", lower_mv, upper_mv)

    def set_temperature_limit(self, limit):
        limit = min(max(limit, 50), 100)
        self.__send(SERVO_TEMP_MAX_LIMIT_WRITE, "B", limit)

    # Fault Settings
    def fault_config(self):
        if self.__id == self.BROADCAST_ID:
            raise ValueError("cannot read the fault configuration when broadcasting")

        self.__request(SERVO_LED_ERROR_READ)
        return self.__receive("B")

    def configure_faults(self, conditions):
        conditions &= LXServo.OVER_TEMPERATURE | LXServo.OVER_VOLTAGE | LXServo.OVER_LOADED
        self.__send(SERVO_LED_ERROR_WRITE, "B", conditions)

    def __switch_to_servo_mode(self):
        self.__send(SERVO_OR_MOTOR_MODE_WRITE, "BBh", LXServo.SERVO_MODE, 0, 0)

        if self.__id != self.BROADCAST_ID:
            self.__mode = LXServo.SERVO_MODE

    def __read_mode_and_speed(self):
        self.__request(SERVO_OR_MOTOR_MODE_READ)
        received = self.__receive("BBh")
        if received is None:
            return (float("NAN"), float("NAN"))

        mode = LXServo.MOTOR_MODE if received[0] == 1 else LXServo.SERVO_MODE
        return mode, received[2] / 1000

    def __send(self, command, fmt="", *data):
        send(self.__id, self.__uart, self.__duplexer, command, fmt, *data)

    # Send a read command, switching to receive its reply before anything can allocate
    def __request(self, command):
        send_request(self.__id, self.__uart, self.__duplexer, command)

    def __receive(self, fmt=""):
        return receive(self.__id, self.__uart, self.__duplexer, self.__timeout, fmt)

    def __message_header(self):
        return f"[Servo{self.__id}] "


class LXServoBroadcaster:

    def __init__(self, uart, duplexer, timeout=LXServo.DEFAULT_READ_TIMEOUT, debug_pin=None):
        self.__servo = LXServo(LXServo.BROADCAST_ID, uart, duplexer, timeout, debug_pin)

    # Power Control
    def enable_all(self):
        self.__servo.enable()

    def disable_all(self):
        self.__servo.disable()

    # Movement Control
    def move_all_to(self, angle, duration):
        self.__servo.move_to(angle, duration)

    def queue_move_all(self, angle, duration):
        self.__servo.queue_move(angle, duration)

    def start_all_queued(self):
        self.__servo.start_queued()

    def drive_all_at(self, speed):
        self.__servo.drive_at(speed)

    def stop_all(self):
        self.__servo.stop()

    # LED Control
    def set_all_leds(self, value):
        self.__servo.set_led(value)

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

    def set_all_temperature_limits(self, upper):
        self.__servo.set_temperature_limit(upper)

    # Fault Settings
    def configure_all_faults(self, conditions):
        self.__servo.configure_faults(conditions)
