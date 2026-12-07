// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#pragma once

#include <optional>
#include "motor.hpp"
#include "encoder.hpp"
#include "common.hpp"

namespace pimoroni {

  class BigMotorModule : public YukonModule {
  public:
    static const ModuleType TYPE;
    static bool is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3);

    static constexpr uint NUM_MOTORS = 1;
    static constexpr float DEFAULT_FREQUENCY = 25000.0f;
    static constexpr float DEFAULT_COUNTS_PER_REV = encoder::MMME_CPR;
    static constexpr float TEMPERATURE_THRESHOLD = 80.0f;
    static constexpr float CURRENT_THRESHOLD = 25.0f;
    static constexpr float SHUNT_RESISTOR = 0.001f;
    static constexpr float GAIN = 80.0f;

    // A function that monitor() calls with each set of readings that passed its checks
    typedef void (*MonitorAction)(bool fault, float current, float temperature);

    // The readings gathered by monitor() since clear_readings(). fault is whether any check found one.
    struct Readings {
      bool fault;
      ReadingRange current;
      ReadingRange temperature;
    };

    // The motor's positive and negative pins, and the encoder's A and B pins, for a program driving
    // them itself when init_motor or init_encoder is false
    pin_pair motor_pins;
    pin_pair encoder_pins;

  private:
    float frequency;
    uint encoder_pio;
    uint encoder_sm;
    float counts_per_rev;
    bool init_motor;
    bool init_encoder;
    float current_limit;
    float temperature_limit;

    std::optional<motor::Motor> motor_object;
    std::optional<encoder::Encoder> encoder_object;
    uint motor_en = 0;
    uint motor_nfault = 0;

    MonitorAction monitor_action_callback = nullptr;
    Readings readings = {};
    uint count_avg = 0;

  public:
    // current_limit= and temperature_limit= lower, but cannot raise, the current and temperature at which
    // monitor() turns off the output
    BigMotorModule(float frequency = DEFAULT_FREQUENCY, uint encoder_pio = 0, uint encoder_sm = 0,
                   float counts_per_rev = DEFAULT_COUNTS_PER_REV, bool init_motor = true, bool init_encoder = true,
                   float current_limit = CURRENT_THRESHOLD, float temperature_limit = TEMPERATURE_THRESHOLD);

    const ModuleType& type() const override { return TYPE; }
    uint8_t pwm_fast_pins() const override { return init_motor ? (FAST_PIN_3 | FAST_PIN_4) : 0; }
    void initialise(const Slot& slot, Yukon& yukon) override;
    void reset() override;

    // The motor and encoder, created during initialisation unless init_motor or init_encoder was false
    motor::Motor& motor();
    encoder::Encoder& encoder();

    void enable();
    void disable();
    bool is_enabled();
    bool read_fault();
    float read_current(uint samples = 1);
    float read_temperature(uint samples = 1);

    void assign_monitor_action(MonitorAction callback_function);
    YukonError monitor() override;
    Readings get_readings() const { return readings; }
    void print_readings() const override;
    void process_readings() override;
    void clear_readings() override;
  };

}
