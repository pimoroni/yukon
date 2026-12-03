// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include "mech_key.hpp"

namespace pimoroni {

  const ModuleType MechKeyModule::TYPE = { "Mechanical Key + RGB", MechKeyModule::is_module };

  // | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
  // |-------|-------|-------|-------|-------|----------------------|-----------------------------|
  // | HIGH  | FLOAT | 1     | 0     | 0     | Mechanical Key + RGB |                             |
  bool MechKeyModule::is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3) {
    return adc1_level == ADC_HIGH && adc2_level == ADC_FLOAT && slow1 == IO_HIGH && slow2 == IO_LOW && slow3 == IO_LOW;
  }

  MechKeyModule::MechKeyModule(bool init_rgb)
    : init_rgb(init_rgb) {
  }

  void MechKeyModule::initialise(const Slot& slot, Yukon& yukon) {
    // Set up the key pin
    key_pin = slot.FAST4;
    gpio_init(key_pin);
    gpio_set_dir(key_pin, GPIO_IN);
    gpio_pull_up(key_pin);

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

  void MechKeyModule::reset() {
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

  void MechKeyModule::set_rgb(uint8_t r, uint8_t g, uint8_t b) {
    check_initialised();
    if(!init_rgb) {
      panic("set_rgb is only usable if init_rgb was true during initialisation");
    }
    led->set_rgb(r, g, b);
  }

  void MechKeyModule::set_hsv(float h, float s, float v) {
    check_initialised();
    if(!init_rgb) {
      panic("set_hsv is only usable if init_rgb was true during initialisation");
    }
    led->set_hsv(h, s, v);
  }

  bool MechKeyModule::is_pressed() {
    check_initialised();
    return !gpio_get(key_pin);
  }

}
