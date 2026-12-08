// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#pragma once

#include <optional>
#include "motor.hpp"
#include "common.hpp"

namespace pimoroni {

  class DualMotorModule : public YukonModule {
  public:
    static const ModuleType TYPE;
    static bool is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3);

    static constexpr uint NUM_MOTORS = 2;
    static constexpr uint MOTOR_1 = 0;
    static constexpr uint MOTOR_2 = 1;
    static constexpr float FAULT_THRESHOLD = 0.1f;
    static constexpr float DEFAULT_FREQUENCY = 25000.0f;
    static constexpr float TEMPERATURE_THRESHOLD = 70.0f;

    // The current (in amps) associated with each limit (Do Not Modify!)
    static constexpr float CURRENT_LIMIT_1 = 0.161f;
    static constexpr float CURRENT_LIMIT_2 = 0.251f;
    static constexpr float CURRENT_LIMIT_3 = 0.444f;
    static constexpr float CURRENT_LIMIT_4 = 0.786f;
    static constexpr float CURRENT_LIMIT_5 = 1.143f;
    static constexpr float CURRENT_LIMIT_6 = 1.611f;
    static constexpr float CURRENT_LIMIT_7 = 1.890f;
    static constexpr float CURRENT_LIMIT_8 = 2.153f;
    static constexpr float CURRENT_LIMIT_9 = 2.236f;
    static constexpr float MIN_CURRENT_LIMIT = CURRENT_LIMIT_1;
    static constexpr float DEFAULT_CURRENT_LIMIT = CURRENT_LIMIT_3;
    static constexpr float MAX_CURRENT_LIMIT = CURRENT_LIMIT_9;

    // A function that monitor() calls with each set of readings that passed its checks
    typedef void (*MonitorAction)(bool fault, float temperature);

    // The readings gathered by monitor() since clear_readings(). fault is whether any check found one.
    struct Readings {
      bool fault;
      ReadingRange temperature;
    };

    // Each motor's positive and negative pins, for a program driving them itself when init_motors is false
    pin_pair motor_pins[NUM_MOTORS];

  private:
    float frequency;
    float chosen_current_limit;
    bool init_motors;
    float temperature_limit;

    std::optional<motor::Motor> motor_objects[NUM_MOTORS];
    uint motors_en = 0;
    uint motors_vref1 = 0;
    uint motors_vref2 = 0;

    MonitorAction monitor_action_callback = nullptr;
    Readings readings = {};
    uint count_avg = 0;

  public:
    // temperature_limit= lowers, but cannot raise, the temperature at which monitor() turns off the output
    DualMotorModule(float frequency = DEFAULT_FREQUENCY, float current_limit = DEFAULT_CURRENT_LIMIT, bool init_motors = true,
                    float temperature_limit = TEMPERATURE_THRESHOLD);

    const ModuleType& type() const override { return TYPE; }
    uint8_t pwm_fast_pins() const override { return init_motors ? (FAST_PIN_1 | FAST_PIN_2 | FAST_PIN_3 | FAST_PIN_4) : 0; }
    void initialise(const Slot& slot, Yukon& yukon) override;
    void reset() override;

    // The motors, created during initialisation unless init_motors was false. index is 0 or 1.
    motor::Motor& motors(uint index);
    motor::Motor& motor1();
    motor::Motor& motor2();

    void enable();
    void disable();
    bool is_enabled();

    // The current limit in force, which is the highest of CURRENT_LIMIT_1 to 9 not above the one set
    float current_limit() const;

    // Set the highest current limit not above amps. The motor driver must be disabled.
    void set_current_limit(float amps);

    bool read_fault();
    float read_temperature(uint samples = 1);

    void assign_monitor_action(MonitorAction callback_function);
    YukonError monitor() override;
    Readings get_readings() const { return readings; }
    void print_readings() const override;
    void process_readings() override;
    void clear_readings() override;
  };

}
