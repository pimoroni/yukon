// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include "quad_servo_direct.hpp"

namespace pimoroni {

  const ModuleType QuadServoDirectModule::TYPE = { "Quad Servo Direct", QuadServoDirectModule::is_module };

  // | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
  // |-------|-------|-------|-------|-------|----------------------|-----------------------------|
  // | ALL   | ALL   | 0     | 0     | 0     | Quad Servo Direct    | A1 and A2 at any level      |
  bool QuadServoDirectModule::is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3) {
    (void)adc1_level;
    (void)adc2_level;
    return slow1 == IO_LOW && slow2 == IO_LOW && slow3 == IO_LOW;
  }

  QuadServoDirectModule::QuadServoDirectModule(bool init_servos)
    : init_servos(init_servos) {
  }

  void QuadServoDirectModule::initialise(const Slot& slot, Yukon& yukon) {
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

    // Pass the slot up to the parent now that module specific initialisation has finished
    YukonModule::initialise(slot, yukon);
  }

  void QuadServoDirectModule::reset() {
    if(init_servos) {
      for(auto& servo_object : servo_objects) {
        servo_object->disable();
      }
    }
  }

  servo::Servo& QuadServoDirectModule::servos(uint index) {
    check_initialised();
    if(!init_servos) {
      panic("servos are only accessible if init_servos was true during initialisation");
    }
    if(index >= NUM_SERVOS) {
      panic("servo index out of range. Expected 0 to 3");
    }
    return *servo_objects[index];
  }

  servo::Servo& QuadServoDirectModule::servo1() { return servos(SERVO_1); }
  servo::Servo& QuadServoDirectModule::servo2() { return servos(SERVO_2); }
  servo::Servo& QuadServoDirectModule::servo3() { return servos(SERVO_3); }
  servo::Servo& QuadServoDirectModule::servo4() { return servos(SERVO_4); }

}
