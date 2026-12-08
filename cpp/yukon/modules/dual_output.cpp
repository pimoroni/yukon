// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cstdio>
#include "hardware/gpio.h"
#include "tca9555.h"
#include "dual_output.hpp"
#include "../float_repr.hpp"

namespace pimoroni {

  const ModuleType DualOutputModule::TYPE = { "Dual Switched Output", DualOutputModule::is_module };

  // | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
  // |-------|-------|-------|-------|-------|----------------------|-----------------------------|
  // | FLOAT | ALL   | 1     | 0     | 1     | Dual Switched Output |                             |
  bool DualOutputModule::is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3) {
    (void)adc2_level;
    return adc1_level == ADC_FLOAT && slow1 == IO_HIGH && slow2 == IO_LOW && slow3 == IO_HIGH;
  }

  DualOutputModule::DualOutputModule(bool halt_on_not_pgood, float temperature_limit)
    : halt_on_not_pgood(halt_on_not_pgood)
    , temperature_limit(std::min(temperature_limit, TEMPERATURE_THRESHOLD)) {
  }

  void DualOutputModule::initialise(const Slot& slot, Yukon& yukon) {
    // Store the switch and power control pins
    outputs[0] = slot.FAST1;
    outputs[1] = slot.FAST3;

    sw_enable[0] = slot.FAST2;
    sw_enable[1] = slot.FAST4;

    power_good[0] = slot.SLOW3;
    power_good[1] = slot.SLOW1;

    // Pass the slot up to the parent now that module specific initialisation has finished
    YukonModule::initialise(slot, yukon);
  }

  void DualOutputModule::reset() {
    for(uint i = 0; i < NUM_OUTPUTS; i++) {
      init_fast_output(outputs[i], false);
    }
    for(uint i = 0; i < NUM_OUTPUTS; i++) {
      init_fast_output(sw_enable[i], false);
    }
    for(uint i = 0; i < NUM_OUTPUTS; i++) {
      init_slow_input(power_good[i]);
    }
  }

  void DualOutputModule::check_output(uint output) const {
    check_initialised();
    if(output >= NUM_OUTPUTS) {
      panic("output index out of range. Expected 0 to 1");
    }
  }

  void DualOutputModule::enable() {
    check_initialised();
    gpio_put(sw_enable[0], true);
    gpio_put(sw_enable[1], true);
  }

  void DualOutputModule::enable(uint output) {
    check_output(output);
    gpio_put(sw_enable[output], true);
  }

  void DualOutputModule::disable() {
    check_initialised();
    gpio_put(sw_enable[0], false);
    gpio_put(sw_enable[1], false);
  }

  void DualOutputModule::disable(uint output) {
    check_output(output);
    gpio_put(sw_enable[output], false);
  }

  bool DualOutputModule::is_enabled() {
    check_initialised();
    return gpio_get_out_level(sw_enable[0]) || gpio_get_out_level(sw_enable[1]);
  }

  bool DualOutputModule::is_enabled(uint output) {
    check_output(output);
    return gpio_get_out_level(sw_enable[output]);
  }

  bool DualOutputModule::read_power_good1() {
    check_initialised();
    return tca_gpio_get_input(power_good[0]);
  }

  bool DualOutputModule::read_power_good2() {
    check_initialised();
    return tca_gpio_get_input(power_good[1]);
  }

  float DualOutputModule::read_temperature(uint samples) {
    return read_adc2_as_temp(samples);
  }

  void DualOutputModule::assign_monitor_action(MonitorAction callback_function) {
    monitor_action_callback = callback_function;
  }

  YukonError DualOutputModule::monitor() {
    bool pgood1 = read_power_good1();
    if(!pgood1 && halt_on_not_pgood) {
      return set_error(YukonError::FAULT, "Power1 is not good! Turning off output");
    }

    bool pgood2 = read_power_good2();
    if(!pgood2 && halt_on_not_pgood) {
      return set_error(YukonError::FAULT, "Power2 is not good! Turning off output");
    }

    float temperature_now = read_temperature();
    if(temperature_now > temperature_limit) {
      return set_error(YukonError::OVER_TEMPERATURE, "Temperature of %sC exceeded the set limit of %sC! Turning off output",
                       FloatRepr(temperature_now).c_str(), FloatRepr(temperature_limit).c_str());
    }

    if(last_pgood[0] && !pgood1) {
      warn("Power1 is not good");
    }
    else if(!last_pgood[0] && pgood1) {
      warn("Power1 is good");
    }

    if(last_pgood[1] && !pgood2) {
      warn("Power2 is not good");
    }
    else if(!last_pgood[1] && pgood2) {
      warn("Power2 is good");
    }

    // Run some user action based on the latest readings
    if(monitor_action_callback != nullptr) {
      monitor_action_callback(pgood1, pgood2, temperature_now);
    }

    last_pgood[0] = pgood1;
    last_pgood[1] = pgood2;
    readings.power_good1 = readings.power_good1 && pgood1;
    readings.power_good2 = readings.power_good2 && pgood2;
    readings.temperature.add(temperature_now);
    count_avg++;
    return YukonError::NONE;
  }

  void DualOutputModule::print_readings() const {
    printf("[Slot%u] ", slot != nullptr ? slot->ID : 0);
    print_reading("PGood1", readings.power_good1);
    print_reading("PGood2", readings.power_good2);
    readings.temperature.print("T");
  }

  void DualOutputModule::process_readings() {
    readings.temperature.process(count_avg);
    count_avg = 0;    // Clear the count to prevent process readings acting more than once
  }

  void DualOutputModule::clear_readings() {
    readings.power_good1 = true;
    readings.power_good2 = true;
    readings.temperature.clear();
    count_avg = 0;
  }

}
