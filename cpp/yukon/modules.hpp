// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// The module classes the C++ library provides, and the order detection checks them in. Where two
// modules could claim the same address, the one listed first is detected.

#pragma once

#include "modules/common.hpp"
#include "modules/mech_key.hpp"
#include "modules/potentiometer.hpp"

namespace pimoroni {

  inline const ModuleType* const KNOWN_MODULES[] = {
    &MechKeyModule::TYPE,
    &PotModule::TYPE,
  };

}
