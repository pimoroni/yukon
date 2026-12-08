// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#pragma once

#include "common.hpp"

namespace pimoroni {

  class DualOutputModule : public YukonModule {
  public:
    static const ModuleType TYPE;
    static bool is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3);

    static constexpr uint OUTPUT_1 = 0;
    static constexpr uint OUTPUT_2 = 1;
    static constexpr uint NUM_OUTPUTS = 2;
    static constexpr float TEMPERATURE_THRESHOLD = 70.0f;

    // A function that monitor() calls with each set of readings that passed its checks
    typedef void (*MonitorAction)(bool power_good1, bool power_good2, float temperature);

    // The readings gathered by monitor() since clear_readings(). Each power_good is whether that
    // output's power stayed good.
    struct Readings {
      bool power_good1;
      bool power_good2;
      ReadingRange temperature;
    };

    // The GPIO that switch each output, set as outputs by initialisation. Drive them with gpio_put(),
    // or from a PWM, once the output switches are enabled.
    uint outputs[NUM_OUTPUTS] = {};

    // Whether monitor() returns a FAULT when either output reports its power as not good
    bool halt_on_not_pgood;

  private:
    float temperature_limit;
    uint sw_enable[NUM_OUTPUTS] = {};
    uint power_good[NUM_OUTPUTS] = {};
    bool last_pgood[NUM_OUTPUTS] = {};

    MonitorAction monitor_action_callback = nullptr;
    Readings readings = { true, true, {} };
    uint count_avg = 0;

  public:
    // temperature_limit= lowers, but cannot raise, the temperature at which monitor() turns off the output
    DualOutputModule(bool halt_on_not_pgood = false, float temperature_limit = TEMPERATURE_THRESHOLD);

    const ModuleType& type() const override { return TYPE; }
    void initialise(const Slot& slot, Yukon& yukon) override;
    void reset() override;

    // Enable, disable or check both output switches, or the one given, 0 or 1
    void enable();
    void enable(uint output);
    void disable();
    void disable(uint output);
    bool is_enabled();
    bool is_enabled(uint output);

    uint output1() const { return outputs[OUTPUT_1]; }
    uint output2() const { return outputs[OUTPUT_2]; }

    bool read_power_good1();
    bool read_power_good2();
    float read_temperature(uint samples = 1);

    void assign_monitor_action(MonitorAction callback_function);
    YukonError monitor() override;
    Readings get_readings() const { return readings; }
    void print_readings() const override;
    void process_readings() override;
    void clear_readings() override;

  private:
    void check_output(uint output) const;
  };

}
