// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#pragma once

#include <optional>
#include "rgbled.hpp"
#include "common.hpp"

namespace pimoroni {

  class PotModule : public YukonModule {
  public:
    static const ModuleType TYPE;
    static bool is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3);

    // The LED's red, green and blue pins, for a program driving them itself when init_rgb is false
    uint led_pins[3] = {};

  private:
    bool init_rgb;
    std::optional<RGBLED> led;

  public:
    // init_rgb= false leaves the LED pins for the program to drive, such as from a PWMCluster
    PotModule(bool init_rgb = true);

    const ModuleType& type() const override { return TYPE; }
    uint8_t pwm_fast_pins() const override { return init_rgb ? (FAST_PIN_1 | FAST_PIN_2 | FAST_PIN_3) : 0; }
    void initialise(const Slot& slot, Yukon& yukon) override;
    void reset() override;

    void set_rgb(uint8_t r, uint8_t g, uint8_t b);
    void set_hsv(float h, float s, float v);

    // Read the potentiometer's position, from 0.0 at one end of its travel to 1.0 at the other
    float read(uint samples = 1);
  };

}
