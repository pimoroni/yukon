// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#pragma once

#include "common.hpp"

namespace pimoroni {

  class RM2WirelessModule : public YukonModule {
  public:
    static const ModuleType TYPE;
    static bool is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3);

    // The wireless chip's rated maximum for its SPI bus, and what it runs at here
    static constexpr uint MAX_BUS_FREQUENCY = 50000000;

    // The smallest divisor the bus is given, matching the SDK's own default
    static constexpr uint MIN_CLOCK_DIVISOR = 2;

    const ModuleType& type() const override { return TYPE; }

    // Move the wireless chip's bus onto the slot's fast pins, set its rate from the system clock, and
    // start the Pico SDK's wireless driver with cyw43_arch_init(). The program then uses the SDK's
    // cyw43_arch functions, such as cyw43_arch_enable_sta_mode(), which powers the chip up. Needs the
    // yukon_wireless target linked.
    void initialise(const Slot& slot, Yukon& yukon) override;
  };

}
