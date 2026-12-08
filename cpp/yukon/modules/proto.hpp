// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#pragma once

#include "common.hpp"

namespace pimoroni {

  // A Proto module with a potentiometer between 3V3 and GND, its wiper on ADC1
  class ProtoPotModule : public YukonModule {
  public:
    static const ModuleType TYPE;
    static bool is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3);

    const ModuleType& type() const override { return TYPE; }

    // Read the potentiometer's position, from 0.0 at one end of its travel to 1.0 at the other
    float read();
  };

  // A Proto module with a potentiometer between 3V3 and GND, its wiper on ADC2. This shares an
  // address with ProtoPotModule, so a program adds it with add_known_module(ProtoPotModule2::TYPE, true)
  class ProtoPotModule2 : public YukonModule {
  public:
    static const ModuleType TYPE;
    static bool is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3);

    // The resistance in ohms of the pull-up on ADC2
    static constexpr float PULLUP = 5100.0f;

  private:
    float sum;
    float const_a;
    float const_b;
    float const_c;

  public:
    // Construct the module for a potentiometer whose full resistance is pot_resistance ohms
    ProtoPotModule2(float pot_resistance);

    const ModuleType& type() const override { return TYPE; }

    // Read the potentiometer's position, from 0.0 at one end of its travel to 1.0 at the other
    float read();
  };

}
