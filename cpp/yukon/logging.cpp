// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include <cstdarg>
#include <cstdio>
#include "logging.hpp"

namespace pimoroni {
  namespace logging {

    Level level = LOG_INFO;

    void warn(const char* format, ...) {
      if(level >= LOG_WARN) {
        va_list args;
        va_start(args, format);
        vprintf(format, args);
        va_end(args);
      }
    }

    void info(const char* format, ...) {
      if(level >= LOG_INFO) {
        va_list args;
        va_start(args, format);
        vprintf(format, args);
        va_end(args);
      }
    }

    void debug(const char* format, ...) {
      if(level >= LOG_DEBUG) {
        va_list args;
        va_start(args, format);
        vprintf(format, args);
        va_end(args);
      }
    }

  }
}
