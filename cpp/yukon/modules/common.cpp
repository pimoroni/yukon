// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include "common.hpp"
#include "../conversion.hpp"
#include "../yukon.hpp"

namespace pimoroni {

  const ModuleType YukonModule::TYPE = { "Unknown", YukonModule::is_module };

  // | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
  // |-------|-------|-------|-------|-------|----------------------|-----------------------------|
  // | FLOAT | HIGH  | 1     | 1     | 1     | Empty                |                             |
  bool YukonModule::is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3) {
    return adc1_level != ADC_FLOAT || adc2_level != ADC_HIGH || slow1 != IO_HIGH || slow2 != IO_HIGH || slow3 != IO_HIGH;
  }

  void YukonModule::initialise(const Slot& slot, Yukon& yukon) {
    this->slot = &slot;
    this->yukon = &yukon;

    reset();
  }

  bool YukonModule::is_initialised() const {
    return slot != nullptr;
  }

  void YukonModule::deregister() {
    slot = nullptr;
    yukon = nullptr;
  }

  void YukonModule::check_initialised() const {
    if(!is_initialised()) {
      panic("'%s' module not initialised. Register it with Yukon, then call verify_and_initialise()", name());
    }
  }

  float YukonModule::read_adc1(uint samples) {
    check_initialised();
    return yukon->read_slot_adc1(*slot, samples);
  }

  float YukonModule::read_adc2(uint samples) {
    check_initialised();
    return yukon->read_slot_adc2(*slot, samples);
  }

  float YukonModule::read_adc2_as_temp(uint samples) {
    check_initialised();
    return conversion::analog_to_temp(yukon->read_slot_adc2(*slot, samples));
  }

}
