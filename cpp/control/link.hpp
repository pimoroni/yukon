// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// The links to the computer, which run on core 1. Core 1 owns USB, presenting a serial port for the
// protocol and another for log text, and a UART on the expansion header made with PIO. It passes
// whole lines to core 0 and text back through queues. Core 0's printf output goes to the log port,
// so only core 1 ever calls TinyUSB or touches the UART.

#pragma once

#include "protocol.hpp"

namespace yukon_control {

  // The ways a computer can reach the firmware
  enum class Transport : uint8_t {
    USB,                                  // The USB protocol port
    UART                                  // The PIO UART on the expansion header
  };

  constexpr unsigned UART_TX_PIN = 26;
  constexpr unsigned UART_RX_PIN = 27;
  constexpr uint32_t DEFAULT_BAUD = 115200;
  constexpr uint32_t MIN_BAUD = 9600;
  constexpr uint32_t MAX_BAUD = 1000000;

  // A line from the computer, or news of the computer going away
  struct Line {
    enum Kind : uint8_t {
      TEXT,                               // A complete line, in text
      TOO_LONG,                           // A line over LINE_LIMIT, which was discarded
      DISCONNECTED                        // The computer closed the USB protocol port
    };

    Kind kind = TEXT;
    Transport transport = Transport::USB;
    char text[LINE_LIMIT + 1];
  };

  constexpr size_t OUTPUT_LIMIT = 256;    // The longest reply, event or stream sample, with its null terminator

  // Start core 1 and route printf to the log port. Call before anything prints.
  void start_link();

  // Take the next line from the computer, from either transport. Returns false when there is none.
  bool next_line(Line& line);

  // Send a reply or event, waiting for room in the transport's queue. Core 1 empties the USB queue
  // even with the port closed, and the UART's at its baud rate, so the wait is short.
  void send_line(const char* text, Transport transport);

  // Send a stream sample, which is dropped if the transport's queue is full. Returns false when it
  // was dropped.
  bool send_sample_line(const char* text, Transport transport);

  // Change the UART's baud rate once everything already queued for it has been sent
  void set_uart_baud(uint32_t baud);

}
