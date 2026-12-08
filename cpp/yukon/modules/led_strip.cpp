// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cstdio>
#include "hardware/gpio.h"
#include "led_strip.hpp"
#include "../float_repr.hpp"

namespace pimoroni {

  const ModuleType LEDStripModule::TYPE = { "LED Strip", LEDStripModule::is_module };

  // | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
  // |-------|-------|-------|-------|-------|----------------------|-----------------------------|
  // | LOW   | ALL   | 1     | 1     | 1     | LED Strip            |                             |
  bool LEDStripModule::is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3) {
    (void)adc2_level;
    return adc1_level == ADC_LOW && slow1 == IO_HIGH && slow2 == IO_HIGH && slow3 == IO_HIGH;
  }

  LEDStripModule::LEDStripModule(uint strip_type, uint pio, uint sm, uint num_leds, float brightness, bool halt_on_not_pgood,
                                 float temperature_limit)
    : halt_on_not_pgood(halt_on_not_pgood)
    , temperature_limit(std::min(temperature_limit, TEMPERATURE_THRESHOLD))
    , brightness(brightness) {
    setup(strip_type, pio, sm, num_leds, num_leds, false);
  }

  LEDStripModule::LEDStripModule(uint strip_type, uint pio, uint sm, const uint (&num_leds)[2], float brightness, bool halt_on_not_pgood,
                                 float temperature_limit)
    : halt_on_not_pgood(halt_on_not_pgood)
    , temperature_limit(std::min(temperature_limit, TEMPERATURE_THRESHOLD))
    , brightness(brightness) {
    setup(strip_type, pio, sm, num_leds[0], num_leds[1], true);
  }

  void LEDStripModule::setup(uint strip_type, uint pio, uint sm, uint num_leds_1, uint num_leds_2, bool dual_lengths) {
    if(strip_type > DOTSTAR) {
      panic("strip_type out of range. Expected 0 (NEOPIXEL), 1 (DUAL_NEOPIXEL) or 2 (DOTSTAR)");
    }
    if(pio > 1) {
      panic("pio out of range. Expected 0 or 1");
    }
    if(sm > 3) {
      panic("sm out of range. Expected 0 to 3");
    }
    if(dual_lengths && strip_type != DUAL_NEOPIXEL) {
      panic("num_leds should not be a list for the NEOPIXEL and DOTSTAR strip types");
    }
    if(num_leds_1 == 0 || num_leds_2 == 0) {
      panic("num_leds out of range. Expected greater than 0");
    }
    if(strip_type == DOTSTAR && (brightness < 0.0f || brightness > 1.0f)) {
      panic("brightness out of range. Expected 0.0 to 1.0");
    }

    this->strip_type = strip_type;
    pio_index = pio;
    this->sm = sm;
    num_leds[0] = num_leds_1;
    num_leds[1] = num_leds_2;

    const char* suffix = strip_type == NEOPIXEL ? " (NeoPixel)" : strip_type == DUAL_NEOPIXEL ? " (Dual NeoPixel)" : " (DotStar)";
    snprintf(module_name, sizeof(module_name), "%s%s", TYPE.NAME, suffix);
  }

  void LEDStripModule::initialise(const Slot& slot, Yukon& yukon) {
    PIO pio = pio_index == 0 ? pio0 : pio1;

    // Create the strip driver objects
    if(strip_type == NEOPIXEL) {
      ws2812_strips[0].emplace(num_leds[0], pio, sm, slot.FAST4);
    }
    else if(strip_type == DUAL_NEOPIXEL) {
      ws2812_strips[0].emplace(num_leds[0], pio, sm, slot.FAST4);
      ws2812_strips[1].emplace(num_leds[1], pio, (sm + 1) % 4, slot.FAST3);
    }
    else {
      apa102_strip.emplace(num_leds[0], pio, sm, slot.FAST4, slot.FAST3);
      apa102_strip->set_brightness((uint8_t)(brightness * 31));
    }

    // Store the power control pins
    power_good = slot.FAST1;
    power_en = slot.FAST2;

    // Pass the slot up to the parent now that module specific initialisation has finished
    YukonModule::initialise(slot, yukon);
  }

  void LEDStripModule::reset() {
    init_fast_output(power_en, false);
    init_fast_input(power_good, true);
  }

  uint LEDStripModule::num_strips() const {
    return strip_type == DUAL_NEOPIXEL ? 2 : 1;
  }

  plasma::WS2812& LEDStripModule::strip() {
    check_initialised();
    if(strip_type != NEOPIXEL) {
      panic("strip is only accessible with the NEOPIXEL strip_type");
    }
    return *ws2812_strips[0];
  }

  plasma::WS2812& LEDStripModule::strip1() {
    check_initialised();
    if(strip_type != DUAL_NEOPIXEL) {
      panic("strip1 is only accessible with the DUAL_NEOPIXEL strip_type");
    }
    return *ws2812_strips[0];
  }

  plasma::WS2812& LEDStripModule::strip2() {
    check_initialised();
    if(strip_type != DUAL_NEOPIXEL) {
      panic("strip2 is only accessible with the DUAL_NEOPIXEL strip_type");
    }
    return *ws2812_strips[1];
  }

  plasma::APA102& LEDStripModule::dotstar_strip() {
    check_initialised();
    if(strip_type != DOTSTAR) {
      panic("dotstar_strip is only accessible with the DOTSTAR strip_type");
    }
    return *apa102_strip;
  }

  void LEDStripModule::enable() {
    check_initialised();
    gpio_put(power_en, true);
  }

  void LEDStripModule::disable() {
    check_initialised();
    gpio_put(power_en, false);
  }

  bool LEDStripModule::is_enabled() {
    check_initialised();
    return gpio_get_out_level(power_en);
  }

  bool LEDStripModule::read_power_good() {
    check_initialised();
    return gpio_get(power_good);
  }

  float LEDStripModule::read_temperature(uint samples) {
    return read_adc2_as_temp(samples);
  }

  void LEDStripModule::assign_monitor_action(MonitorAction callback_function) {
    monitor_action_callback = callback_function;
  }

  YukonError LEDStripModule::monitor() {
    bool pgood = read_power_good();
    if(!pgood && halt_on_not_pgood) {
      return set_error(YukonError::FAULT, "Power is not good! Turning off output");
    }

    float temperature_now = read_temperature();
    if(temperature_now > temperature_limit) {
      return set_error(YukonError::OVER_TEMPERATURE, "Temperature of %sC exceeded the set limit of %sC! Turning off output",
                       FloatRepr(temperature_now).c_str(), FloatRepr(temperature_limit).c_str());
    }

    if(last_pgood && !pgood) {
      warn("Power is not good");
    }
    else if(!last_pgood && pgood) {
      warn("Power is good");
    }

    // Run some user action based on the latest readings
    if(monitor_action_callback != nullptr) {
      monitor_action_callback(pgood, temperature_now);
    }

    last_pgood = pgood;
    readings.power_good = readings.power_good && pgood;
    readings.temperature.add(temperature_now);
    count_avg++;
    return YukonError::NONE;
  }

  void LEDStripModule::print_readings() const {
    printf("[Slot%u] ", slot != nullptr ? slot->ID : 0);
    print_reading("PGood", readings.power_good);
    readings.temperature.print("T");
  }

  void LEDStripModule::process_readings() {
    readings.temperature.process(count_avg);
    count_avg = 0;    // Clear the count to prevent process readings acting more than once
  }

  void LEDStripModule::clear_readings() {
    readings.power_good = true;
    readings.temperature.clear();
    count_avg = 0;
  }

}
