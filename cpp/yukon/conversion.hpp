// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// Conversions from Yukon's shared ADC readings to volts, amps and degrees Celsius, matching the
// Python library's conversion module. The voltage and current curves take readings scaled to 16
// bits, and were calibrated by measuring ten Yukon units.

#pragma once

#include <algorithm>
#include <cmath>

namespace pimoroni {
  namespace conversion {

    //--------------------------------------------------
    // Input Voltage Conversion
    //--------------------------------------------------
    constexpr float VOLTAGE_IN_MIN = 5.0f;
    constexpr float VOLTAGE_IN_MAX = 17.0f;

    // ADC measurements were taken from 10 Yukon units, and set to the average. Raw values are included for reference
    constexpr float MEASURED_AT_VOLTAGE_IN_ZERO = 432;    // (  534,   456,   503,   395,   320,   340,   315,   382,   533,   450)
    constexpr float MEASURED_AT_VOLTAGE_IN_MIN = 13677;   // (13666, 13700, 13787, 13645, 13573, 13693, 13535, 13639, 13728, 13802)
    constexpr float MEASURED_AT_VOLTAGE_IN_MAX = 45874;   // (46159, 45798, 45906, 45767, 45688, 46068, 45580, 45784, 45776, 46215)

    constexpr float MEASURED_TO_VOLTAGE_IN_MAX_MIN = (VOLTAGE_IN_MAX - VOLTAGE_IN_MIN) / (MEASURED_AT_VOLTAGE_IN_MAX - MEASURED_AT_VOLTAGE_IN_MIN);
    constexpr float MEASURED_TO_VOLTAGE_IN_MIN_ZERO = VOLTAGE_IN_MIN / (MEASURED_AT_VOLTAGE_IN_MIN - MEASURED_AT_VOLTAGE_IN_ZERO);

    inline float u16_to_voltage_in(float u16) {
      if(u16 >= MEASURED_AT_VOLTAGE_IN_MIN) {
        return ((u16 - MEASURED_AT_VOLTAGE_IN_MIN) * MEASURED_TO_VOLTAGE_IN_MAX_MIN) + VOLTAGE_IN_MIN;
      }
      return std::max((u16 - MEASURED_AT_VOLTAGE_IN_ZERO) * MEASURED_TO_VOLTAGE_IN_MIN_ZERO, 0.0f);
    }


    //--------------------------------------------------
    // Output Voltage Conversion
    //--------------------------------------------------
    constexpr float VOLTAGE_OUT_MIN = 5.0f;
    constexpr float VOLTAGE_OUT_MAX = 17.0f;

    // ADC measurements were taken from 10 Yukon units, and set to the average. Raw values are included for reference
    constexpr float MEASURED_AT_VOLTAGE_OUT_ZERO = 579;   // (  695,   608,   667,   552,   475,   491,   470,   539,   692,   605)
    constexpr float MEASURED_AT_VOLTAGE_OUT_MIN = 13760;  // (13920, 13758, 13830, 13779, 13687, 13670, 13646, 13765, 13762, 13780)
    constexpr float MEASURED_AT_VOLTAGE_OUT_MAX = 45636;  // (45888, 45575, 45627, 45809, 45651, 45577, 45469, 45802, 45346, 45615)

    constexpr float MEASURED_TO_VOLTAGE_OUT_MAX_MIN = (VOLTAGE_OUT_MAX - VOLTAGE_OUT_MIN) / (MEASURED_AT_VOLTAGE_OUT_MAX - MEASURED_AT_VOLTAGE_OUT_MIN);
    constexpr float MEASURED_TO_VOLTAGE_OUT_MIN_ZERO = VOLTAGE_OUT_MIN / (MEASURED_AT_VOLTAGE_OUT_MIN - MEASURED_AT_VOLTAGE_OUT_ZERO);

    inline float u16_to_voltage_out(float u16) {
      if(u16 >= MEASURED_AT_VOLTAGE_OUT_MIN) {
        return ((u16 - MEASURED_AT_VOLTAGE_OUT_MIN) * MEASURED_TO_VOLTAGE_OUT_MAX_MIN) + VOLTAGE_OUT_MIN;
      }
      return std::max((u16 - MEASURED_AT_VOLTAGE_OUT_ZERO) * MEASURED_TO_VOLTAGE_OUT_MIN_ZERO, 0.0f);
    }


    //--------------------------------------------------
    // Current Conversion
    //--------------------------------------------------
    constexpr float CURRENT_MIN = 0.03f;
    constexpr float CURRENT_MID = 1.0f;
    constexpr float CURRENT_MAX = 15.0f;

    // ADC measurements were taken from 10 Yukon units, and set to the average. Raw values are included for reference
    constexpr float MEASURED_AT_CURRENT_MIN = 397;    // (  522,   439,   472,   350,   317,   315,   287,   356,   491,   422)
    constexpr float MEASURED_AT_CURRENT_MID = 1015;   // ( 1172,  1054,  1040,  1030,   928,   948,   916,   899,  1066,  1094)
    constexpr float MEASURED_AT_CURRENT_MAX = 14255;  // (14544, 14257, 14445, 14155, 13937, 14067, 14205, 14153, 14372, 14414)

    constexpr float MEASURED_TO_CURRENT_MAX_MID = (CURRENT_MAX - CURRENT_MID) / (MEASURED_AT_CURRENT_MAX - MEASURED_AT_CURRENT_MID);

    // A single line through the mid and max points, which overreports low current draws. A second
    // segment below the mid point would underreport them.
    inline float u16_to_current(float u16) {
      return std::max(((u16 - MEASURED_AT_CURRENT_MID) * MEASURED_TO_CURRENT_MAX_MID) + CURRENT_MID, 0.0f);
    }


    //--------------------------------------------------
    // Temperature Conversion
    //--------------------------------------------------
    constexpr float ADC_REF = 3.3f;
    constexpr float ZERO_TEMP = 273.15f;
    constexpr float ROOM_TEMP = ZERO_TEMP + 25.0f;
    constexpr float PULLUP_RESISTANCE = 5100.0f;
    constexpr float RESISTANCE_AT_ROOM_TEMP = 10000.0f;
    constexpr float BETA = 3435.0f;

    // Convert a thermistor's voltage under a 5.1k pull-up to degrees Celsius, with the beta equation
    inline float analog_to_temp(float sense) {
      float r_thermistor = sense / ((ADC_REF - sense) / PULLUP_RESISTANCE);
      float t_kelvin = (BETA * ROOM_TEMP) / (BETA + (ROOM_TEMP * logf(r_thermistor / RESISTANCE_AT_ROOM_TEMP)));
      return t_kelvin - ZERO_TEMP;
    }

  }
}
