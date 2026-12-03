// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include "potentiometer.hpp"
#include "tca9555.h"

namespace pimoroni {

  const ModuleType PotModule::TYPE = { "Potentiometer + RGB", PotModule::is_module };

  // | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
  // |-------|-------|-------|-------|-------|----------------------|-----------------------------|
  // | HIGH  | LOW   | 1     | 1     | 0     | Potentiometer + RGB  |                             |
  bool PotModule::is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3) {
    return adc1_level == ADC_HIGH && adc2_level == ADC_LOW && slow1 == IO_HIGH && slow2 == IO_HIGH && slow3 == IO_LOW;
  }

  PotModule::PotModule(bool init_rgb)
    : init_rgb(init_rgb) {
  }

  void PotModule::initialise(const Slot& slot, Yukon& yukon) {
    // Drive one end of the potentiometer low and the other high, so its wiper spans the ADC's range
    tca_gpio_set_output(slot.SLOW1, true);
    tca_gpio_set_config(slot.SLOW1, true);
    tca_gpio_set_output(slot.SLOW2, false);
    tca_gpio_set_config(slot.SLOW2, true);

    // Store the LED pins
    led_pins[0] = slot.FAST1;
    led_pins[1] = slot.FAST2;
    led_pins[2] = slot.FAST3;

    if(init_rgb) {
      led.emplace(led_pins[0], led_pins[1], led_pins[2], Polarity::ACTIVE_LOW);
    }

    // Pass the slot up to the parent now that module specific initialisation has finished
    YukonModule::initialise(slot, yukon);
  }

  void PotModule::reset() {
    if(init_rgb) {
      led->set_rgb(0, 0, 0);
    }
    else {
      // Drive the LED pins high, their off level, since a program driving them itself,
      // such as from a PWMCluster, would otherwise leave the LED showing its last colour
      for(uint pin : led_pins) {
        gpio_init(pin);
        gpio_put(pin, true);
        gpio_set_dir(pin, GPIO_OUT);
      }
    }
  }

  void PotModule::set_rgb(uint8_t r, uint8_t g, uint8_t b) {
    check_initialised();
    if(!init_rgb) {
      panic("set_rgb is only usable if init_rgb was true during initialisation");
    }
    led->set_rgb(r, g, b);
  }

  void PotModule::set_hsv(float h, float s, float v) {
    check_initialised();
    if(!init_rgb) {
      panic("set_hsv is only usable if init_rgb was true during initialisation");
    }
    led->set_hsv(h, s, v);
  }

  float PotModule::read(uint samples) {
    return read_adc1(samples) / 3.3f;
  }

}
