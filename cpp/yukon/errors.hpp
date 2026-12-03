// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// The errors a Yukon operation can return, one for each exception the Python library raises. The
// C++ library is built without exceptions. A call that can fail at run time returns one of these,
// and the Yukon holds a message describing it.

#pragma once

#include <cstdint>

namespace pimoroni {

  enum class YukonError : uint8_t {
    NONE = 0,
    OVER_VOLTAGE,       // A voltage exceeded safe levels
    UNDER_VOLTAGE,      // A voltage fell below safe levels
    OVER_CURRENT,       // A current exceeded safe levels
    OVER_TEMPERATURE,   // A temperature exceeded safe levels
    FAULT,              // A part of the system reported a fault
    VERIFICATION,       // The fitted modules did not match those registered
    TIMEOUT             // An operation took too long to complete
  };

  // Get the Python exception name for an error, such as "OverVoltageError"
  const char* error_name(YukonError error);

}
