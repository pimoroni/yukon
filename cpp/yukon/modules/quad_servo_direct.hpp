// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#pragma once

#include <optional>
#include "servo.hpp"
#include "common.hpp"

namespace pimoroni {

  class QuadServoDirectModule : public YukonModule {
  public:
    static const ModuleType TYPE;
    static bool is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3);

    static constexpr uint SERVO_1 = 0;
    static constexpr uint SERVO_2 = 1;
    static constexpr uint SERVO_3 = 2;
    static constexpr uint SERVO_4 = 3;
    static constexpr uint NUM_SERVOS = 4;

    // The servo pins, for a program driving them itself when init_servos is false
    uint servo_pins[NUM_SERVOS] = {};

  private:
    bool init_servos;
    std::optional<servo::Servo> servo_objects[NUM_SERVOS];

  public:
    QuadServoDirectModule(bool init_servos = true);

    const ModuleType& type() const override { return TYPE; }
    uint8_t pwm_fast_pins() const override { return init_servos ? (FAST_PIN_1 | FAST_PIN_2 | FAST_PIN_3 | FAST_PIN_4) : 0; }
    void initialise(const Slot& slot, Yukon& yukon) override;
    void reset() override;

    // The servos, created during initialisation unless init_servos was false. index is 0 to 3.
    servo::Servo& servos(uint index);
    servo::Servo& servo1();
    servo::Servo& servo2();
    servo::Servo& servo3();
    servo::Servo& servo4();

    // The voltages on the module's two analog inputs
    using YukonModule::read_adc1;
    using YukonModule::read_adc2;
  };

}
