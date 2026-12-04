// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include <cmath>
#include "proto.hpp"

namespace pimoroni {

  //--------------------------------------------------
  // ProtoPotModule
  //--------------------------------------------------
  const ModuleType ProtoPotModule::TYPE = { "Proto Potentiometer", ProtoPotModule::is_module };

  // | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
  // |-------|-------|-------|-------|-------|----------------------|-----------------------------|
  // | LOW   | HIGH  | 1     | 1     | 0     | Proto Potentiometer  | Pot in low position         |
  // | FLOAT | HIGH  | 1     | 1     | 0     | Proto Potentiometer  | Pot in middle position      |
  // | HIGH  | HIGH  | 1     | 1     | 0     | Proto Potentiometer  | Pot in high position        |
  bool ProtoPotModule::is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3) {
    (void)adc1_level;
    return adc2_level == ADC_HIGH && slow1 == IO_HIGH && slow2 == IO_HIGH && slow3 == IO_LOW;
  }

  float ProtoPotModule::read() {
    return read_adc1() / 3.3f;
  }


  //--------------------------------------------------
  // ProtoPotModule2
  //--------------------------------------------------
  const ModuleType ProtoPotModule2::TYPE = { "Proto Potentiometer 2", ProtoPotModule2::is_module };

  // | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
  // |-------|-------|-------|-------|-------|----------------------|-----------------------------|
  // | FLOAT | LOW   | 1     | 1     | 0     | Proto Potentiometer  | Pot in low position         |
  // | FLOAT | FLOAT | 1     | 1     | 0     | Proto Potentiometer  | Pot in middle position      |
  // | FLOAT | HIGH  | 1     | 1     | 0     | Proto Potentiometer  | Pot in high position        |
  bool ProtoPotModule2::is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3) {
    (void)adc2_level;
    return adc1_level == ADC_FLOAT && slow1 == IO_HIGH && slow2 == IO_HIGH && slow3 == IO_LOW;
  }

  ProtoPotModule2::ProtoPotModule2(float pot_resistance) {
    // Normalise the pull-up resistance
    float pu = PULLUP / pot_resistance;

    // Pre-calculate the terms of read() that do not depend on the ADC reading
    sum = pu + 1.0f;
    const_a = (4.0f * pu) + 1.0f;
    const_b = (6.0f * pu) + 2.0f;
    const_c = (pu * pu) + (2.0f * pu) + 1.0f;
  }

  float ProtoPotModule2::read() {
    // The pull-up on ADC2 sits in parallel with the potentiometer's upper section, so the voltage
    // is not linear in the wiper's position. Taking the lower section r and the pull-up p as
    // fractions of the potentiometer's resistance, the normalised voltage is
    // o = r / (1 / (1 / (1 - r) + 1 / p) + r). The return line solves this quadratic for r.
    float out = read_adc2() / 3.3f;

    // Check if the reading is at full scale, where the equation divides zero by zero
    if(out >= 1.0f) {
      return 1.0f;    // The equation's limit, with the wiper at the top of the potentiometer
    }
    return (-out + sum - sqrtf((const_a * (out * out)) - (const_b * out) + const_c)) / (2.0f * (-out + 1.0f));
  }

}
