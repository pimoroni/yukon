// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// Classes for controlling Dynamixel AX servos, tested on the AX-12A, through Yukon's Serial Bus Servo
// module, which needs creating at BAUD_RATE. They match the Python library's AXServo and
// AXServoBroadcaster.
//
// A read that gets no valid reply returns std::nullopt, both where the Python library raises a
// TimeoutError and where it returns None. A write to a single servo waits for the servo's status reply,
// and returns false where the Python library raises, for no reply or a reported error. Incorrect use,
// such as a read through the broadcast ID, stops the program with panic().

#pragma once

#include <optional>
#include "hardware/uart.h"
#include "../modules/serial_servo.hpp"

namespace pimoroni {

  class AXServo {
  public:
    // The rate AX servos communicate at, for creating the SerialServoModule
    static constexpr uint BAUD_RATE = 1000000;

    static constexpr uint8_t SERVO_MODE = 0;
    static constexpr uint8_t MOTOR_MODE = 1;

    // In seconds. A servo waits 500 us by default before replying, so this leaves room for that and
    // for mode switches.
    static constexpr float DEFAULT_READ_TIMEOUT = 0.05f;

    // The ID that every servo on the bus acts on, and none replies to
    static constexpr uint8_t BROADCAST_ID = 0xFE;

    // A move as the servo reports it, the angle in degrees and the speed in degrees per second
    struct Move {
      float angle;
      float speed;
    };

    // A lower and upper limit, in degrees or volts
    struct Limits {
      float lower;
      float upper;
    };

    // The fault conditions that flash the servo's LED, and those that turn off its torque
    struct FaultConfig {
      uint8_t led;
      uint8_t shutdown;
    };

  private:
    // Instructions
    static constexpr uint8_t INST_PING = 0x01;
    static constexpr uint8_t INST_READ = 0x02;
    static constexpr uint8_t INST_WRITE = 0x03;
    static constexpr uint8_t INST_REG_WRITE = 0x04;
    static constexpr uint8_t INST_ACTION = 0x05;

    // Registers
    static constexpr uint8_t REG_ID = 0x03;
    static constexpr uint8_t CW_ANGLE_LIMIT = 0x06;
    static constexpr uint8_t CCW_ANGLE_LIMIT = 0x08;
    static constexpr uint8_t TEMP_LIMIT = 0x0B;
    static constexpr uint8_t DOWN_LIMIT_VOLTAGE = 0x0C;
    static constexpr uint8_t UP_LIMIT_VOLTAGE = 0x0D;
    static constexpr uint8_t ADDR_ALARM_LED = 0x11;
    static constexpr uint8_t ADDR_ALARM_SHUTDOWN = 0x12;
    static constexpr uint8_t TORQUE_ENABLE = 0x18;
    static constexpr uint8_t LED = 0x19;
    static constexpr uint8_t GOAL_POS = 0x1E;
    static constexpr uint8_t GOAL_SPEED = 0x20;
    static constexpr uint8_t TORQUE_LIMIT = 0x22;
    static constexpr uint8_t ADDR_PRESENT_POS = 0x24;
    static constexpr uint8_t ADDR_PRESENT_VOLT = 0x2A;
    static constexpr uint8_t ADDR_PRESENT_TEMP = 0x2B;
    static constexpr uint8_t PUNCH = 0x30;

    static constexpr uint8_t PACKET_HEADER = 0xFF;
    static constexpr uint MAX_PARAMS = 5;               // The most parameters any request or reply here carries
    static constexpr uint MAX_PACKET_SIZE = MAX_PARAMS + 6;

    // How long the bus stays quiet after a reply before the next request can be sent. LX-16As missed
    // requests sent straight after a reply, and this keeps the same gap for AX servos.
    static constexpr uint32_t REPLY_QUIET_US = 100;

    // The outcome of waiting for a reply
    enum class Reply : uint8_t {
      VALID,
      NONE,       // Nothing arrived before the timeout
      INVALID     // Something arrived, but not a valid reply of the expected size
    };

    // A servo's status reply. params holds the read data, if any.
    struct Status {
      uint8_t id;
      uint8_t error;
      uint8_t params[MAX_PARAMS];
    };

    uint8_t servo_id;
    uart_inst_t* uart;
    Duplexer& duplexer;
    float timeout;
    uint8_t current_mode = SERVO_MODE;

  public:
    // Construct a servo with the given ID, on the bus of a Serial Bus Servo module's uart() and
    // duplexer(). timeout= is how long a read waits for a reply, in seconds. Nothing is sent until init().
    AXServo(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout = DEFAULT_READ_TIMEOUT);

    // Check that the servo replies to a ping with its ID, then read its mode from its angle limits, as
    // the Python library does when an AXServo is created. Returns false if the servo did not reply
    // with its ID, after printing why.
    bool init();

    uint8_t id() const { return servo_id; }

    // Check if a servo with the given ID replies to a ping on the bus
    static bool detect(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout = DEFAULT_READ_TIMEOUT);

    // Check that the servo replies to a ping with its ID, printing why if it does not
    bool verify_id();

    // Give the servo a new ID, then check that it replies with it
    bool change_id(uint8_t new_id);

    // Power Control
    bool enable();
    bool disable();
    std::optional<bool> is_enabled();

    // Movement Control. A deg_per_sec of 0 moves at the servo's fastest.
    std::optional<uint8_t> mode();
    bool move_to(float angle, float deg_per_sec);
    bool queue_move(float angle, float deg_per_sec);
    bool start_queued();
    bool drive_at(float speed);
    std::optional<Move> last_move();
    std::optional<float> last_speed();
    bool stop();

    // LED Control
    std::optional<bool> is_led_on();
    bool set_led(bool value);

    // Sensing
    std::optional<float> read_angle();
    std::optional<float> read_voltage();
    std::optional<uint16_t> torque_limit();
    std::optional<uint16_t> punch();
    std::optional<uint8_t> read_temperature();

    // Limit Settings. Equal lower and upper angle limits put the servo in MOTOR_MODE.
    std::optional<Limits> angle_limits();
    std::optional<Limits> voltage_limits();
    std::optional<uint8_t> temperature_limit();
    bool set_angle_limits(float lower_degrees, float upper_degrees);
    bool set_torque_limit(int torque_limit);
    bool set_punch(int punch);
    bool set_voltage_limits(float low_v, float high_v);
    bool set_temperature_limit(int limit);

    // Fault Settings. configure_faults() keeps either setting that is given as std::nullopt.
    std::optional<FaultConfig> fault_config();
    bool configure_faults(std::optional<uint8_t> led_bits = std::nullopt, std::optional<uint8_t> shutdown_bits = std::nullopt);

  private:
    bool move(float angle, float deg_per_sec, bool queued);
    bool switch_to_servo_mode();
    bool switch_to_motor_mode();

    // Stop the program with panic() if this servo uses the broadcast ID, which no servo replies to
    void check_not_broadcast(const char* action) const;

    // Write to the servo, then wait for its status reply unless broadcasting. Returns false if it did
    // not reply or reported an error, after printing why.
    bool write(uint8_t instruction, const uint8_t* params, uint num_params);

    // Read num_bytes from the servo's registers starting at address, into data
    bool read(uint8_t address, uint8_t* data, uint num_bytes);

    static uint16_t degrees_to_raw(float degrees);
    static float raw_to_degrees(uint16_t raw);
    static uint16_t speed_to_raw(float speed);
    static float raw_to_speed(uint16_t raw);

    static uint8_t checksum(uint8_t id, uint8_t length, uint8_t instruction, const uint8_t* params, uint num_params);

    // Build a packet into packet, returning its size
    static uint make_packet(uint8_t id, uint8_t instruction, const uint8_t* params, uint num_params, uint8_t* packet);

    // Send a packet that gets no reply, such as a broadcast, or one that does, switching to receive it
    static void send(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, uint8_t instruction, const uint8_t* params, uint num_params);
    static void send_request(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, uint8_t instruction, const uint8_t* params, uint num_params);

    // Wait for a status reply carrying num_params parameters, from servo expected_id unless check_id is
    // false, to a packet sent with send_request(), which has already switched to receive
    static Reply receive(uint8_t expected_id, bool check_id, uart_inst_t* uart, Duplexer& duplexer, float timeout, uint num_params, Status& status);

    // Look in the first count bytes of buffer for a valid status reply carrying num_params parameters,
    // from servo expected_id unless check_id is false. Sets used to how many bytes from the front can
    // never be part of one.
    static bool find_packet(const uint8_t* buffer, uint count, uint8_t expected_id, bool check_id, uint num_params, Status& status, uint& used);
  };

  // Sends commands to every AX servo on a bus at once, through the broadcast ID. No servo replies to
  // these, so none of them can report a failure.
  class AXServoBroadcaster {
  private:
    AXServo servo;

  public:
    AXServoBroadcaster(uart_inst_t* uart, Duplexer& duplexer, float timeout = AXServo::DEFAULT_READ_TIMEOUT);

    // Power Control
    void enable_all();
    void disable_all();

    // Movement Control
    void move_all_to(float angle, float deg_per_sec);
    void queue_move_all(float angle, float deg_per_sec);
    void start_all_queued();
    void drive_all_at(float speed);

    // LED Control
    void set_all_leds(bool value);

    // Limit Settings
    void set_all_angle_limits(float lower, float upper);
    void set_all_voltage_limits(float lower, float upper);
    void set_all_temperature_limits(int upper);
    void set_all_punch(int punch);
    void set_all_torque_limit(int torque);

    // Fault Settings
    void configure_all_faults(uint8_t led_bits, uint8_t shutdown_bits);
  };

}
