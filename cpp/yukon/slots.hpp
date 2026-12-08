// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// Yukon's six module slots and the board's other pins, as the Python library and the firmware's
// pins.csv define them. Each slot has four fast IO on RP2040 GPIO, three slow IO on the two TCA9555
// expanders, and two analog inputs reached through the shared ADC's multiplexers.
//
// Expander pins are numbered 0 to 31 across both chips, for the driver's tca_gpio_ functions. Pins
// 0 to 15 are on the first chip and 16 to 31 on the second.

#pragma once

#include "pico/types.h"

namespace pimoroni {

  struct Slot {
    uint ID;                // 1 to 6
    uint FAST1;             // GPIO numbers
    uint FAST2;
    uint FAST3;
    uint FAST4;
    uint SLOW1;             // Expander pin numbers
    uint SLOW2;
    uint SLOW3;
    uint ADC1_ADDR;         // Shared ADC multiplexer addresses
    uint ADC2_THERM_ADDR;
  };

  inline constexpr Slot SLOT1 = { 1,  0,  1,  2,  3,   3,  4,  5,   0,  3 };
  inline constexpr Slot SLOT2 = { 2,  4,  5,  6,  7,   0,  1,  2,   1,  6 };
  inline constexpr Slot SLOT3 = { 3,  8,  9, 10, 11,   8,  9, 10,   4,  2 };
  inline constexpr Slot SLOT4 = { 4, 12, 13, 14, 15,  23, 21, 22,   5,  7 };
  inline constexpr Slot SLOT5 = { 5, 16, 17, 18, 19,  31, 30, 29,   8, 11 };
  inline constexpr Slot SLOT6 = { 6, 20, 21, 22, 23,  26, 28, 27,   9, 10 };

  constexpr uint NUM_SLOTS = 6;
  inline constexpr const Slot* SLOTS[NUM_SLOTS] = { &SLOT1, &SLOT2, &SLOT3, &SLOT4, &SLOT5, &SLOT6 };

  namespace yukon_pins {
    // GPIO
    constexpr uint SDA = 24;
    constexpr uint SCL = 25;
    constexpr uint GP26 = 26;
    constexpr uint GP27 = 27;
    constexpr uint INT = 28;
    constexpr uint SHARED_ADC = 29;

    // Expander pins
    constexpr uint MAIN_EN = 6;
    constexpr uint USER_SW = 7;
    constexpr uint ADC_MUX_EN_2 = 11;
    constexpr uint ADC_ADDR_1 = 12;
    constexpr uint ADC_ADDR_2 = 13;
    constexpr uint ADC_ADDR_3 = 14;
    constexpr uint ADC_MUX_EN_1 = 15;
    constexpr uint LCD_BL = 16;
    constexpr uint SW_A = 17;
    constexpr uint SW_B = 18;
    constexpr uint LED_A = 19;
    constexpr uint LED_B = 20;
    constexpr uint LCD_DC = 24;
    constexpr uint LCD_CS = 25;
  }

}
