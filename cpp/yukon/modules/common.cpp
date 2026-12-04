// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include "hardware/gpio.h"
#include "tca9555.h"
#include "common.hpp"
#include "../conversion.hpp"
#include "../float_repr.hpp"
#include "../logging.hpp"
#include "../yukon.hpp"

namespace pimoroni {

  void ReadingRange::clear() {
    max = -INFINITY;
    min = INFINITY;
    avg = 0.0f;
  }

  void ReadingRange::add(float value) {
    max = std::fmax(value, max);
    min = std::fmin(value, min);
    avg += value;
  }

  void ReadingRange::process(uint count) {
    if(count > 0) {
      avg /= count;
    }
  }

  void ReadingRange::print(const char* prefix) const {
    printf("%s_max = %s, %s_min = %s, %s_avg = %s, ", prefix, FloatRepr(max).c_str(), prefix,
           FloatRepr(min).c_str(), prefix, FloatRepr(avg).c_str());
  }

  void print_reading(const char* name, float value) {
    printf("%s = %s, ", name, FloatRepr(value).c_str());
  }

  void print_reading(const char* name, bool value) {
    printf("%s = %d, ", name, value ? 1 : 0);
  }

  void PeripheralClaims::add(const char* name, uint number) {
    // Find where the claim belongs in the order, returning early if it is already held
    uint index = 0;
    for(; index < count; index++) {
      int order = strcmp(claims[index].name, name);
      if(order == 0 && claims[index].number == number) {
        return;
      }
      if(order > 0 || (order == 0 && claims[index].number > number)) {
        break;
      }
    }
    if(count >= MAX) {
      panic("Too many peripheral claims for one module. The most is %u", MAX);
    }
    for(uint i = count; i > index; i--) {
      claims[i] = claims[i - 1];
    }
    claims[index] = { name, number };
    count++;
  }

  const ModuleType YukonModule::TYPE = { "Unknown", YukonModule::is_module };

  // | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
  // |-------|-------|-------|-------|-------|----------------------|-----------------------------|
  // | FLOAT | HIGH  | 1     | 1     | 1     | Empty                |                             |
  bool YukonModule::is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3) {
    return adc1_level != ADC_FLOAT || adc2_level != ADC_HIGH || slow1 != IO_HIGH || slow2 != IO_HIGH || slow3 != IO_HIGH;
  }

  void YukonModule::initialise(const Slot& slot, Yukon& yukon) {
    this->slot = &slot;
    this->yukon = &yukon;

    reset();
  }

  void YukonModule::peripherals(const Slot& slot, PeripheralClaims& claims) const {
    uint8_t fast_pins = pwm_fast_pins();
    for(uint fast = 1; fast <= 4; fast++) {
      if(fast_pins & (1u << (fast - 1))) {
        uint gpio = (slot.ID - 1) * 4 + fast - 1;     // Each slot's fast pins run on from the last slot's
        claims.add("PWM slice", (gpio >> 1) & 7);
      }
    }
  }

  bool YukonModule::is_initialised() const {
    return slot != nullptr;
  }

  void YukonModule::deregister() {
    slot = nullptr;
    yukon = nullptr;
  }

  void YukonModule::check_initialised() const {
    if(!is_initialised()) {
      panic("'%s' module not initialised. Register it with Yukon, then call verify_and_initialise()", name());
    }
  }

  YukonError YukonModule::set_error(YukonError error, const char* format, ...) {
    int length = snprintf(error_message, ERROR_MESSAGE_LENGTH, "[Slot%u '%s'] ", slot != nullptr ? slot->ID : 0, name());
    if(length < 0 || (uint)length >= ERROR_MESSAGE_LENGTH) {
      return error;
    }
    va_list args;
    va_start(args, format);
    vsnprintf(error_message + length, ERROR_MESSAGE_LENGTH - length, format, args);
    va_end(args);
    return error;
  }

  void YukonModule::warn(const char* message) const {
    logging::warn("[Slot%u '%s'] %s\n", slot != nullptr ? slot->ID : 0, name(), message);
  }

  void YukonModule::init_slow_output(uint slow_pin, bool value) {
    tca_gpio_set_output(slow_pin, value);
    tca_gpio_set_config(slow_pin, true);
  }

  void YukonModule::init_slow_input(uint slow_pin) {
    tca_gpio_set_config(slow_pin, false);
  }

  void YukonModule::init_fast_output(uint gpio, bool value) {
    gpio_init(gpio);
    gpio_put(gpio, value);
    gpio_set_dir(gpio, GPIO_OUT);
  }

  void YukonModule::init_fast_input(uint gpio, bool pull_up) {
    gpio_init(gpio);
    gpio_set_dir(gpio, GPIO_IN);
    gpio_set_pulls(gpio, pull_up, false);
  }

  float YukonModule::read_adc1(uint samples) {
    check_initialised();
    return yukon->read_slot_adc1(*slot, samples);
  }

  float YukonModule::read_adc2(uint samples) {
    check_initialised();
    return yukon->read_slot_adc2(*slot, samples);
  }

  float YukonModule::read_adc2_as_temp(uint samples) {
    check_initialised();
    return conversion::analog_to_temp(yukon->read_slot_adc2(*slot, samples));
  }

}
