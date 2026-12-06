// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include "rm2_wireless.hpp"
#include "pico/stdlib.h"

#if YUKON_WIRELESS
#include "hardware/clocks.h"
#include "pico/cyw43_arch.h"
#include "pico/cyw43_driver.h"
#endif

namespace pimoroni {

  const ModuleType RM2WirelessModule::TYPE = { "RM2 Wireless", RM2WirelessModule::is_module };

  // | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
  // |-------|-------|-------|-------|-------|----------------------|-----------------------------|
  // | LOW   | FLOAT | 1     | 0     | 1     | RM2 Wireless         |                             |
  bool RM2WirelessModule::is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3) {
    return adc1_level == ADC_LOW && adc2_level == ADC_FLOAT && slow1 == IO_HIGH && slow2 == IO_LOW && slow3 == IO_HIGH;
  }

  void RM2WirelessModule::initialise(const Slot& slot, Yukon& yukon) {
#if YUKON_WIRELESS
    // Move the wireless chip's bus onto this slot's fast pins, before the driver first starts. The chip
    // shares one pin for data out, data in and its host wake signal.
    uint pins[CYW43_PIN_INDEX_WL_COUNT];
    pins[CYW43_PIN_INDEX_WL_REG_ON] = slot.FAST1;
    pins[CYW43_PIN_INDEX_WL_CS] = slot.FAST2;
    pins[CYW43_PIN_INDEX_WL_CLOCK] = slot.FAST3;
    pins[CYW43_PIN_INDEX_WL_DATA_OUT] = slot.FAST4;
    pins[CYW43_PIN_INDEX_WL_DATA_IN] = slot.FAST4;
    pins[CYW43_PIN_INDEX_WL_HOST_WAKE] = slot.FAST4;
    if(cyw43_set_pins_wl(pins) != PICO_OK) {
      panic("The wireless chip has already been started, so cannot be moved to Slot%u", slot.ID);
    }

    // The PIO clocks the bus at the system clock divided by twice the divisor, so round up to keep the
    // result at or below what the chip accepts
    uint step = 2 * MAX_BUS_FREQUENCY;
    uint divisor = (clock_get_hz(clk_sys) + step - 1) / step;
    cyw43_set_pio_clkdiv_int_frac8(divisor > MIN_CLOCK_DIVISOR ? divisor : MIN_CLOCK_DIVISOR, 0);

    if(cyw43_arch_init() != 0) {
      panic("The wireless chip in Slot%u did not start", slot.ID);
    }
#else
    panic("This program was built without wireless support. Link the yukon_wireless target, and a pico_cyw43_arch library, to use the RM2 Wireless Module");
#endif

    // Pass the slot up to the parent now that module specific initialisation has finished
    YukonModule::initialise(slot, yukon);
  }

}
