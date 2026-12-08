// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include "errors.hpp"

namespace pimoroni {

  const char* error_name(YukonError error) {
    switch(error) {
      case YukonError::NONE:              return "None";
      case YukonError::OVER_VOLTAGE:      return "OverVoltageError";
      case YukonError::UNDER_VOLTAGE:     return "UnderVoltageError";
      case YukonError::OVER_CURRENT:      return "OverCurrentError";
      case YukonError::OVER_TEMPERATURE:  return "OverTemperatureError";
      case YukonError::FAULT:             return "FaultError";
      case YukonError::VERIFICATION:      return "VerificationError";
      case YukonError::TIMEOUT:           return "TimeoutError";
    }
    return "Unknown";
  }

}
