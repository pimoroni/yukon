// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cmath>
#include <cstdio>
#include "hardware/pio.h"
#include "tca9555.h"
#include "big_motor.hpp"
#include "../float_repr.hpp"

namespace pimoroni {

  const ModuleType BigMotorModule::TYPE = { "Big Motor + Encoder", BigMotorModule::is_module };

  // | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
  // |-------|-------|-------|-------|-------|----------------------|-----------------------------|
  // | LOW   | ALL   | 0     | 0     | 1     | Big Motor            | Not in fault                |
  // | LOW   | ALL   | 0     | 1     | 1     | Big Motor            | In fault                    |
  bool BigMotorModule::is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3) {
    (void)adc2_level;
    (void)slow2;
    return adc1_level == ADC_LOW && slow1 == IO_LOW && slow3 == IO_HIGH;
  }

  BigMotorModule::BigMotorModule(float frequency, uint encoder_pio, uint encoder_sm, float counts_per_rev,
                                 bool init_motor, bool init_encoder, float current_limit, float temperature_limit)
    : frequency(frequency)
    , encoder_pio(encoder_pio)
    , encoder_sm(encoder_sm)
    , counts_per_rev(counts_per_rev)
    , init_motor(init_motor)
    , init_encoder(init_encoder)
    , current_limit(std::min(current_limit, CURRENT_THRESHOLD))
    , temperature_limit(std::min(temperature_limit, TEMPERATURE_THRESHOLD)) {
    if(init_encoder) {
      if(encoder_pio > 1) {
        panic("encoder_pio out of range. Expected 0 or 1");
      }
      if(encoder_sm > 3) {
        panic("encoder_sm out of range. Expected 0 to 3");
      }
    }
  }

  void BigMotorModule::initialise(const Slot& slot, Yukon& yukon) {
    // Store the pwm pins
    motor_pins = pin_pair(slot.FAST4, slot.FAST3);

    if(init_motor) {
      motor_object.emplace(motor_pins, NORMAL_DIR, motor::MotorState::DEFAULT_SPEED_SCALE,
                           motor::MotorState::DEFAULT_ZEROPOINT, motor::MotorState::DEFAULT_DEADZONE, frequency);
      if(!motor_object->init()) {
        panic("[Slot%u '%s'] The motor could not be set up", slot.ID, name());
      }
    }

    // Store the motor control pins
    motor_en = slot.SLOW3;
    motor_nfault = slot.SLOW2;

    // Store the encoder pins
    encoder_pins = pin_pair(slot.FAST1, slot.FAST2);

    if(init_encoder) {
      encoder_object.emplace(encoder_pio == 0 ? pio0 : pio1, encoder_sm, encoder_pins, PIN_UNUSED, NORMAL_DIR,
                             counts_per_rev, true);
      if(!encoder_object->init()) {
        panic("[Slot%u '%s'] The encoder could not be set up. Is PIO %u state machine %u already in use?",
              slot.ID, name(), encoder_pio, encoder_sm);
      }
    }

    // Pass the slot up to the parent now that module specific initialisation has finished
    YukonModule::initialise(slot, yukon);
  }

  void BigMotorModule::reset() {
    if(init_motor) {
      motor_object->disable();
      motor_object->decay_mode(motor::SLOW_DECAY);
    }

    init_slow_input(motor_nfault);
    init_slow_output(motor_en, false);
  }

  motor::Motor& BigMotorModule::motor() {
    check_initialised();
    if(!init_motor) {
      panic("motor is only accessible if init_motor was true during initialisation");
    }
    return *motor_object;
  }

  encoder::Encoder& BigMotorModule::encoder() {
    check_initialised();
    if(!init_encoder) {
      panic("encoder is only accessible if init_encoder was true during initialisation");
    }
    return *encoder_object;
  }

  void BigMotorModule::enable() {
    check_initialised();
    tca_gpio_set_output(motor_en, true);
  }

  void BigMotorModule::disable() {
    check_initialised();
    tca_gpio_set_output(motor_en, false);
  }

  bool BigMotorModule::is_enabled() {
    check_initialised();
    return tca_gpio_get_output(motor_en);
  }

  bool BigMotorModule::read_fault() {
    check_initialised();
    return !tca_gpio_get_input(motor_nfault);
  }

  float BigMotorModule::read_current(uint samples) {
    if(is_enabled()) {
      // This gives a full range close to +-20A
      return (read_adc1(samples) - (3.3f / 2.0f)) / (SHUNT_RESISTOR * GAIN);
    }
    return 0.0f;
  }

  float BigMotorModule::read_temperature(uint samples) {
    return read_adc2_as_temp(samples);
  }

  void BigMotorModule::assign_monitor_action(MonitorAction callback_function) {
    monitor_action_callback = callback_function;
  }

  YukonError BigMotorModule::monitor() {
    bool fault = read_fault();
    if(fault) {
      return set_error(YukonError::FAULT, "Fault detected on motor driver! Turning off output");
    }

    float current_now = read_current();
    if(fabsf(current_now) > current_limit) {
      return set_error(YukonError::OVER_CURRENT, "Current of %sA exceeded the set limit of %sA! Turning off output",
                       FloatRepr(current_now).c_str(), FloatRepr(current_limit).c_str());
    }

    float temperature_now = read_temperature();
    if(temperature_now > temperature_limit) {
      return set_error(YukonError::OVER_TEMPERATURE, "Temperature of %sC exceeded the set limit of %sC! Turning off output",
                       FloatRepr(temperature_now).c_str(), FloatRepr(temperature_limit).c_str());
    }

    // Run some user action based on the latest readings
    if(monitor_action_callback != nullptr) {
      monitor_action_callback(fault, current_now, temperature_now);
    }

    readings.fault = readings.fault || fault;
    readings.current.add(current_now);
    readings.temperature.add(temperature_now);
    count_avg++;
    return YukonError::NONE;
  }

  void BigMotorModule::print_readings() const {
    printf("[Slot%u] ", slot != nullptr ? slot->ID : 0);
    print_reading("Fault", readings.fault);
    readings.current.print("C");
    readings.temperature.print("T");
  }

  void BigMotorModule::process_readings() {
    readings.current.process(count_avg);
    readings.temperature.process(count_avg);
    count_avg = 0;    // Clear the count to prevent process readings acting more than once
  }

  void BigMotorModule::clear_readings() {
    readings.fault = false;
    readings.current.clear();
    readings.temperature.clear();
    count_avg = 0;
  }

}
