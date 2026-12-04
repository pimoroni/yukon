// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// Classes for controlling LewanSoul and HiWonder LX servos, tested on the LX-16A, through Yukon's
// Serial Bus Servo module. They match the Python library's LXServo and LXServoBroadcaster.
//
// A read that gets no valid reply returns std::nullopt, both where the Python library raises a
// TimeoutError and where it returns None or NAN. Incorrect use, such as a read through the broadcast ID,
// stops the program with panic().

#pragma once

#include <optional>
#include "hardware/uart.h"
#include "../modules/serial_servo.hpp"

namespace pimoroni {

  class LXServo {
  public:
    static constexpr uint8_t SERVO_MODE = 0;
    static constexpr uint8_t MOTOR_MODE = 1;
    static constexpr float DEFAULT_READ_TIMEOUT = 1.0f;     // In seconds

    // The conditions configure_faults() can make a servo flash its LED for
    static constexpr uint8_t OVER_TEMPERATURE = 0b001;
    static constexpr uint8_t OVER_VOLTAGE = 0b010;
    static constexpr uint8_t OVER_LOADED = 0b100;

    // The ID that every servo on the bus acts on, and none replies to
    static constexpr uint8_t BROADCAST_ID = 0xFE;

    // A move as the servo reports it, the angle in degrees and the duration in seconds
    struct Move {
      float angle;
      float duration;
    };

    // A lower and upper limit, in degrees or volts
    struct Limits {
      float lower;
      float upper;
    };

  private:
    // A command's number and the length byte its frame carries, which counts the parameters plus 3
    struct Command {
      uint8_t value;
      uint8_t length;
    };

    // The outcome of waiting for a reply
    enum class Reply : uint8_t {
      VALID,
      NONE,       // Nothing arrived before the timeout
      INVALID     // Something arrived, but not a valid reply from the expected servo
    };

    static constexpr Command SERVO_MOVE_TIME_WRITE = { 1, 7 };
    static constexpr Command SERVO_MOVE_TIME_READ = { 2, 3 };
    static constexpr Command SERVO_MOVE_TIME_WAIT_WRITE = { 7, 7 };
    static constexpr Command SERVO_MOVE_START = { 11, 3 };
    static constexpr Command SERVO_MOVE_STOP = { 12, 3 };
    static constexpr Command SERVO_ID_WRITE = { 13, 4 };
    static constexpr Command SERVO_ID_READ = { 14, 3 };
    static constexpr Command SERVO_ANGLE_OFFSET_ADJUST = { 17, 4 };
    static constexpr Command SERVO_ANGLE_OFFSET_WRITE = { 18, 3 };
    static constexpr Command SERVO_ANGLE_OFFSET_READ = { 19, 3 };
    static constexpr Command SERVO_ANGLE_LIMIT_WRITE = { 20, 7 };
    static constexpr Command SERVO_ANGLE_LIMIT_READ = { 21, 3 };
    static constexpr Command SERVO_VIN_LIMIT_WRITE = { 22, 7 };
    static constexpr Command SERVO_VIN_LIMIT_READ = { 23, 3 };
    static constexpr Command SERVO_TEMP_MAX_LIMIT_WRITE = { 24, 4 };
    static constexpr Command SERVO_TEMP_MAX_LIMIT_READ = { 25, 3 };
    static constexpr Command SERVO_TEMP_READ = { 26, 3 };
    static constexpr Command SERVO_VIN_READ = { 27, 3 };
    static constexpr Command SERVO_POS_READ = { 28, 3 };
    static constexpr Command SERVO_OR_MOTOR_MODE_WRITE = { 29, 7 };
    static constexpr Command SERVO_OR_MOTOR_MODE_READ = { 30, 3 };
    static constexpr Command SERVO_LOAD_OR_UNLOAD_WRITE = { 31, 4 };
    static constexpr Command SERVO_LOAD_OR_UNLOAD_READ = { 32, 3 };
    static constexpr Command SERVO_LED_CTRL_WRITE = { 33, 4 };
    static constexpr Command SERVO_LED_CTRL_READ = { 34, 3 };
    static constexpr Command SERVO_LED_ERROR_WRITE = { 35, 4 };
    static constexpr Command SERVO_LED_ERROR_READ = { 36, 3 };

    static constexpr uint8_t FRAME_HEADER = 0x55;
    static constexpr uint FRAME_LENGTH_INDEX = 3;
    static constexpr uint FRAME_MAX_LENGTH = 7;         // The largest length byte of any reply, such as SERVO_MOVE_TIME_READ's
    static constexpr uint FRAME_MAX_SIZE = FRAME_MAX_LENGTH + 3;
    static constexpr uint32_t FRAME_GAP_US = 1000;      // How long a reply can pause between bytes before it is taken to have ended

    // How long the bus stays quiet after a reply before the next request can be sent. LX-16As at
    // 115200 baud missed 2 to 3% of requests sent straight after a reply, and none after 50 us.
    static constexpr uint32_t REPLY_QUIET_US = 100;

    // The mode before init() has read it, so the next move sets it
    static constexpr uint8_t UNKNOWN_MODE = 0xFF;

    uint8_t servo_id;
    uart_inst_t* uart;
    Duplexer& duplexer;
    float timeout;
    uint8_t current_mode = UNKNOWN_MODE;

  public:
    // Construct a servo with the given ID, on the bus of a Serial Bus Servo module's uart() and
    // duplexer(). timeout= is how long a read waits for a reply, in seconds. Nothing is sent until init().
    LXServo(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout = DEFAULT_READ_TIMEOUT);

    // Check that the servo replies with its ID, then read its mode, as the Python library does when
    // an LXServo is created. Returns false if the servo did not reply with its ID, after printing why.
    bool init();

    uint8_t id() const { return servo_id; }

    // Check if a servo with the given ID replies on the bus
    static bool detect(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout = DEFAULT_READ_TIMEOUT);

    // Check that the servo replies with its ID, printing why if it does not
    bool verify_id();

    // Give the servo a new ID, then check that it replies with it
    bool change_id(uint8_t new_id);

    // Power Control
    void enable();
    void disable();
    std::optional<bool> is_enabled();

    // Movement Control
    std::optional<uint8_t> mode();
    void move_to(float angle, float duration);
    void queue_move(float angle, float duration);
    void start_queued();
    void drive_at(float speed);
    std::optional<Move> last_move();
    std::optional<float> last_speed();
    void stop();

    // LED Control
    std::optional<bool> is_led_on();
    void set_led(bool value);

    // Sensing
    std::optional<float> read_angle();
    std::optional<float> read_voltage();
    std::optional<uint8_t> read_temperature();

    // Angle Settings
    std::optional<float> angle_offset();
    void try_angle_offset(float offset);
    void save_angle_offset();

    // Limit Settings
    std::optional<Limits> angle_limits();
    std::optional<Limits> voltage_limits();
    std::optional<uint8_t> temperature_limit();
    void set_angle_limits(float lower, float upper);
    void set_voltage_limits(float lower, float upper);
    void set_temperature_limit(int limit);

    // Fault Settings
    std::optional<uint8_t> fault_config();
    void configure_faults(uint8_t conditions);

  private:
    void switch_to_servo_mode();
    bool read_mode_and_speed(uint8_t& mode, float& speed);

    // Stop the program with panic() if this servo uses the broadcast ID, which no servo replies to
    void check_not_broadcast(const char* action) const;

    // Send a command that gets no reply, or a read command, switching to receive its reply
    void send(const Command& command, const uint8_t* params = nullptr, uint num_params = 0);
    void request(const Command& command);
    Reply receive(uint8_t* payload, uint payload_length);

    // Calculate a frame's checksum, the inverted low byte of the sum of its ID, length, command and
    // parameters
    static uint8_t checksum(const uint8_t* frame);

    // Build a command's frame into frame, returning its size
    static uint make_frame(uint8_t id, const Command& command, const uint8_t* params, uint num_params, uint8_t* frame);

    static void send(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, const Command& command, const uint8_t* params, uint num_params);
    static void send_request(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, const Command& command, const uint8_t* params, uint num_params);

    // Receive the reply to a command sent with send_request(), which has already switched to receive
    static Reply receive(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout, uint8_t* payload, uint payload_length);

    // Look in the first count bytes of buffer for a valid reply from servo id carrying payload_length
    // bytes, copying them to payload. Sets used to how many bytes from the front can never be part
    // of one.
    static bool find_frame(const uint8_t* buffer, uint count, uint8_t id, uint payload_length, uint8_t* payload, uint& used);
  };

  // Sends commands to every LX servo on a bus at once, through the broadcast ID
  class LXServoBroadcaster {
  private:
    LXServo servo;

  public:
    LXServoBroadcaster(uart_inst_t* uart, Duplexer& duplexer, float timeout = LXServo::DEFAULT_READ_TIMEOUT);

    // Power Control
    void enable_all();
    void disable_all();

    // Movement Control
    void move_all_to(float angle, float duration);
    void queue_move_all(float angle, float duration);
    void start_all_queued();
    void drive_all_at(float speed);
    void stop_all();

    // LED Control
    void set_all_leds(bool value);

    // Angle Settings
    void try_all_angle_offsets(float offset);
    void save_all_angle_offsets();

    // Limit Settings
    void set_all_angle_limits(float lower, float upper);
    void set_all_voltage_limits(float lower, float upper);
    void set_all_temperature_limits(int upper);

    // Fault Settings
    void configure_all_faults(uint8_t conditions);
  };

}
