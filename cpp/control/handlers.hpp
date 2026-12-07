// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// The module handlers, which carry out the protocol's driving, reading and settings commands on
// one module each. A handler owns its module object. The session creates the handlers at init from
// the configurations reg recorded, and deletes them at reset.

#pragma once

#include "yukon.hpp"
#include "protocol.hpp"

namespace yukon_control {

  // The outcome of a command, as an error name and text for the computer, or neither on success
  struct Status {
    const char* name = nullptr;
    const char* text = "";

    bool ok() const { return name == nullptr; }
  };

  inline Status bad_argument(const char* text) { return Status{"BadArgument", text}; }
  inline Status bad_slot(const char* text) { return Status{"BadSlot", text}; }

  // A value read from Yukon, written as a whole number, a boolean or a float
  struct Value {
    enum Kind { WHOLE, BOOLEAN, DECIMAL };

    Kind kind = DECIMAL;
    int32_t whole = 0;
    float decimal = 0.0f;

    static Value of_whole(int32_t value) { Value v; v.kind = WHOLE; v.whole = value; return v; }
    static Value of_bool(bool value) { Value v; v.kind = BOOLEAN; v.whole = value ? 1 : 0; return v; }
    static Value of_float(float value) { Value v; v.kind = DECIMAL; v.decimal = value; return v; }

    // Write the value to text, floats in the same form as Python's repr()
    void write(char* text, size_t size) const;
  };

  enum class MotorAction { SPEED, STOP, COAST, BRAKE };

  // The module types reg accepts, and their options
  struct ModuleConfig {
    enum Type { NONE, BIG_MOTOR, DUAL_MOTOR, QUAD_SERVO_DIRECT, QUAD_SERVO_REG, DUAL_OUTPUT, BENCH_POWER };

    Type type = NONE;
    float frequency = 0.0f;               // Big Motor and Dual Motor, 0 for the module's default
    float counts_per_rev = 0.0f;          // Big Motor, 0 for the module's default
    float current_limit = 0.0f;           // Dual Motor, 0 for the module's default
    bool encoder = true;                  // Whether a Big Motor's encoder is used
    bool reversed = false;                // Whether a Big Motor's encoder counts against its drive
    bool halt_on_not_pgood = false;       // Quad Servo Regulated, Dual Switched Output and Bench Power
  };

  // Check a reg command's type and options, and record them in config
  Status parse_config(const Word& type, const Word* options, size_t option_count, ModuleConfig& config);

  // The protocol's name for a detected module type, such as "big_motor"
  const char* type_name(const pimoroni::ModuleType* type);

  class ModuleHandler {
  public:
    virtual ~ModuleHandler() = default;

    virtual pimoroni::YukonModule& module() = 0;

    // Finish setting up once the module has been initialised
    virtual void initialised() {}

    // Stop whatever the module drives and disable it, as the off command does
    virtual void stop() = 0;

    // The command handlers check their arguments, and only act when apply is true, so that a whole
    // batch can be checked before any of it runs. channel counts from 1, and is 0 when not given.
    virtual Status enable(bool on, bool apply);
    virtual Status motor(unsigned channel, MotorAction action, float speed, bool apply);
    virtual Status servo(unsigned channel, bool off, float degrees, bool apply);
    virtual Status output(unsigned channel, bool on, bool apply);
    virtual Status voltage(float volts, bool apply);
    virtual Status read(const Word& name, unsigned channel, Value& value);
    virtual Status get_setting(const Word& name, Value& value);
    virtual Status set_setting(const Word& name, float value, bool apply);
  };

  // Construct a handler for a configuration. encoder_index picks the PIO state machine for a Big
  // Motor's encoder, and differs for each Big Motor.
  ModuleHandler* create_handler(const ModuleConfig& config, unsigned encoder_index);

}
