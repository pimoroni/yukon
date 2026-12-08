// SPDX-FileCopyrightText: 2020-2021 Elehobica
// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: BSD-2-Clause

// A Micro SD card on an SPI bus, and the disk functions FatFs reads and writes it through. This is the
// Pimoroni Pico libraries' sdcard driver, a fork of Elehobica's tf_card.c, with its SPI bus and pins set
// when it is created rather than when it is built, so a Yukon module can use the bus its slot reaches.
//
// FatFs has one drive here, so one card at a time is attached to it, with attach(). A program using this
// cannot also link the Pimoroni Pico libraries' sdcard target, which defines the same disk functions.

#pragma once

#include <cstdint>
#include "hardware/spi.h"

namespace pimoroni {

  class SDCard {
  public:
    // The clock while the card starts up, which must be no more than 400 kHz
    static constexpr uint SLOW_BAUDRATE = 100000;

  private:
    spi_inst_t* spi;
    uint sck_pin;
    uint mosi_pin;
    uint miso_pin;
    uint cs_pin;
    uint baudrate;

    bool ready = false;
    uint8_t card_type = 0;

  public:
    // Construct a card on SPI bus spi_index (0 or 1), clocked at baudrate once started. Nothing is sent
    // until start().
    SDCard(uint spi_index, uint sck_pin, uint mosi_pin, uint miso_pin, uint cs_pin, uint baudrate);

    // Set up the bus and start the card. Returns false if no card answered.
    bool start();
    bool is_ready() const { return ready; }

    // Read or write count 512-byte sectors, starting at sector
    bool read(uint8_t* buffer, uint32_t sector, uint count);
    bool write(const uint8_t* buffer, uint32_t sector, uint count);

    // Wait for the card to finish writing
    bool sync();

    bool sector_count(uint32_t& count);
    bool block_size(uint32_t& sectors);

    // Make this the card FatFs reads and writes, or detach whichever card is attached with nullptr
    static void attach(SDCard* card);
    static SDCard* attached();

  private:
    void select_cs(bool selected);
    uint8_t exchange(uint8_t data);
    bool wait_ready(uint32_t timeout_ms);
    void deselect();
    bool select();
    bool receive_block(uint8_t* buffer, uint size);
    bool transmit_block(const uint8_t* buffer, uint8_t token);
    uint8_t send_command(uint8_t command, uint32_t argument);
  };

}
