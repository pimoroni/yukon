// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cstdio>
#include "tca9555.h"
#include "dual_motor.hpp"
#include "../float_repr.hpp"
#include "../logging.hpp"

namespace pimoroni {

  namespace {
    // Each current limit in ascending order, with the states of the two VREF pins that set it. A state
    // of -1 leaves the pin as a floating input.
    struct CurrentLimitState {
      float limit;
      int8_t vref1;
      int8_t vref2;
    };

    constexpr CurrentLimitState CURRENT_LIMIT_STATES[] = {
      { DualMotorModule::CURRENT_LIMIT_1,  0,  0 },
      { DualMotorModule::CURRENT_LIMIT_2, -1,  0 },
      { DualMotorModule::CURRENT_LIMIT_3,  0, -1 },
      { DualMotorModule::CURRENT_LIMIT_4,  1,  0 },
      { DualMotorModule::CURRENT_LIMIT_5, -1, -1 },
      { DualMotorModule::CURRENT_LIMIT_6,  0,  1 },
      { DualMotorModule::CURRENT_LIMIT_7,  1, -1 },
      { DualMotorModule::CURRENT_LIMIT_8, -1,  1 },
      { DualMotorModule::CURRENT_LIMIT_9,  1,  1 },
    };

    void set_vref(uint slow_pin, int8_t state) {
      if(state < 0) {
        tca_gpio_set_config(slow_pin, false);
      }
      else {
        tca_gpio_set_output(slow_pin, state > 0);
        tca_gpio_set_config(slow_pin, true);
      }
    }
  }

  const ModuleType DualMotorModule::TYPE = { "Dual Motor", DualMotorModule::is_module };

  // | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
  // |-------|-------|-------|-------|-------|----------------------|-----------------------------|
  // | HIGH  | ALL   | 0     | 0     | 1     | Dual Motor           |                             |
  bool DualMotorModule::is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3) {
    (void)adc2_level;
    return adc1_level == ADC_HIGH && slow1 == IO_LOW && slow2 == IO_LOW && slow3 == IO_HIGH;
  }

  DualMotorModule::DualMotorModule(float frequency, float current_limit, bool init_motors, float temperature_limit)
    : frequency(frequency)
    , chosen_current_limit(current_limit)
    , init_motors(init_motors)
    , temperature_limit(std::min(temperature_limit, TEMPERATURE_THRESHOLD)) {
  }

  void DualMotorModule::initialise(const Slot& slot, Yukon& yukon) {
    // Store the pwm pins
    motor_pins[0] = pin_pair(slot.FAST2, slot.FAST1);
    motor_pins[1] = pin_pair(slot.FAST4, slot.FAST3);

    if(init_motors) {
      for(uint i = 0; i < NUM_MOTORS; i++) {
        motor_objects[i].emplace(motor_pins[i], NORMAL_DIR, motor::MotorState::DEFAULT_SPEED_SCALE,
                                 motor::MotorState::DEFAULT_ZEROPOINT, motor::MotorState::DEFAULT_DEADZONE, frequency);
        if(!motor_objects[i]->init()) {
          panic("[Slot%u '%s'] Motor %u could not be set up", slot.ID, name(), i + 1);
        }
      }
    }

    // Store the motor control pins
    motors_en = slot.SLOW3;
    motors_vref1 = slot.SLOW1;
    motors_vref2 = slot.SLOW2;

    // Pass the slot up to the parent now that module specific initialisation has finished
    YukonModule::initialise(slot, yukon);
  }

  void DualMotorModule::reset() {
    if(init_motors) {
      for(auto& motor_object : motor_objects) {
        motor_object->disable();
      }
    }

    init_slow_output(motors_en, false);
    set_current_limit(chosen_current_limit);
  }

  motor::Motor& DualMotorModule::motors(uint index) {
    check_initialised();
    if(!init_motors) {
      panic("motors are only accessible if init_motors was true during initialisation");
    }
    if(index >= NUM_MOTORS) {
      panic("motor index out of range. Expected 0 to 1");
    }
    return *motor_objects[index];
  }

  motor::Motor& DualMotorModule::motor1() {
    return motors(MOTOR_1);
  }

  motor::Motor& DualMotorModule::motor2() {
    return motors(MOTOR_2);
  }

  void DualMotorModule::enable() {
    check_initialised();
    tca_gpio_set_output(motors_en, true);
  }

  void DualMotorModule::disable() {
    check_initialised();
    tca_gpio_set_output(motors_en, false);
  }

  bool DualMotorModule::is_enabled() {
    check_initialised();
    return tca_gpio_get_output(motors_en);
  }

  float DualMotorModule::current_limit() const {
    return chosen_current_limit;
  }

  void DualMotorModule::set_current_limit(float amps) {
    if(is_enabled()) {
      panic("Cannot change current limit whilst motor driver is active");
    }

    // Find the closest current limit below the given amps value, starting with the lowest
    const CurrentLimitState* chosen = &CURRENT_LIMIT_STATES[0];
    for(const CurrentLimitState& state : CURRENT_LIMIT_STATES) {
      if(state.limit > amps) {
        break;
      }
      chosen = &state;
    }

    set_vref(motors_vref1, chosen->vref1);
    set_vref(motors_vref2, chosen->vref2);
    chosen_current_limit = chosen->limit;

    logging::info("[Slot%u '%s'] Current limit set to %sA\n", slot->ID, name(), FloatRepr(chosen_current_limit).c_str());
  }

  bool DualMotorModule::read_fault() {
    return read_adc1() <= FAULT_THRESHOLD;
  }

  float DualMotorModule::read_temperature(uint samples) {
    return read_adc2_as_temp(samples);
  }

  void DualMotorModule::assign_monitor_action(MonitorAction callback_function) {
    monitor_action_callback = callback_function;
  }

  YukonError DualMotorModule::monitor() {
    bool fault = read_fault();
    if(fault) {
      return set_error(YukonError::FAULT, "Fault detected on motor driver! Turning off output");
    }

    float temperature_now = read_temperature();
    if(temperature_now > temperature_limit) {
      return set_error(YukonError::OVER_TEMPERATURE, "Temperature of %sC exceeded the set limit of %sC! Turning off output",
                       FloatRepr(temperature_now).c_str(), FloatRepr(temperature_limit).c_str());
    }

    // Run some user action based on the latest readings
    if(monitor_action_callback != nullptr) {
      monitor_action_callback(fault, temperature_now);
    }

    readings.fault = readings.fault || fault;
    readings.temperature.add(temperature_now);
    count_avg++;
    return YukonError::NONE;
  }

  void DualMotorModule::print_readings() const {
    printf("[Slot%u] ", slot != nullptr ? slot->ID : 0);
    print_reading("Fault", readings.fault);
    readings.temperature.print("T");
  }

  void DualMotorModule::process_readings() {
    readings.temperature.process(count_avg);
    count_avg = 0;    // Clear the count to prevent process readings acting more than once
  }

  void DualMotorModule::clear_readings() {
    readings.fault = false;
    readings.temperature.clear();
    count_avg = 0;
  }

}
