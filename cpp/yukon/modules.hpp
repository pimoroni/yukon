// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// The module classes the C++ library provides, and the order detection checks them in. Where two
// modules could claim the same address, the one listed first is detected. The order follows the
// Python library's KNOWN_MODULES.

#pragma once

#include "modules/common.hpp"
#include "modules/audio_amp.hpp"
#include "modules/bench_power.hpp"
#include "modules/big_motor.hpp"
#include "modules/dual_motor.hpp"
#include "modules/dual_output.hpp"
#include "modules/led_strip.hpp"
#include "modules/mech_key.hpp"
#include "modules/micro_sd.hpp"
#include "modules/potentiometer.hpp"
#include "modules/proto.hpp"
#include "modules/quad_servo_direct.hpp"
#include "modules/quad_servo_reg.hpp"
#include "modules/rm2_wireless.hpp"
#include "modules/serial_servo.hpp"

namespace pimoroni {

  inline const ModuleType* const KNOWN_MODULES[] = {
    &AudioAmpModule::TYPE,
    &BenchPowerModule::TYPE,
    &BigMotorModule::TYPE,
    &DualMotorModule::TYPE,
    &DualOutputModule::TYPE,
    &LEDStripModule::TYPE,
    &MechKeyModule::TYPE,
    &MicroSDModule::TYPE,
    &PotModule::TYPE,
    &ProtoPotModule::TYPE,
    &QuadServoDirectModule::TYPE,
    &QuadServoRegModule::TYPE,
    &RM2WirelessModule::TYPE,
    &SerialServoModule::TYPE,
  };

}
