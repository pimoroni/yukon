// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// Classes for controlling Dynamixel X servos, tested on the XL330-M288-T, through Yukon's Serial Bus Servo
// module, which needs creating at BAUD_RATE. They use Dynamixel Protocol 2.0, and match the Python library's
// XServo and XServoBroadcaster. The AX servos, which use Protocol 1.0, are in dynamixel_servo.hpp.
//
// A read that gets no valid reply returns std::nullopt, both where the Python library raises a
// TimeoutError and where it returns None. A write to a single servo waits for its status reply and
// returns false where the Python library raises, for no reply or a reported error. Incorrect use, such
// as a read through the broadcast ID, stops the program with panic().

#pragma once

#include <optional>
#include "hardware/uart.h"
#include "../modules/serial_servo.hpp"

namespace pimoroni {

  class XServo {
  public:
    // The rate X servos communicate at by default, for creating the SerialServoModule
    static constexpr uint BAUD_RATE = 57600;

    static constexpr uint8_t SERVO_MODE = 0;
    static constexpr uint8_t MOTOR_MODE = 1;
    static constexpr float DEFAULT_READ_TIMEOUT = 0.05f;    // In seconds

    // Hardware errors, for read_status()
    static constexpr uint8_t OVER_VOLTAGE = 0x01;
    static constexpr uint8_t OVER_TEMPERATURE = 0x04;
    static constexpr uint8_t ENCODER_FAULT = 0x08;
    static constexpr uint8_t ELECTRICAL_SHOCK = 0x10;
    static constexpr uint8_t OVER_LOADED = 0x20;

    static constexpr uint8_t FACTORY_ID = 1;

    // The ID that every servo on the bus acts on, and none replies to
    static constexpr uint8_t BROADCAST_ID = 0xFE;

    // A lower and upper limit, in degrees or volts
    struct Limits {
      float lower;
      float upper;
    };

  private:
    // Instructions
    static constexpr uint8_t PING = 0x01;
    static constexpr uint8_t READ = 0x02;
    static constexpr uint8_t WRITE = 0x03;
    static constexpr uint8_t REBOOT = 0x08;
    static constexpr uint8_t STATUS = 0x55;                 // The instruction of a reply

    // Control table. Those before ADDR_TORQUE_ENABLE are in EEPROM, which the servo only writes with its
    // torque off.
    static constexpr uint16_t ADDR_MODEL_NUMBER = 0;
    static constexpr uint16_t ADDR_ID = 7;
    static constexpr uint16_t ADDR_DRIVE_MODE = 10;
    static constexpr uint16_t ADDR_OPERATING_MODE = 11;
    static constexpr uint16_t ADDR_HOMING_OFFSET = 20;
    static constexpr uint16_t ADDR_TEMPERATURE_LIMIT = 31;
    static constexpr uint16_t ADDR_MAX_VOLTAGE_LIMIT = 32;  // Then the min voltage limit
    static constexpr uint16_t ADDR_VELOCITY_LIMIT = 44;
    static constexpr uint16_t ADDR_MAX_POSITION_LIMIT = 48; // Then the min position limit
    static constexpr uint16_t ADDR_TORQUE_ENABLE = 64;
    static constexpr uint16_t ADDR_LED = 65;
    static constexpr uint16_t ADDR_HARDWARE_ERROR_STATUS = 70;
    static constexpr uint16_t ADDR_GOAL_VELOCITY = 104;
    static constexpr uint16_t ADDR_PROFILE_ACCELERATION = 108;  // Then the profile velocity
    static constexpr uint16_t ADDR_GOAL_POSITION = 116;
    static constexpr uint16_t ADDR_PRESENT_CURRENT = 126;
    static constexpr uint16_t ADDR_PRESENT_VELOCITY = 128;
    static constexpr uint16_t ADDR_PRESENT_POSITION = 132;
    static constexpr uint16_t ADDR_PRESENT_INPUT_VOLTAGE = 144;
    static constexpr uint16_t ADDR_PRESENT_TEMPERATURE = 146;

    static constexpr uint8_t OPERATING_VELOCITY = 1;
    static constexpr uint8_t OPERATING_POSITION = 3;
    static constexpr uint8_t DRIVE_TIME_BASED_PROFILE = 0x04;   // The Drive Mode bit that makes the profile registers times in ms

    static constexpr int POSITION_CENTRE = 2048;
    static constexpr int POSITION_MAX = 4095;
    static constexpr float DEGREES_PER_POSITION = 360.0f / 4096.0f;
    static constexpr float DEGREES_PER_SECOND_PER_VELOCITY = 0.229f * 6.0f;   // A velocity unit is 0.229 rpm
    static constexpr float VOLTS_PER_UNIT = 0.1f;
    static constexpr int PROFILE_TIME_MAX = 32737;              // The longest time-based profile in ms

    static constexpr uint HEADER_LENGTH = 7;                    // Three header bytes, a reserved zero, the ID and two length bytes
    static constexpr uint MAX_PARAMS = 10;                      // A write's address and eight bytes of data, the most sent here
    static constexpr uint MAX_DATA = 8;                         // The most data any read here asks for
    static constexpr uint MAX_PACKET_SIZE = HEADER_LENGTH + 1 + (MAX_PARAMS * 3) / 2 + 2;  // Allowing for byte stuffing

    // How long the bus stays quiet after a reply before the next request can be sent. LX-16As missed
    // requests sent straight after a reply, and this keeps the same gap for X servos.
    static constexpr uint32_t REPLY_QUIET_US = 100;

    // The outcome of waiting for a reply
    enum class Reply : uint8_t {
      VALID,
      NONE,       // Nothing arrived before the timeout
      INVALID     // Something arrived, but not a valid reply from the expected servo
    };

    // A servo's status reply. data holds the read data, if any.
    struct Status {
      uint8_t error;
      uint8_t size;
      uint8_t data[MAX_DATA];
    };

    uint8_t servo_id;
    uart_inst_t* uart;
    Duplexer& duplexer;
    float timeout;

    // The operating mode, drive mode, torque state and profile time last set, and the velocity that
    // drive_at(1.0) asks for. Each is empty when unknown, so the next use sets it.
    std::optional<uint8_t> current_mode;
    std::optional<uint8_t> drive_mode;
    std::optional<bool> enabled;
    std::optional<int> profile_ms;
    std::optional<uint32_t> velocity_limit;

  public:
    // Construct a servo with the given ID, on the bus of a Serial Bus Servo module's uart() and
    // duplexer(). timeout= is how long a read waits for a reply, in seconds. Nothing is sent until init().
    XServo(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout = DEFAULT_READ_TIMEOUT);

    // Check that the servo replies to a ping, then read its modes, torque state and velocity limit, as the
    // Python library does when an XServo is created. Returns false if the servo did not reply, after
    // printing why.
    bool init();

    uint8_t id() const { return servo_id; }

    // Check if a servo with the given ID replies to a ping on the bus
    static bool detect(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout = DEFAULT_READ_TIMEOUT);

    // Check that the servo replies to a ping, printing why if it does not
    bool verify_id();

    // Give the servo a new ID, then check that it replies with it
    bool change_id(uint8_t new_id);

    std::optional<uint16_t> model_number();

    // Power Control
    bool enable();
    bool disable();
    std::optional<bool> is_enabled();

    // Movement Control. move_to() uses the servo's time-based profile, up to 32.7 seconds, and
    // drive_at() its velocity mode, with 1.0 its velocity limit.
    std::optional<uint8_t> mode();
    bool move_to(float angle, float duration);
    bool drive_at(float speed);
    bool stop();

    // LED Control
    std::optional<bool> is_led_on();
    bool set_led(bool value);

    // Sensing
    std::optional<float> read_angle();
    std::optional<float> read_speed();          // In degrees per second
    std::optional<int16_t> read_current();      // In the servo's units
    std::optional<float> read_voltage();
    std::optional<uint8_t> read_temperature();

    // Fault Status, as the hardware error constants above. reboot() clears a hardware error, and turns
    // the torque off.
    std::optional<uint8_t> read_status();
    bool reboot();

    // Angle Settings, held in EEPROM
    std::optional<float> angle_offset();
    bool set_angle_offset(float offset);

    // Limit Settings, held in EEPROM
    std::optional<Limits> angle_limits();
    std::optional<Limits> voltage_limits();
    std::optional<uint8_t> temperature_limit();
    bool set_angle_limits(float lower, float upper);
    bool set_voltage_limits(float lower, float upper);
    bool set_temperature_limit(int limit);

  private:
    static int angle_to_position(float angle);

    // Change the operating mode if it differs, which the servo only accepts with its torque off, then make
    // sure the torque is on, as the servo ignores a goal without it
    bool switch_mode(uint8_t mode);

    // Write to EEPROM, turning the torque off for the write, then back on if it was on before
    bool write_eeprom(uint16_t address, const uint8_t* data, uint size);

    // Write to the servo's registers, then wait for its status reply unless broadcasting. Returns false
    // if it did not reply or reported an error, after printing why.
    bool write(uint16_t address, const uint8_t* data, uint size);
    bool write_u8(uint16_t address, uint8_t value);
    bool write_u32(uint16_t address, uint32_t value);

    // Read size bytes from the servo's registers starting at address, into data
    bool read(uint16_t address, uint8_t* data, uint size);
    std::optional<uint8_t> read_u8(uint16_t address);
    std::optional<uint16_t> read_u16(uint16_t address);
    std::optional<uint32_t> read_u32(uint16_t address);

    // Send an instruction, waiting for its status reply unless broadcasting
    bool instruct(uint8_t instruction, const uint8_t* params, uint num_params);

    // Check a write's status reply, printing why if it reported an error or none came
    bool check_response(Reply reply, const Status& status);

    // Calculate Robotis's CRC-16 (polynomial 0x8005, initial value 0, not reflected) over size bytes
    static uint16_t crc16(const uint8_t* data, uint size);

    // Build a packet into packet, returning its size. A 0xFD is inserted after every 0xFF 0xFF 0xFD in the
    // instruction and parameters, so they cannot be read as a header.
    static uint make_packet(uint8_t id, uint8_t instruction, const uint8_t* params, uint num_params, uint8_t* packet);

    // Send a packet that gets no reply, such as a broadcast, or one that does, switching to receive it
    static void send(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, uint8_t instruction, const uint8_t* params, uint num_params);
    static void send_request(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, uint8_t instruction, const uint8_t* params, uint num_params);

    // Receive the reply to a packet sent with send_request(), which has already switched to receive
    static Reply receive(uint8_t expected_id, uart_inst_t* uart, Duplexer& duplexer, float timeout, Status& status);

    // Look in the first count bytes of buffer for a whole, valid status reply from expected_id, removing
    // the byte stuffing from its data
    static bool find_packet(const uint8_t* buffer, uint count, uint8_t expected_id, Status& status);
  };

  // Sends commands to every X servo on a bus at once, through the broadcast ID. No servo replies to these,
  // so none of them can report a failure.
  class XServoBroadcaster {
  private:
    XServo servo;

  public:
    XServoBroadcaster(uart_inst_t* uart, Duplexer& duplexer, float timeout = XServo::DEFAULT_READ_TIMEOUT);

    // Power Control
    void enable_all();
    void disable_all();

    // Movement Control
    void move_all_to(float angle, float duration);

    // LED Control
    void set_all_leds(bool value);
  };

}
