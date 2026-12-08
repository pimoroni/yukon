// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#pragma once

#include <optional>
#include "servo.hpp"
#include "common.hpp"

namespace pimoroni {

  class QuadServoRegModule : public YukonModule {
  public:
    static const ModuleType TYPE;
    static bool is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3);

    static constexpr uint SERVO_1 = 0;
    static constexpr uint SERVO_2 = 1;
    static constexpr uint SERVO_3 = 2;
    static constexpr uint SERVO_4 = 3;
    static constexpr uint NUM_SERVOS = 4;
    static constexpr float TEMPERATURE_THRESHOLD = 80.0f;

    // A function that monitor() calls with each set of readings that passed its checks
    typedef void (*MonitorAction)(bool power_good, float temperature);

    // The readings gathered by monitor() since clear_readings(). power_good is whether it stayed good.
    struct Readings {
      bool power_good;
      ReadingRange temperature;
    };

    // The servo pins, for a program driving them itself when init_servos is false
    uint servo_pins[NUM_SERVOS] = {};

    // Whether monitor() returns a FAULT when the regulator reports its power as not good
    bool halt_on_not_pgood;

  private:
    float temperature_limit;
    bool init_servos;
    std::optional<servo::Servo> servo_objects[NUM_SERVOS];
    uint power_en = 0;
    uint power_good = 0;
    bool last_pgood = false;

    MonitorAction monitor_action_callback = nullptr;
    Readings readings = { true, {} };
    uint count_avg = 0;

  public:
    // temperature_limit= lowers, but cannot raise, the temperature at which monitor() turns off the output
    QuadServoRegModule(bool init_servos = true, bool halt_on_not_pgood = false, float temperature_limit = TEMPERATURE_THRESHOLD);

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

    void enable();
    void disable();
    bool is_enabled();
    bool read_power_good();
    float read_temperature(uint samples = 1);

    void assign_monitor_action(MonitorAction callback_function);
    YukonError monitor() override;
    Readings get_readings() const { return readings; }
    void print_readings() const override;
    void process_readings() override;
    void clear_readings() override;
  };

}
