// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#pragma once

#include <optional>
#include "hardware/uart.h"
#include "common.hpp"

namespace pimoroni {

  // The pair of buffers that connect a servo bus's single data line to either the UART's transmit pin
  // or its receive pin
  class Duplexer {
  private:
    uint tx_to_data_en;
    uint data_to_rx_en;
    bool active_low;

  public:
    Duplexer(uint tx_to_data, uint rx_to_data, bool active_low = false);

    // Set up both buffer enable pins as outputs, with neither buffer connected
    void reset();

    void send_on_data();
    void receive_on_data();
  };

  class SerialServoModule : public YukonModule {
  public:
    static const ModuleType TYPE;
    static bool is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3);

    static constexpr uint DEFAULT_BAUDRATE = 115200;

  private:
    uint baudrate;
    uart_inst_t* uart_peripheral = nullptr;
    std::optional<Duplexer> data_duplexer;

  public:
    SerialServoModule(uint baudrate = DEFAULT_BAUDRATE);

    const ModuleType& type() const override { return TYPE; }
    void peripherals(const Slot& slot, PeripheralClaims& claims) const override;
    void initialise(const Slot& slot, Yukon& yukon) override;
    void reset() override;

    // The UART the servo bus runs on, for passing to a servo class such as LXServo
    uart_inst_t* uart();

    // The buffers that switch the servo bus between sending and receiving, for passing with uart()
    Duplexer& duplexer();

  private:
    // The UART a slot's fast pins reach, UART0 for Slots 1, 4 and 5, and UART1 for Slots 2, 3 and 6
    static uint uart_index(const Slot& slot);
  };

}
