// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// The link to the computer, which runs on core 1. It owns USB, presenting a serial port for the
// protocol and another for log text, and passes whole lines to core 0 and text back through two
// queues. Core 0's printf output goes to the log port, so only core 1 ever calls TinyUSB.

#pragma once

#include "protocol.hpp"

namespace yukon_control {

  // A line from the computer, or news of the computer going away
  struct Line {
    enum Kind : uint8_t {
      TEXT,                               // A complete line, in text
      TOO_LONG,                           // A line over LINE_LIMIT, which was discarded
      DISCONNECTED                        // The computer closed the protocol port
    };

    Kind kind = TEXT;
    char text[LINE_LIMIT + 1];
  };

  constexpr size_t OUTPUT_LIMIT = 256;    // The longest reply, event or stream sample, with its null terminator

  // Start core 1 and route printf to the log port. Call before anything prints.
  void start_link();

  // Take the next line from the computer. Returns false when there is none.
  bool next_line(Line& line);

  // Send a reply or event, waiting for room in the queue to core 1. Core 1 empties the queue even
  // while no computer has the port open, so the wait is short.
  void send_line(const char* text);

  // Send a stream sample, which is dropped if the queue to core 1 is full. Returns false when it
  // was dropped.
  bool send_sample_line(const char* text);

}
