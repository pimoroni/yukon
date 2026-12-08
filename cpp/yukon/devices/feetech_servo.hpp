// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// Classes for controlling Feetech STS and SCS serial bus servos through Yukon's Serial Bus Servo module,
// which needs creating at BAUD_RATE. STS support is tested with STS3215 and STS3032 servos sharing one bus,
// and SCS support with an SC09. They match the Python library's STSServo, SCSServo and their broadcasters.
// Both series frame packets as Dynamixel Protocol 1.0 does, with Feetech's own control table. STS values
// are little-endian and SCS values big-endian, and those that can be negative use a sign bit.
//
// A read that gets no valid reply returns std::nullopt, both where the Python library raises a
// TimeoutError and where it returns None. A write to a single servo waits for its status reply and
// returns false where the Python library raises, for no reply or a reported error. Incorrect use, such
// as a read through the broadcast ID, stops the program with panic().
//
// Feetech connectors carry their pins in the reverse order to the module's, so a servo's cable needs its
// ground and data wires swapped before it is plugged in.

#pragma once

#include <optional>
#include "hardware/uart.h"
#include "../modules/serial_servo.hpp"

namespace pimoroni {

  class STSServo {
  public:
    // The rate STS servos communicate at, for creating the SerialServoModule
    static constexpr uint BAUD_RATE = 1000000;

    static constexpr uint8_t SERVO_MODE = 0;
    static constexpr uint8_t MOTOR_MODE = 1;
    static constexpr float DEFAULT_READ_TIMEOUT = 0.05f;    // In seconds

    // Faults, for read_status()
    static constexpr uint8_t OVER_VOLTAGE = 0x01;
    static constexpr uint8_t ANGLE_SENSOR_FAULT = 0x02;
    static constexpr uint8_t OVER_TEMPERATURE = 0x04;
    static constexpr uint8_t OVER_CURRENT = 0x08;
    static constexpr uint8_t OVER_LOADED = 0x20;

    static constexpr uint8_t FACTORY_ID = 1;

    // The ID that every servo on the bus acts on, and none replies to
    static constexpr uint8_t BROADCAST_ID = 0xFE;

    // Steps per second at drive_at(1.0), near an STS3215's top speed
    static constexpr int SPEED_MAX = 3400;

    // The ramp drive_at() gives a change of speed, in units of 100 steps per second squared. With no
    // ramp, at 0, a drive overshoots its speed before settling.
    static constexpr uint8_t DRIVE_ACCELERATION = 50;

    // Attempts at a read or ping whose reply is invalid or missing
    static constexpr uint ATTEMPTS = 2;

    // How long a broadcast waits after writing to EEPROM, as a servo ignores requests while it saves. A
    // write to one servo waits for its reply instead. An SC09 missed requests sent 10 ms after, but not 20 ms.
    static constexpr uint32_t EEPROM_SAVE_MS = 30;

    // A lower and upper limit, in degrees or volts
    struct Limits {
      float lower;
      float upper;
    };

  protected:
    // What differs between the series, which the Python library's SCSServo replaces as class settings
    struct Series {
      bool big_endian;
      uint8_t addr_lock;
      int position_centre;
      int position_max;
      float degrees_per_position;
    };

    // Instructions
    static constexpr uint8_t PING = 0x01;
    static constexpr uint8_t READ = 0x02;
    static constexpr uint8_t WRITE = 0x03;

    // Control table, shared by both series unless named. Those before ADDR_TORQUE_ENABLE are in EEPROM,
    // which the servo only writes, and so saves, while the series' lock register is 0. Locked, it
    // acknowledges a write there but ignores it.
    static constexpr uint8_t ADDR_MODEL_NUMBER = 3;
    static constexpr uint8_t ADDR_ID = 5;
    static constexpr uint8_t ADDR_MIN_ANGLE_LIMIT = 9;      // Then the max angle limit
    static constexpr uint8_t ADDR_MAX_TEMPERATURE = 13;
    static constexpr uint8_t ADDR_MAX_VOLTAGE = 14;         // Then the min voltage
    static constexpr uint8_t ADDR_STS_OFFSET = 31;
    static constexpr uint8_t ADDR_STS_MODE = 33;
    static constexpr uint8_t ADDR_TORQUE_ENABLE = 40;
    static constexpr uint8_t ADDR_STS_ACCELERATION = 41;    // Then goal position, goal time and goal speed, written together by an STS move
    static constexpr uint8_t ADDR_GOAL_POSITION = 42;       // Then goal time and goal speed, written together by an SCS move
    static constexpr uint8_t ADDR_GOAL_TIME = 44;
    static constexpr uint8_t ADDR_GOAL_SPEED = 46;
    static constexpr uint8_t ADDR_SCS_LOCK = 48;
    static constexpr uint8_t ADDR_STS_LOCK = 55;
    static constexpr uint8_t ADDR_PRESENT_POSITION = 56;    // Then present speed, present load, voltage and temperature
    static constexpr uint8_t ADDR_STATUS = 65;
    static constexpr uint8_t ADDR_MOVING = 66;
    static constexpr uint8_t ADDR_PRESENT_CURRENT = 69;

    static constexpr uint8_t STS_MODE_POSITION = 0;
    static constexpr uint8_t STS_MODE_WHEEL = 1;

    static constexpr uint16_t SIGN_BIT = 0x8000;            // The sign of a position or speed
    static constexpr uint16_t LOAD_SIGN_BIT = 0x0400;       // The sign of a load, and of an SCS servo's PWM in wheel mode
    static constexpr uint16_t OFFSET_SIGN_BIT = 0x0800;     // The sign of an STS servo's offset

    static constexpr float VOLTS_PER_UNIT = 0.1f;

    static const Series STS_SERIES;

    static constexpr uint8_t PACKET_HEADER = 0xFF;
    static constexpr uint MAX_REQUEST_PARAMS = 8;           // A move's address and seven bytes of goal
    static constexpr uint MAX_REPLY_PARAMS = 4;             // The most any read here asks for
    static constexpr uint MAX_PACKET_SIZE = MAX_REQUEST_PARAMS + 6;

    // How long the bus stays quiet after a reply before the next request can be sent. LX-16As missed
    // requests sent straight after a reply, and this keeps the same gap for STS servos.
    static constexpr uint32_t REPLY_QUIET_US = 100;

    // The outcome of waiting for a reply
    enum class Reply : uint8_t {
      VALID,
      NONE,       // Nothing arrived before the timeout
      INVALID     // Something arrived, but not a valid reply from the expected servo
    };

    // A servo's status reply. params holds the read data, if any.
    struct Status {
      uint8_t id;
      uint8_t error;
      uint8_t num_params;
      uint8_t params[MAX_REPLY_PARAMS];
    };

    const Series& series;
    uint8_t servo_id;
    uart_inst_t* uart;
    Duplexer& duplexer;
    float timeout;

    // The mode and torque state last set, empty when unknown, so the next use sets them
    std::optional<uint8_t> current_mode;
    std::optional<bool> enabled;

    // Construct a servo of the given series, for SCSServo
    STSServo(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout, const Series& series);

  public:
    // Construct a servo with the given ID, on the bus of a Serial Bus Servo module's uart() and
    // duplexer(). timeout= is how long a read waits for a reply, in seconds. Nothing is sent until init().
    STSServo(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout = DEFAULT_READ_TIMEOUT);
    virtual ~STSServo() = default;

    // Check that the servo replies to a ping, then read its mode and torque state, as the Python library
    // does when an STSServo is created. Returns false if the servo did not reply, after printing why.
    virtual bool init();

    uint8_t id() const { return servo_id; }

    // Check if a servo with the given ID replies to a ping on the bus
    static bool detect(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout = DEFAULT_READ_TIMEOUT);

    // Check that the servo replies to a ping, printing why if it does not
    bool verify_id();

    // Give the servo a new ID, then check that it replies with it
    bool change_id(uint8_t new_id);

    // The servo's model, such as 777 for an STS3215, 521 for an STS3032 and 1284 for an SC09
    std::optional<uint16_t> model_number();

    // Power Control
    bool enable();
    bool disable();
    std::optional<bool> is_enabled();

    // Movement Control. move_to() calculates a speed from the present position, so it needs a single
    // servo. The mode is in EEPROM, so the servo keeps it after power off, and each change wears the EEPROM.
    virtual std::optional<uint8_t> mode();
    virtual bool move_to(float angle, float duration);
    virtual bool drive_at(float speed);
    bool stop();
    std::optional<bool> is_moving();

    // Sensing
    std::optional<float> read_angle();
    std::optional<float> read_speed();          // In degrees per second
    std::optional<float> read_load();           // From -1.0 to 1.0
    std::optional<int> read_current_raw();
    std::optional<float> read_voltage();
    std::optional<uint8_t> read_temperature();

    // Fault Status, as the fault constants above
    std::optional<uint8_t> read_status();

    // Angle Settings, held in EEPROM
    virtual std::optional<float> angle_offset();
    virtual bool set_angle_offset(float offset);

    // Limit Settings, held in EEPROM
    std::optional<Limits> angle_limits();
    std::optional<Limits> voltage_limits();
    std::optional<uint8_t> temperature_limit();
    virtual bool set_angle_limits(float lower, float upper);
    bool set_voltage_limits(float lower, float upper);
    bool set_temperature_limit(int limit);

  protected:
    int angle_to_position(float angle) const;
    float position_to_angle(int position) const;
    static uint16_t to_sign_magnitude(int value, uint16_t sign_bit);
    static int from_sign_magnitude(uint16_t raw, uint16_t sign_bit);

    // Read or write a 16-bit value in the series' byte order
    uint16_t get_u16(const uint8_t* bytes) const;
    void put_u16(uint8_t* bytes, uint16_t value) const;

    // Hold at a position, at top speed
    virtual bool write_goal(int position);

    // Set the acceleration and the speed wheel mode drives at, as a signed number of steps per second
    virtual bool write_drive(uint8_t acceleration, int value);

    // Change the mode if it differs. A goal written before a change is not kept, so the torque goes off
    // for it, and the caller turns it on again once the goal for the new mode is written.
    virtual bool switch_mode(uint8_t mode);
    bool enable_if_disabled();

    // Write to EEPROM, unlocking it so the write is kept through a power cycle, then locking it again
    bool write_eeprom(uint8_t address, const uint8_t* data, uint size);

    // Write to the servo's registers, then wait for its status reply unless broadcasting. Returns false
    // if it did not reply or reported an error, after printing why.
    bool write(uint8_t address, const uint8_t* data, uint size);

    // Read size bytes from the servo's registers starting at address, into data, trying ATTEMPTS times
    bool read(uint8_t address, uint8_t* data, uint size);
    std::optional<uint16_t> read_u16(uint8_t address);
    std::optional<uint8_t> read_u8(uint8_t address);

    // Send a request and receive its reply, carrying num_params parameters
    Reply request(uint8_t instruction, const uint8_t* params, uint num_params, uint reply_params, Status& status);

    static uint make_packet(uint8_t id, uint8_t instruction, const uint8_t* params, uint num_params, uint8_t* packet);
    static uint8_t checksum(uint8_t id, uint8_t length, uint8_t instruction, const uint8_t* params, uint num_params);

    // Send a packet that gets no reply, such as a broadcast
    static void send_packet(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, uint8_t instruction, const uint8_t* params, uint num_params);

    // Send a request and switch to receive its reply in time for an STS servo
    static void send_request(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, uint8_t instruction, const uint8_t* params, uint num_params);

    // Wait for a reply from expected_id, whose length byte is expected_length
    static Reply receive(uint8_t expected_id, uint8_t expected_length, uart_inst_t* uart, Duplexer& duplexer, float timeout, Status& status);

    // Check if a whole, valid reply from expected_id has its ID byte at start in buffer
    static bool reply_at(const uint8_t* buffer, uint count, uint start, uint8_t expected_id, Status& status);

    // Look in the first count bytes of buffer for a whole, valid reply from expected_id. A reply that lost
    // its header bytes to the switch to receive is accepted at the start if its ID and length are expected.
    static bool find_packet(const uint8_t* buffer, uint count, uint8_t expected_id, uint8_t expected_length, Status& status);
  };

  // Sends commands to every STS servo on a bus at once, through the broadcast ID. No servo replies to
  // these, so none of them can report a failure.
  class STSServoBroadcaster {
  private:
    STSServo servo;

  public:
    STSServoBroadcaster(uart_inst_t* uart, Duplexer& duplexer, float timeout = STSServo::DEFAULT_READ_TIMEOUT);

    // Power Control
    void enable_all();
    void disable_all();

    // Movement Control
    void drive_all_at(float speed);
  };

  // A Feetech SCS servo, such as an SC09. It uses STSServo's methods except where the series differs. A
  // move is timed by the servo, so it can be broadcast, wheel mode is set by zeroing the angle limits, and
  // there is no angle offset.
  class SCSServo : public STSServo {
  public:
    static constexpr int PWM_MAX = 1000;                    // The PWM at drive_at(1.0)
    static constexpr uint GOAL_TIME_MAX = 9999;             // The longest timed move in ms

  private:
    static const Series SCS_SERIES;

    // The angle limits to restore when leaving wheel mode, which zeroes them. The factory's, until read.
    uint16_t position_limits[2] = { 20, 1003 };

  public:
    // Construct a servo with the given ID, as STSServo does
    SCSServo(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout = DEFAULT_READ_TIMEOUT);

    // Check that the servo replies, then read its mode, torque state and, in position mode, its angle limits
    bool init() override;

    std::optional<uint8_t> mode() override;
    bool move_to(float angle, float duration) override;
    bool drive_at(float speed) override;

    // SCS servos have no angle offset, so these stop the program
    std::optional<float> angle_offset() override;
    bool set_angle_offset(float offset) override;

    // Set the angle limits, which also leaves wheel mode, so the next move or drive sets the mode again
    bool set_angle_limits(float lower, float upper) override;

  private:
    bool write_goal(int position) override;

    // Wheel mode is open loop, so the goal time register takes a PWM, with its sign at bit 10. An SC09 turns
    // towards lower positions with the sign bit clear, so the PWM is negated for a positive value to raise
    // the angle, as the other series do. SCS servos have no acceleration, so acceleration is unused.
    bool write_drive(uint8_t acceleration, int value) override;

    // Wheel mode is both angle limits at 0, and position mode their remembered values. The limits are in
    // EEPROM, so the servo keeps them after power off, and each change wears the EEPROM.
    bool switch_mode(uint8_t mode) override;
  };

  // Sends commands to every SCS servo on a bus at once, through the broadcast ID. As SCS servos take a
  // move's duration rather than a speed, they can all be moved at once, unlike STS servos.
  class SCSServoBroadcaster {
  private:
    SCSServo servo;

  public:
    SCSServoBroadcaster(uart_inst_t* uart, Duplexer& duplexer, float timeout = STSServo::DEFAULT_READ_TIMEOUT);

    // Power Control
    void enable_all();
    void disable_all();

    // Movement Control
    void move_all_to(float angle, float duration);
    void drive_all_at(float speed);
  };

}
