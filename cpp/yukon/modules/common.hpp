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
    Yukon* yukon = nullptr;

  public:
    virtual ~YukonModule() = default;

    // The module's type, which a derived class returns as its own static TYPE
    virtual const ModuleType& type() const = 0;
    const char* name() const { return type().NAME; }

    // Record the slot and the Yukon this module reads its ADCs through, then reset(). A derived class
    // that overrides this sets up its own hardware and calls this last.
    virtual void initialise(const Slot& slot, Yukon& yukon);
    bool is_initialised() const;
    void deregister();

    // Put the module back into its default state after initialisation
    virtual void reset() {}

    // Check the module's own health once, returning an error if it found a problem
    virtual YukonError monitor() { return YukonError::NONE; }

    // Print the readings gathered by monitor() in the "name = value, " form of the Python library
    virtual void print_readings() const {}

    // Calculate averages, or other values that need every reading since clear_readings()
    virtual void process_readings() {}

    // Clear readings that accumulate, such as a minimum, maximum or average
    virtual void clear_readings() {}

    // The message describing the last error monitor() returned
    virtual const char* last_error_message() const { return ""; }

  protected:
    // Stop the program with panic() if the module has not been initialised
    void check_initialised() const;

    float read_adc1(uint samples = 1);
    float read_adc2(uint samples = 1);
    float read_adc2_as_temp(uint samples = 1);
  };

}
