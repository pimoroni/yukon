// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cstdio>
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/pwm.h"
#include "tca9555.h"
#include "bench_power.hpp"
#include "../float_repr.hpp"

namespace pimoroni {

  const ModuleType BenchPowerModule::TYPE = { "Bench Power", BenchPowerModule::is_module };

  // | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
  // |-------|-------|-------|-------|-------|----------------------|-----------------------------|
  // | LOW   | ALL   | 1     | 0     | 0     | Bench Power          | Output Discharged           |
  // | FLOAT | ALL   | 1     | 0     | 0     | Bench Power          | Output Discharging          |
  bool BenchPowerModule::is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3) {
    (void)adc2_level;
    return adc1_level != ADC_HIGH && slow1 == IO_HIGH && slow2 == IO_LOW && slow3 == IO_LOW;
  }

  BenchPowerModule::BenchPowerModule(bool halt_on_not_pgood, float temperature_limit)
    : halt_on_not_pgood(halt_on_not_pgood)
    , temperature_limit(std::min(temperature_limit, TEMPERATURE_THRESHOLD)) {
  }

  void BenchPowerModule::initialise(const Slot& slot, Yukon& yukon) {
    // Set up the voltage pwm the way MicroPython's PWM(pin, freq=250000, duty_u16=0) does, with a
    // divider of 1 and the largest top that reaches the frequency
    voltage_pwm = slot.FAST2;
    uint slice = pwm_gpio_to_slice_num(voltage_pwm);
    uint32_t clock_hz = clock_get_hz(clk_sys);
    voltage_pwm_top = (clock_hz + VOLTAGE_PWM_FREQUENCY / 2) / VOLTAGE_PWM_FREQUENCY - 1;
    pwm_config config = pwm_get_default_config();
    pwm_config_set_clkdiv_int(&config, 1);
    pwm_config_set_wrap(&config, voltage_pwm_top);
    pwm_init(slice, &config, false);
    pwm_set_gpio_level(voltage_pwm, 0);
    pwm_set_enabled(slice, true);
    gpio_set_function(voltage_pwm, GPIO_FUNC_PWM);

    // Store the power control pins
    power_en = slot.SLOW2;
    power_good = slot.FAST1;

    // Store the user accessible FAST pins
    FAST3 = slot.FAST3;
    FAST4 = slot.FAST4;

    // Pass the slot up to the parent now that module specific initialisation has finished
    YukonModule::initialise(slot, yukon);
  }

  void BenchPowerModule::reset() {
    set_pwm(0.0f);

    init_slow_output(power_en, false);
    init_fast_input(power_good, true);
  }

  void BenchPowerModule::enable() {
    check_initialised();
    tca_gpio_set_output(power_en, true);
  }

  void BenchPowerModule::disable() {
    check_initialised();
    tca_gpio_set_output(power_en, false);
  }

  bool BenchPowerModule::is_enabled() {
    check_initialised();
    return tca_gpio_get_output(power_en);
  }

  void BenchPowerModule::set_pwm(float percent) {
    // Round to the nearest level the same way MicroPython's PWM.duty_u16() does
    uint32_t duty_u16 = (uint32_t)(65535 * percent);
    pwm_set_gpio_level(voltage_pwm, (uint16_t)((duty_u16 * (voltage_pwm_top + 1) + 65535 / 2) / 65535));
  }

  void BenchPowerModule::set_voltage(float voltage) {
    float percent;
    if(voltage >= VOLTAGE_AT_PWM_MID) {
      percent = std::min((voltage - VOLTAGE_AT_PWM_MID) * 0.5f / (VOLTAGE_AT_PWM_MAX - VOLTAGE_AT_PWM_MID) + 0.5f, 1.0f);
    }
    else {
      percent = std::max((voltage - VOLTAGE_AT_PWM_MIN) * 0.5f / (VOLTAGE_AT_PWM_MID - VOLTAGE_AT_PWM_MIN), 0.0f);
    }
    set_percent(percent);
  }

  void BenchPowerModule::set_percent(float percent) {
    check_initialised();
    if(percent < 0.0f || percent > 1.0f) {
      panic("percent out of range. Expected 0.0 to 1.0");
    }
    set_pwm((percent * (PWM_MAX - PWM_MIN)) + PWM_MIN);
  }

  float BenchPowerModule::read_voltage(uint samples) {
    float voltage = read_adc1(samples);
    if(voltage >= MEASURED_AT_PWM_MID) {
      return ((voltage - MEASURED_AT_PWM_MID) * (VOLTAGE_AT_PWM_MAX - VOLTAGE_AT_PWM_MID)) / (MEASURED_AT_PWM_MAX - MEASURED_AT_PWM_MID) + VOLTAGE_AT_PWM_MID;
    }
    return std::max(((voltage - MEASURED_AT_PWM_MIN) * (VOLTAGE_AT_PWM_MID - VOLTAGE_AT_PWM_MIN)) / (MEASURED_AT_PWM_MID - MEASURED_AT_PWM_MIN) + VOLTAGE_AT_PWM_MIN, 0.0f);
  }

  bool BenchPowerModule::read_power_good() {
    check_initialised();
    return gpio_get(power_good);
  }

  float BenchPowerModule::read_temperature(uint samples) {
    return read_adc2_as_temp(samples);
  }

  void BenchPowerModule::assign_monitor_action(MonitorAction callback_function) {
    monitor_action_callback = callback_function;
  }

  YukonError BenchPowerModule::monitor() {
    bool pgood = read_power_good();
    if(!pgood && halt_on_not_pgood) {
      return set_error(YukonError::FAULT, "Power is not good! Turning off output");
    }

    float temperature_now = read_temperature();
    if(temperature_now > temperature_limit) {
      return set_error(YukonError::OVER_TEMPERATURE, "Temperature of %sC exceeded the set limit of %sC! Turning off output",
                       FloatRepr(temperature_now).c_str(), FloatRepr(temperature_limit).c_str());
    }

    float voltage_now = read_voltage();

    if(last_pgood && !pgood) {
      warn("Power is not good");
    }
    else if(!last_pgood && pgood) {
      warn("Power is good");
    }

    // Run some user action based on the latest readings
    if(monitor_action_callback != nullptr) {
      monitor_action_callback(pgood, temperature_now, voltage_now);
    }

    last_pgood = pgood;
    readings.power_good = readings.power_good && pgood;
    readings.voltage_out.add(voltage_now);
    readings.temperature.add(temperature_now);
    count_avg++;
    return YukonError::NONE;
  }

  void BenchPowerModule::print_readings() const {
    printf("[Slot%u] ", slot != nullptr ? slot->ID : 0);
    print_reading("PGood", readings.power_good);
    readings.voltage_out.print("Vo");
    readings.temperature.print("T");
  }

  void BenchPowerModule::process_readings() {
    readings.voltage_out.process(count_avg);
    readings.temperature.process(count_avg);
    count_avg = 0;    // Clear the count to prevent process readings acting more than once
  }

  void BenchPowerModule::clear_readings() {
    readings.power_good = true;
    readings.voltage_out.clear();
    readings.temperature.clear();
    count_avg = 0;
  }

}
