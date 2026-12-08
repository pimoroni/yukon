// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include "micro_sd.hpp"

namespace pimoroni {

  const ModuleType MicroSDModule::TYPE = { "Micro SD Card", MicroSDModule::is_module };

  // | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
  // |-------|-------|-------|-------|-------|----------------------|-----------------------------|
  // | LOW   | LOW   | 1     | 0     | 1     | Micro SD Card        | No Card                     |
  // | LOW   | HIGH  | 1     | 0     | 1     | Micro SD Card        | Card Inserted               |
  bool MicroSDModule::is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3) {
    return adc1_level == ADC_LOW && (adc2_level == ADC_LOW || adc2_level == ADC_HIGH) && slow1 == IO_HIGH && slow2 == IO_LOW && slow3 == IO_HIGH;
  }

  uint MicroSDModule::spi_index_for(const Slot& slot) {
    return (((slot.ID - 1) * 4) / 8) % 2;
  }

  void MicroSDModule::peripherals(const Slot& slot, PeripheralClaims& claims) const {
    YukonModule::peripherals(slot, claims);
    claims.add("SPI", spi_index_for(slot));
  }

  void MicroSDModule::initialise(const Slot& slot, Yukon& yukon) {
    spi_index = spi_index_for(slot);
    sck_pin = slot.FAST3;
    mosi_pin = slot.FAST4;
    miso_pin = slot.FAST1;
    cs_pin = slot.FAST2;

    // Pass the slot up to the parent now that module specific initialisation has finished
    YukonModule::initialise(slot, yukon);
  }

  void MicroSDModule::reset() {
    umount();
  }

  bool MicroSDModule::mount(uint baudrate) {
    check_initialised();
    if(card.has_value()) {
      return true;
    }

    card.emplace(spi_index, sck_pin, mosi_pin, miso_pin, cs_pin, baudrate);
    SDCard::attach(&*card);
    if(f_mount(&filesystem, "", 1) != FR_OK) {
      SDCard::attach(nullptr);
      card.reset();
      return false;
    }
    return true;
  }

  void MicroSDModule::umount() {
    if(card.has_value()) {
      f_unmount("");
      SDCard::attach(nullptr);
      card.reset();
    }
  }

  bool MicroSDModule::card_present() {
    return read_adc2() >= CARD_DETECT_LEVEL;
  }

}
