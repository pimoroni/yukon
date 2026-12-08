// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// Levelled printing for the Yukon library, matching the Python library's logging module. Each
// function takes a printf format and prints nothing when the level is below its own.

#pragma once

#include <cstdint>

namespace pimoroni {
  namespace logging {

    enum Level : uint8_t {
      LOG_NONE = 0,
      LOG_WARN = 1,
      LOG_INFO = 2,
      LOG_DEBUG = 3
    };

    // The current level. Each function prints only when this is at or above its own level.
    extern Level level;

    void warn(const char* format, ...) __attribute__((format(printf, 1, 2)));
    void info(const char* format, ...) __attribute__((format(printf, 1, 2)));
    void debug(const char* format, ...) __attribute__((format(printf, 1, 2)));

  }
}
