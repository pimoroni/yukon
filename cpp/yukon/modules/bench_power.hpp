// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#pragma once

#include "common.hpp"

namespace pimoroni {

  class BenchPowerModule : public YukonModule {
  public:
    static const ModuleType TYPE;
    static bool is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3);

    static constexpr float PWM_MIN = 0.3f;
    static constexpr float PWM_MAX = 0.0f;
    static constexpr float VOLTAGE_AT_PWM_MIN = 0.6017f;    // (0.6105,  0.5918,  0.5943,  0.6096,  0.6018,  0.6150,  0.5971,  0.5936)
    static constexpr float VOLTAGE_AT_PWM_MID = 6.4864f;    // (6.5311,  6.4563,  6.4727,  6.4795,  6.4663,  6.4972,  6.4605,  6.5276)
    static constexpr float VOLTAGE_AT_PWM_MAX = 12.4303f;   // (12.4997, 12.3775, 12.4170, 12.4091, 12.3959, 12.4310, 12.3937, 12.5184)
    static constexpr float MEASURED_AT_PWM_MIN = 0.1439f;   // (0.1459, 0.1416,  0.1425,  0.1454,  0.1438,  0.1472,  0.1427,  0.1420)
    static constexpr float MEASURED_AT_PWM_MID = 1.3094f;   // (1.3197, 1.3008,  1.3074,  1.3070,  1.3047,  1.3185,  1.3029,  1.3145)
    static constexpr float MEASURED_AT_PWM_MAX = 2.4976f;   // (2.5145, 2.4823,  2.4964,  2.4915,  2.4893,  2.5106,  2.4879,  2.5083)

    static constexpr float TEMPERATURE_THRESHOLD = 80.0f;

    // The frequency of the PWM that sets the output voltage
    static constexpr uint VOLTAGE_PWM_FREQUENCY = 250000;

    // A function that monitor() calls with each set of readings that passed its checks
    typedef void (*MonitorAction)(bool power_good, float temperature, float voltage_out);

    // The readings gathered by monitor() since clear_readings(). power_good is whether it stayed good.
    struct Readings {
      bool power_good;
      ReadingRange voltage_out;
      ReadingRange temperature;
    };

    // The module's two fast IO that are free for the user
    uint FAST3 = 0;
    uint FAST4 = 0;

    // Whether monitor() returns a FAULT when the output reports its power as not good
    bool halt_on_not_pgood;

  private:
    float temperature_limit;
    uint voltage_pwm = 0;
    uint32_t voltage_pwm_top = 0;
    uint power_en = 0;
    uint power_good = 0;
    bool last_pgood = false;

    MonitorAction monitor_action_callback = nullptr;
    Readings readings = { true, {}, {} };
    uint count_avg = 0;

  public:
    // temperature_limit= lowers, but cannot raise, the temperature at which monitor() turns off the output
    BenchPowerModule(bool halt_on_not_pgood = false, float temperature_limit = TEMPERATURE_THRESHOLD);

    const ModuleType& type() const override { return TYPE; }
    uint8_t pwm_fast_pins() const override { return FAST_PIN_2; }
    void initialise(const Slot& slot, Yukon& yukon) override;
    void reset() override;

    void enable();
    void disable();
    bool is_enabled();

    // Set the output to the voltage, using the module's calibration
    void set_voltage(float voltage);

    // Set the output as a fraction of its range, 0.0 to 1.0
    void set_percent(float percent);

    float read_voltage(uint samples = 1);
    bool read_power_good();
    float read_temperature(uint samples = 1);

    void assign_monitor_action(MonitorAction callback_function);
    YukonError monitor() override;
    Readings get_readings() const { return readings; }
    void print_readings() const override;
    void process_readings() override;
    void clear_readings() override;

  private:
    void set_pwm(float percent);
  };

}
