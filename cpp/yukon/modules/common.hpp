// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// The base class every Yukon module derives from, and the detection address each module claims.
// The Yukon class owns detection, registration and monitoring, and calls into modules through this
// interface.
//
// A slot's address is five values read before the main output is enabled. ADC1 and ADC2 are each
// classified LOW, HIGH or FLOAT, and the three slow IO are read as digital inputs.

#pragma once

#include <cstdint>
#include "pico/types.h"
#include "../errors.hpp"
#include "../slots.hpp"

namespace pimoroni {

  enum ADCLevel : uint8_t {
    ADC_LOW = 0,
    ADC_HIGH = 1,
    ADC_FLOAT = 2
  };

  constexpr bool IO_LOW = false;
  constexpr bool IO_HIGH = true;

  // The maximum, minimum and average of one reading since the readings were last cleared. The average
  // holds a sum until process() divides it.
  struct ReadingRange {
    float max;
    float min;
    float avg;

    ReadingRange() { clear(); }
    void clear();
    void add(float value);
    void process(uint count);

    // Print the three values, such as "T_max = 25.0, T_min = 24.5, T_avg = 24.75, " for "T"
    void print(const char* prefix) const;
  };

  // Print a reading in the "name = value, " form of the Python library, with a bool as 0 or 1
  void print_reading(const char* name, float value);
  void print_reading(const char* name, bool value);

  // A piece of hardware a module needs to itself, such as PWM slice 0
  struct PeripheralClaim {
    const char* name;
    uint number;
  };

  // The peripherals one module claims, kept in order of name then number, as the Python library sorts them
  struct PeripheralClaims {
    static constexpr uint MAX = 8;
    PeripheralClaim claims[MAX];
    uint count = 0;

    // Add a claim, ignoring one already held
    void add(const char* name, uint number);
  };

  // A slot's fast pins as bits, for YukonModule::pwm_fast_pins()
  constexpr uint8_t FAST_PIN_1 = 1u << 0;
  constexpr uint8_t FAST_PIN_2 = 1u << 1;
  constexpr uint8_t FAST_PIN_3 = 1u << 2;
  constexpr uint8_t FAST_PIN_4 = 1u << 3;

  // The identity of a module class, compared by address to tell one module type from another
  struct ModuleType {
    const char* NAME;

    // Check if a slot's address is one this module claims
    bool (*is_module)(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3);
  };

  class Yukon;

  class YukonModule {
  public:
    // A module that claims any occupied slot, so detection can report one that matches no known type
    static const ModuleType TYPE;
    static bool is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3);

    // The slot this module was initialised in, or nullptr before initialise() or after deregister()
    const Slot* slot = nullptr;

  private:
    static constexpr uint ERROR_MESSAGE_LENGTH = 160;

    Yukon* yukon = nullptr;
    char error_message[ERROR_MESSAGE_LENGTH] = {};

  public:
    virtual ~YukonModule() = default;

    // The module's type, which a derived class returns as its own static TYPE
    virtual const ModuleType& type() const = 0;

    // The module's name, which is its type's name unless a module adds to it, as the LED Strip does
    virtual const char* name() const { return type().NAME; }

    // Record the slot and the Yukon this module reads its ADCs through, then reset(). A derived class
    // that overrides this sets up its own hardware and calls this last.
    virtual void initialise(const Slot& slot, Yukon& yukon);
    bool is_initialised() const;
    void deregister();

    // Put the module back into its default state after initialisation
    virtual void reset() {}

    // The fast pins, as FAST_PIN_ bits, that the module drives with hardware PWM
    virtual uint8_t pwm_fast_pins() const { return 0; }

    // Add the hardware this module needs in slot to claims, which starts with the PWM slices of
    // pwm_fast_pins(). A module that also uses another peripheral, such as a UART, overrides this and
    // calls it first.
    virtual void peripherals(const Slot& slot, PeripheralClaims& claims) const;

    // Check the module's own health once, returning an error if it found a problem
    virtual YukonError monitor() { return YukonError::NONE; }

    // Print the readings gathered by monitor() in the "name = value, " form of the Python library
    virtual void print_readings() const {}

    // Calculate averages, or other values that need every reading since clear_readings()
    virtual void process_readings() {}

    // Clear readings that accumulate, such as a minimum, maximum or average
    virtual void clear_readings() {}

    // The message describing the last error monitor() returned
    const char* last_error_message() const { return error_message; }

  protected:
    // Stop the program with panic() if the module has not been initialised
    void check_initialised() const;

    // Record a message for error, after the "[Slot1 'Name'] " prefix the Python library uses, and
    // return error
    YukonError set_error(YukonError error, const char* format, ...) __attribute__((format(printf, 3, 4)));

    // Print a message after the same prefix, if the logging level is LOG_WARN or above
    void warn(const char* message) const;

    // Set a slow IO as an output at value, or as an input, as the Python library's Pin.init() does
    static void init_slow_output(uint slow_pin, bool value);
    static void init_slow_input(uint slow_pin);

    // Set a fast IO as an output at value, or as an input with an optional pull-up
    static void init_fast_output(uint gpio, bool value);
    static void init_fast_input(uint gpio, bool pull_up = false);

    float read_adc1(uint samples = 1);
    float read_adc2(uint samples = 1);
    float read_adc2_as_temp(uint samples = 1);
  };

}
