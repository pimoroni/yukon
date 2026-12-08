// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#pragma once

#include <optional>
#include "ff.h"
#include "common.hpp"
#include "../devices/sd_card.hpp"

namespace pimoroni {

  class MicroSDModule : public YukonModule {
  public:
    static const ModuleType TYPE;
    static bool is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3);

    static constexpr float CARD_DETECT_LEVEL = 1.65f;
    static constexpr uint DEFAULT_BAUDRATE = 26400000;

  private:
    uint spi_index = 0;
    uint sck_pin = 0;
    uint mosi_pin = 0;
    uint miso_pin = 0;
    uint cs_pin = 0;

    std::optional<SDCard> card;
    FATFS filesystem;

  public:
    const ModuleType& type() const override { return TYPE; }
    void peripherals(const Slot& slot, PeripheralClaims& claims) const override;
    void initialise(const Slot& slot, Yukon& yukon) override;
    void reset() override;

    // Start the card and mount its filesystem as FatFs's only drive, so paths such as "/log.txt" reach it.
    // Returns false if the card did not start or holds no filesystem FatFs can read. Does nothing and
    // returns true if already mounted.
    bool mount(uint baudrate = DEFAULT_BAUDRATE);
    void umount();
    bool is_mounted() const { return card.has_value(); }

    // Check if a card is in the slot, from the card detect switch
    bool card_present();

  private:
    // The SPI bus a slot's fast pins reach, SPI0 for Slots 1, 2, 5 and 6, and SPI1 for Slots 3 and 4
    static uint spi_index_for(const Slot& slot);
  };

}
