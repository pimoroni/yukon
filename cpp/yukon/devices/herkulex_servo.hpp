// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// Classes for controlling HerkuleX servos, tested on the DRS-0101, through Yukon's Serial Bus Servo module
// at its default baud rate. They match the Python library's HerkuleXServo and HerkuleXServoBroadcaster.
// HerkuleX servos are full duplex, so they connect to the module's 4-pin header through a cable that
// crosses the TXD and RXD wires, and replies arrive without the data line switching to receive.
//
// A read that gets no valid reply returns std::nullopt, both where the Python library raises a
// TimeoutError and where it returns None. A servo only replies to reads, so writes report nothing.
// Incorrect use, such as a read through the broadcast ID, stops the program with panic().

#pragma once

#include <optional>
#include "hardware/uart.h"
#include "../modules/serial_servo.hpp"

namespace pimoroni {

  class HerkuleXServo {
  public:
    // The rate HerkuleX servos communicate at, which is the SerialServoModule's default
    static constexpr uint BAUD_RATE = 115200;

    static constexpr uint8_t SERVO_MODE = 0;
    static constexpr uint8_t MOTOR_MODE = 1;
    static constexpr float DEFAULT_READ_TIMEOUT = 0.1f;     // In seconds

    // Faults, for read_status() and configure_faults()
    static constexpr uint8_t OVER_VOLTAGE = 0x01;
    static constexpr uint8_t OUTSIDE_ANGLE_LIMITS = 0x02;
    static constexpr uint8_t OVER_TEMPERATURE = 0x04;
    static constexpr uint8_t INVALID_PACKET = 0x08;
    static constexpr uint8_t OVER_LOADED = 0x10;
    static constexpr uint8_t DRIVER_FAULT = 0x20;
    static constexpr uint8_t EEP_DISTORTED = 0x40;

    // LED colours, for set_led(). Combine them for other colours.
    static constexpr uint8_t LED_GREEN = 0x01;
    static constexpr uint8_t LED_BLUE = 0x02;
    static constexpr uint8_t LED_RED = 0x04;

    static constexpr uint8_t FACTORY_ID = 0xFD;

    // The ID that every servo on the bus acts on, and none replies to
    static constexpr uint8_t BROADCAST_ID = 0xFE;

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
    // Commands. A reply's command is its request's with REPLY_FLAG added.
    static constexpr uint8_t EEP_WRITE = 0x01;
    static constexpr uint8_t EEP_READ = 0x02;
    static constexpr uint8_t RAM_WRITE = 0x03;
    static constexpr uint8_t RAM_READ = 0x04;
    static constexpr uint8_t I_JOG = 0x05;
    static constexpr uint8_t STAT = 0x07;
    static constexpr uint8_t REPLY_FLAG = 0x40;

    // RAM registers. Those up to RAM_CALIBRATION_DIFFERENCE are loaded at power on from the EEP register
    // EEP_OFFSET higher, so a setting is written to both to apply it now and keep it.
    static constexpr uint8_t EEP_OFFSET = 6;
    static constexpr uint8_t RAM_ID = 0;
    static constexpr uint8_t RAM_ALARM_LED_POLICY = 2;      // Then the torque policy
    static constexpr uint8_t RAM_MIN_VOLTAGE = 6;           // Then the max voltage
    static constexpr uint8_t RAM_MIN_POSITION = 20;         // Then the max position
    static constexpr uint8_t RAM_CALIBRATION_DIFFERENCE = 47;
    static constexpr uint8_t RAM_STATUS_ERROR = 48;
    static constexpr uint8_t RAM_TORQUE_CONTROL = 52;
    static constexpr uint8_t RAM_LED_CONTROL = 53;
    static constexpr uint8_t RAM_VOLTAGE = 54;
    static constexpr uint8_t RAM_TEMPERATURE = 55;
    static constexpr uint8_t RAM_CONTROL_MODE = 56;
    static constexpr uint8_t RAM_CALIBRATED_POSITION = 58;
    static constexpr uint8_t RAM_DIFFERENTIAL_POSITION = 62;

    static constexpr uint8_t TORQUE_FREE = 0x00;
    static constexpr uint8_t TORQUE_BRAKE = 0x40;
    static constexpr uint8_t TORQUE_ON = 0x60;

    // The SET byte of an I_JOG
    static constexpr uint8_t SET_STOP = 0x01;
    static constexpr uint8_t SET_TURN_MODE = 0x02;
    static constexpr uint SET_LED_SHIFT = 2;

    static constexpr uint16_t JOG_REVERSE = 0x4000;         // The sign bit of a speed in turn mode

    static constexpr int POSITION_CENTRE = 512;
    static constexpr int POSITION_MAX = 1023;
    static constexpr uint16_t POSITION_MASK = 0x03FF;       // The calibrated position's 10 bits. The servo has been seen to set bits above them
    static constexpr float DEGREES_PER_POSITION = 0.325f;
    static constexpr float VOLTS_PER_UNIT = 0.074f;
    static constexpr float TICK_TIME = 0.0112f;             // Seconds per unit of an I_JOG's play time, and per differential position sample
    static constexpr int SPEED_MAX = 1023;

    static constexpr uint8_t FRAME_HEADER = 0xFF;
    static constexpr uint FRAME_HEADER_LENGTH = 7;          // Two header bytes, then size, ID, command and two checksums
    static constexpr uint MAX_DATA = 8;                     // The most data any request or reply here carries
    static constexpr uint MAX_FRAME_SIZE = FRAME_HEADER_LENGTH + MAX_DATA;

    uint8_t servo_id;
    uart_inst_t* uart;
    Duplexer& duplexer;
    float timeout;

    uint8_t led_colour = 0;                 // The LED colour, which every I_JOG also sets
    int8_t offset_raw = 0;                  // The angle offset last tried, for save_angle_offset()
    std::optional<uint8_t> current_mode;    // Empty when unknown, so the next move or drive sets it

  public:
    // Construct a servo with the given ID, on the bus of a Serial Bus Servo module's uart() and
    // duplexer(). timeout= is how long a read waits for a reply, in seconds. Nothing is sent until init().
    HerkuleXServo(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout = DEFAULT_READ_TIMEOUT);

    // Check that the servo replies to a status request, then read its mode, LED colour and angle offset,
    // as the Python library does when a HerkuleXServo is created. Returns false if the servo did not reply,
    // after printing why.
    bool init();

    uint8_t id() const { return servo_id; }

    // Check if a servo with the given ID replies to a status request on the bus
    static bool detect(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout = DEFAULT_READ_TIMEOUT);

    // Check that the servo replies to a status request, printing why if it does not
    bool verify_id();

    // Give the servo a new ID, then check that it replies with it
    bool change_id(uint8_t new_id);

    // Power Control
    void enable();
    void disable();
    void brake();
    std::optional<bool> is_enabled();

    // Movement Control. move_to() takes up to 2.856 seconds.
    std::optional<uint8_t> mode();
    void move_to(float angle, float duration);
    void drive_at(float speed);
    void stop();

    // LED Control, as the LED colour constants above
    std::optional<uint8_t> led();
    void set_led(uint8_t colour);

    // Sensing
    std::optional<float> read_angle();
    std::optional<float> read_speed();          // In degrees per second
    std::optional<float> read_voltage();
    std::optional<uint8_t> read_temperature_raw();

    // Fault Status, as the fault constants above
    std::optional<uint8_t> read_status();
    void clear_faults();

    // Angle Settings. try_angle_offset() applies an offset until power off, and save_angle_offset() keeps it.
    std::optional<float> angle_offset();
    void try_angle_offset(float offset);
    void save_angle_offset();

    // Limit Settings, applied now and kept after power off
    std::optional<Limits> angle_limits();
    std::optional<Limits> voltage_limits();
    void set_angle_limits(float lower, float upper);
    void set_voltage_limits(float lower, float upper);

    // Fault Settings, applied now and kept after power off
    std::optional<FaultConfig> fault_config();
    void configure_faults(uint8_t led_faults, uint8_t shutdown_faults);

  private:
    // Send an I_JOG in the given mode, turning the torque on first since the servo ignores one otherwise
    void jog(uint16_t jog_value, uint8_t flags, uint8_t play_time, uint8_t mode);

    static int8_t offset_to_raw(float offset);

    // Read size bytes of registers starting at address, into data
    bool read(uint8_t command, uint8_t address, uint8_t* data, uint size);
    void write(uint8_t command, uint8_t address, const uint8_t* data, uint size);

    // Write a setting to RAM to apply it now, and to EEP to keep it after power off
    void write_setting(uint8_t address, const uint8_t* data, uint size);

    void send(uint8_t command, const uint8_t* data = nullptr, uint size = 0);

    static void checksums(uint8_t size, uint8_t id, uint8_t command, const uint8_t* data, uint data_size, uint8_t& checksum1, uint8_t& checksum2);
    static void send(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, uint8_t command, const uint8_t* data, uint size);

    // Wait for a reply from servo id to command. Returns its data size in size, or false if no valid
    // reply came, with nothing_received set if nothing at all arrived.
    static bool receive(uint8_t id, uart_inst_t* uart, float timeout, uint8_t command, uint8_t* data, uint& size, bool& nothing_received);

    // Look in the first count bytes of buffer for a whole, valid reply from servo id to command
    static bool find_frame(const uint8_t* buffer, uint count, uint8_t id, uint8_t command, uint8_t* data, uint& size);
  };

  // Sends commands to every HerkuleX servo on a bus at once, through the broadcast ID
  class HerkuleXServoBroadcaster {
  private:
    HerkuleXServo servo;

  public:
    HerkuleXServoBroadcaster(uart_inst_t* uart, Duplexer& duplexer, float timeout = HerkuleXServo::DEFAULT_READ_TIMEOUT);

    // Power Control
    void enable_all();
    void disable_all();
    void brake_all();

    // Movement Control
    void move_all_to(float angle, float duration);
    void drive_all_at(float speed);

    // LED Control
    void set_all_leds(uint8_t colour);

    // Fault Status
    void clear_all_faults();

    // Angle Settings
    void try_all_angle_offsets(float offset);
    void save_all_angle_offsets();

    // Limit Settings
    void set_all_angle_limits(float lower, float upper);
    void set_all_voltage_limits(float lower, float upper);

    // Fault Settings
    void configure_all_faults(uint8_t led_faults, uint8_t shutdown_faults);
  };

}
