// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cstdio>
#include "tca9555.h"
#include "quad_servo_reg.hpp"
#include "../float_repr.hpp"

namespace pimoroni {

  const ModuleType QuadServoRegModule::TYPE = { "Quad Servo Regulated", QuadServoRegModule::is_module };

  // | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
  // |-------|-------|-------|-------|-------|----------------------|-----------------------------|
  // | HIGH  | ALL   | 0     | 1     | 0     | Quad Servo Regulated | Power Not Good              |
  // | HIGH  | ALL   | 0     | 1     | 1     | Quad Servo Regulated | Power Good                  |
  bool QuadServoRegModule::is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3) {
    (void)adc2_level;
    (void)slow3;
    return adc1_level == ADC_HIGH && slow1 == IO_LOW && slow2 == IO_HIGH;
  }

  QuadServoRegModule::QuadServoRegModule(bool init_servos, bool halt_on_not_pgood, float temperature_limit)
    : halt_on_not_pgood(halt_on_not_pgood)
    , temperature_limit(std::min(temperature_limit, TEMPERATURE_THRESHOLD))
    , init_servos(init_servos) {
  }

  void QuadServoRegModule::initialise(const Slot& slot, Yukon& yukon) {
    // Store the pwm pins
    servo_pins[0] = slot.FAST1;
    servo_pins[1] = slot.FAST2;
    servo_pins[2] = slot.FAST3;
    servo_pins[3] = slot.FAST4;

    if(init_servos) {
      for(uint i = 0; i < NUM_SERVOS; i++) {
        servo_objects[i].emplace(servo_pins[i], servo::ANGULAR, 50.0f);
        if(!servo_objects[i]->init()) {
          panic("[Slot%u '%s'] Servo %u could not be set up", slot.ID, name(), i + 1);
        }
      }
    }

    // Store the power control pins
    power_en = slot.SLOW1;
    power_good = slot.SLOW3;

    // Pass the slot up to the parent now that module specific initialisation has finished
    YukonModule::initialise(slot, yukon);
  }

  void QuadServoRegModule::reset() {
    if(init_servos) {
      for(auto& servo_object : servo_objects) {
        servo_object->disable();
      }
    }

    init_slow_output(power_en, false);
    init_slow_input(power_good);
  }

  servo::Servo& QuadServoRegModule::servos(uint index) {
    check_initialised();
    if(!init_servos) {
      panic("servos are only accessible if init_servos was true during initialisation");
    }
    if(index >= NUM_SERVOS) {
      panic("servo index out of range. Expected 0 to 3");
    }
    return *servo_objects[index];
  }

  servo::Servo& QuadServoRegModule::servo1() { return servos(SERVO_1); }
  servo::Servo& QuadServoRegModule::servo2() { return servos(SERVO_2); }
  servo::Servo& QuadServoRegModule::servo3() { return servos(SERVO_3); }
  servo::Servo& QuadServoRegModule::servo4() { return servos(SERVO_4); }

  void QuadServoRegModule::enable() {
    check_initialised();
    tca_gpio_set_output(power_en, true);
  }

  void QuadServoRegModule::disable() {
    check_initialised();
    tca_gpio_set_output(power_en, false);
  }

  bool QuadServoRegModule::is_enabled() {
    check_initialised();
    return tca_gpio_get_output(power_en);
  }

  bool QuadServoRegModule::read_power_good() {
    check_initialised();
    return tca_gpio_get_input(power_good);
  }

  float QuadServoRegModule::read_temperature(uint samples) {
    return read_adc2_as_temp(samples);
  }

  void QuadServoRegModule::assign_monitor_action(MonitorAction callback_function) {
    monitor_action_callback = callback_function;
  }

  YukonError QuadServoRegModule::monitor() {
    bool pgood = read_power_good();
    if(!pgood && halt_on_not_pgood) {
      return set_error(YukonError::FAULT, "Power is not good! Turning off output");
    }

    float temperature_now = read_temperature();
    if(temperature_now > temperature_limit) {
      return set_error(YukonError::OVER_TEMPERATURE, "Temperature of %sC exceeded the set limit of %sC! Turning off output",
                       FloatRepr(temperature_now).c_str(), FloatRepr(temperature_limit).c_str());
    }

    if(last_pgood && !pgood) {
      warn("Power is not good");
    }
    else if(!last_pgood && pgood) {
      warn("Power is good");
    }

    // Run some user action based on the latest readings
    if(monitor_action_callback != nullptr) {
      monitor_action_callback(pgood, temperature_now);
    }

    last_pgood = pgood;
    readings.power_good = readings.power_good && pgood;
    readings.temperature.add(temperature_now);
    count_avg++;
    return YukonError::NONE;
  }

  void QuadServoRegModule::print_readings() const {
    printf("[Slot%u] ", slot != nullptr ? slot->ID : 0);
    print_reading("PGood", readings.power_good);
    readings.temperature.print("T");
  }

  void QuadServoRegModule::process_readings() {
    readings.temperature.process(count_avg);
    count_avg = 0;    // Clear the count to prevent process readings acting more than once
  }

  void QuadServoRegModule::clear_readings() {
    readings.power_good = true;
    readings.temperature.clear();
    count_avg = 0;
  }

}
