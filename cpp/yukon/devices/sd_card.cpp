// SPDX-FileCopyrightText: 2020-2021 Elehobica
// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: BSD-2-Clause
//
// Copyright (c) 2020-2021, Elehobica
//
// Redistribution and use in source and binary forms, with or without modification, are permitted provided
// that the following conditions are met:
//
// 1. Redistributions of source code must retain the above copyright notice, this list of conditions and
//    the following disclaimer.
//
// 2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and
//    the following disclaimer in the documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED
// WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A
// PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR
// ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
// TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
// ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "sd_card.hpp"
#include "ff.h"
#include "diskio.h"

namespace pimoroni {

  namespace {
    // Card commands. Those with 0x80 set are application commands, sent after CMD55.
    constexpr uint8_t CMD0 = 0;           // GO_IDLE_STATE
    constexpr uint8_t CMD1 = 1;           // SEND_OP_COND (MMC)
    constexpr uint8_t ACMD41 = 0x80 + 41; // SEND_OP_COND (SDC)
    constexpr uint8_t CMD8 = 8;           // SEND_IF_COND
    constexpr uint8_t CMD9 = 9;           // SEND_CSD
    constexpr uint8_t CMD12 = 12;         // STOP_TRANSMISSION
    constexpr uint8_t ACMD13 = 0x80 + 13; // SD_STATUS (SDC)
    constexpr uint8_t CMD16 = 16;         // SET_BLOCKLEN
    constexpr uint8_t CMD17 = 17;         // READ_SINGLE_BLOCK
    constexpr uint8_t CMD18 = 18;         // READ_MULTIPLE_BLOCK
    constexpr uint8_t ACMD23 = 0x80 + 23; // SET_WR_BLK_ERASE_COUNT (SDC)
    constexpr uint8_t CMD24 = 24;         // WRITE_BLOCK
    constexpr uint8_t CMD25 = 25;         // WRITE_MULTIPLE_BLOCK
    constexpr uint8_t CMD55 = 55;         // APP_CMD
    constexpr uint8_t CMD58 = 58;         // READ_OCR

    // Card types
    constexpr uint8_t CT_MMC = 0x01;      // MMC version 3
    constexpr uint8_t CT_SD1 = 0x02;      // SD version 1
    constexpr uint8_t CT_SD2 = 0x04;      // SD version 2
    constexpr uint8_t CT_SDC = CT_SD1 | CT_SD2;
    constexpr uint8_t CT_BLOCK = 0x08;    // Block addressing

    constexpr uint SECTOR_SIZE = 512;

    SDCard* attached_card = nullptr;

    uint32_t millis() {
      return to_ms_since_boot(get_absolute_time());
    }
  }

  SDCard::SDCard(uint spi_index, uint sck_pin, uint mosi_pin, uint miso_pin, uint cs_pin, uint baudrate)
    : spi(spi_index == 0 ? spi0 : spi1)
    , sck_pin(sck_pin)
    , mosi_pin(mosi_pin)
    , miso_pin(miso_pin)
    , cs_pin(cs_pin)
    , baudrate(baudrate) {
  }

  void SDCard::attach(SDCard* card) {
    attached_card = card;
  }

  SDCard* SDCard::attached() {
    return attached_card;
  }

  void SDCard::select_cs(bool selected) {
    asm volatile("nop \n nop \n nop");
    gpio_put(cs_pin, !selected);
    asm volatile("nop \n nop \n nop");
  }

  uint8_t SDCard::exchange(uint8_t data) {
    spi_write_read_blocking(spi, &data, &data, 1);
    return data;
  }

  bool SDCard::wait_ready(uint32_t timeout_ms) {
    uint8_t data;
    uint32_t start = millis();
    do {
      data = exchange(0xFF);
    } while(data != 0xFF && millis() - start < timeout_ms);
    return data == 0xFF;
  }

  void SDCard::deselect() {
    select_cs(false);
    exchange(0xFF);     // A dummy clock, so the card releases its data out line for any other device
  }

  bool SDCard::select() {
    select_cs(true);
    exchange(0xFF);     // A dummy clock, so the card drives its data out line
    if(wait_ready(500)) {
      return true;
    }
    deselect();
    return false;
  }

  bool SDCard::receive_block(uint8_t* buffer, uint size) {
    // Wait for the data start token, for up to 200 ms
    uint8_t token;
    uint32_t start = millis();
    do {
      token = exchange(0xFF);
    } while(token == 0xFF && millis() - start < 200);
    if(token != 0xFE) {
      return false;
    }

    spi_read_blocking(spi, 0xFF, buffer, size);
    exchange(0xFF);     // Discard the CRC
    exchange(0xFF);
    return true;
  }

  bool SDCard::transmit_block(const uint8_t* buffer, uint8_t token) {
    if(!wait_ready(500)) {
      return false;
    }
    exchange(token);

    // Check if the token starts data, rather than stopping a multiple block write
    if(token != 0xFD) {
      spi_write_blocking(spi, buffer, SECTOR_SIZE);
      exchange(0xFF);   // A dummy CRC
      exchange(0xFF);
      uint8_t response = exchange(0xFF);
      if((response & 0x1F) != 0x05) {
        return false;   // The card did not accept the data
      }
    }
    return true;
  }

  uint8_t SDCard::send_command(uint8_t command, uint32_t argument) {
    // Send CMD55 ahead of an application command
    if(command & 0x80) {
      command &= 0x7F;
      uint8_t response = send_command(CMD55, 0);
      if(response > 1) {
        return response;
      }
    }

    // Select the card and wait for it to be ready, except to stop a multiple block read
    if(command != CMD12) {
      deselect();
      if(!select()) {
        return 0xFF;
      }
    }

    // Send the command packet. Only CMD0 and CMD8 need a valid CRC in SPI mode.
    exchange(0x40 | command);
    exchange((uint8_t)(argument >> 24));
    exchange((uint8_t)(argument >> 16));
    exchange((uint8_t)(argument >> 8));
    exchange((uint8_t)argument);
    uint8_t crc = 0x01;
    if(command == CMD0) {
      crc = 0x95;
    }
    if(command == CMD8) {
      crc = 0x87;
    }
    exchange(crc);

    // Wait up to 10 bytes for the response, after discarding a byte following CMD12
    if(command == CMD12) {
      exchange(0xFF);
    }
    uint8_t response;
    uint8_t tries = 10;
    do {
      response = exchange(0xFF);
    } while((response & 0x80) && --tries);
    return response;
  }

  bool SDCard::start() {
    // A pull-up on the data in line is needed, as the card leaves it floating until it starts
    gpio_init(sck_pin);
    gpio_init(miso_pin);
    gpio_pull_up(miso_pin);
    gpio_init(mosi_pin);
    gpio_pull_up(mosi_pin);
    gpio_init(cs_pin);
    gpio_set_dir(cs_pin, GPIO_OUT);
    select_cs(false);

    gpio_set_function(sck_pin, GPIO_FUNC_SPI);
    gpio_set_function(miso_pin, GPIO_FUNC_SPI);
    gpio_set_function(mosi_pin, GPIO_FUNC_SPI);
    spi_init(spi, SLOW_BAUDRATE);
    spi_set_format(spi, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    sleep_ms(10);

    // Send 80 clocks with the card selected, to put it into SPI mode
    select_cs(true);
    for(uint i = 0; i < 10; i++) {
      exchange(0xFF);
    }

    uint8_t type = 0;
    uint8_t ocr[4];
    const uint32_t timeout = 1000;
    if(send_command(CMD0, 0) == 1) {                    // Put the card into the idle state
      uint32_t start = millis();
      if(send_command(CMD8, 0x1AA) == 1) {              // Check if the card is SD version 2
        for(uint8_t& byte : ocr) {
          byte = exchange(0xFF);
        }
        if(ocr[2] == 0x01 && ocr[3] == 0xAA) {          // Check if the card works at 2.7 to 3.6 V
          while(millis() - start < timeout && send_command(ACMD41, 1UL << 30)) {
          }
          if(millis() - start < timeout && send_command(CMD58, 0) == 0) {
            for(uint8_t& byte : ocr) {
              byte = exchange(0xFF);
            }
            type = (ocr[0] & 0x40) ? CT_SD2 | CT_BLOCK : CT_SD2;
          }
        }
      }
      else {
        uint8_t command;
        if(send_command(ACMD41, 0) <= 1) {              // SD version 1
          type = CT_SD1;
          command = ACMD41;
        }
        else {                                          // MMC version 3
          type = CT_MMC;
          command = CMD1;
        }
        while(millis() - start < timeout && send_command(command, 0)) {
        }
        if(millis() - start >= timeout || send_command(CMD16, SECTOR_SIZE) != 0) {
          type = 0;
        }
      }
    }
    card_type = type;
    deselect();

    ready = type != 0;
    if(ready) {
      spi_set_baudrate(spi, baudrate);
    }
    return ready;
  }

  bool SDCard::read(uint8_t* buffer, uint32_t sector, uint count) {
    if(!ready || count == 0) {
      return false;
    }

    if(!(card_type & CT_BLOCK)) {
      sector *= SECTOR_SIZE;    // A byte addressed card takes the byte, not the sector
    }

    if(count == 1) {
      if(send_command(CMD17, sector) == 0 && receive_block(buffer, SECTOR_SIZE)) {
        count = 0;
      }
    }
    else if(send_command(CMD18, sector) == 0) {
      do {
        if(!receive_block(buffer, SECTOR_SIZE)) {
          break;
        }
        buffer += SECTOR_SIZE;
      } while(--count);
      send_command(CMD12, 0);
    }
    deselect();
    return count == 0;
  }

  bool SDCard::write(const uint8_t* buffer, uint32_t sector, uint count) {
    if(!ready || count == 0) {
      return false;
    }

    if(!(card_type & CT_BLOCK)) {
      sector *= SECTOR_SIZE;    // A byte addressed card takes the byte, not the sector
    }

    if(!select()) {
      return false;
    }

    if(count == 1) {
      if(send_command(CMD24, sector) == 0 && transmit_block(buffer, 0xFE)) {
        count = 0;
      }
    }
    else {
      if(card_type & CT_SDC) {
        send_command(ACMD23, count);    // Tell the card how many sectors are coming
      }
      if(send_command(CMD25, sector) == 0) {
        do {
          if(!transmit_block(buffer, 0xFC)) {
            break;
          }
          buffer += SECTOR_SIZE;
        } while(--count);
        if(!transmit_block(nullptr, 0xFD)) {
          count = 1;
        }
      }
    }
    deselect();
    return count == 0;
  }

  bool SDCard::sync() {
    bool done = ready && select();
    deselect();
    return done;
  }

  bool SDCard::sector_count(uint32_t& count) {
    uint8_t csd[16];
    bool done = false;
    if(ready && send_command(CMD9, 0) == 0 && receive_block(csd, 16)) {
      if((csd[0] >> 6) == 1) {    // SD version 2
        uint32_t size = csd[9] + ((uint32_t)csd[8] << 8) + ((uint32_t)(csd[7] & 63) << 16) + 1;
        count = size << 10;
      }
      else {                      // SD version 1 or MMC version 3
        uint8_t n = (csd[5] & 15) + ((csd[10] & 128) >> 7) + ((csd[9] & 3) << 1) + 2;
        uint32_t size = (csd[8] >> 6) + ((uint32_t)csd[7] << 2) + ((uint32_t)(csd[6] & 3) << 10) + 1;
        count = size << (n - 9);
      }
      done = true;
    }
    deselect();
    return done;
  }

  bool SDCard::block_size(uint32_t& sectors) {
    uint8_t csd[16];
    bool done = false;
    if(!ready) {
      return false;
    }
    if(card_type & CT_SD2) {
      if(send_command(ACMD13, 0) == 0) {
        exchange(0xFF);
        if(receive_block(csd, 16)) {
          for(uint i = 64 - 16; i > 0; i--) {
            exchange(0xFF);       // Discard the rest of the status
          }
          sectors = 16UL << (csd[10] >> 4);
          done = true;
        }
      }
    }
    else if(send_command(CMD9, 0) == 0 && receive_block(csd, 16)) {
      if(card_type & CT_SD1) {
        sectors = (((csd[10] & 63) << 1) + ((uint32_t)(csd[11] & 128) >> 7) + 1) << ((csd[13] >> 6) - 1);
      }
      else {
        sectors = ((uint32_t)((csd[10] & 124) >> 2) + 1) * (((csd[11] & 3) << 3) + ((csd[11] & 224) >> 5) + 1);
      }
      done = true;
    }
    deselect();
    return done;
  }

}

//--------------------------------------------------
// FatFs disk functions, for the attached card
//--------------------------------------------------
using pimoroni::SDCard;

extern "C" DSTATUS disk_initialize(BYTE drive) {
  SDCard* card = SDCard::attached();
  if(drive != 0 || card == nullptr) {
    return STA_NOINIT;
  }
  return card->is_ready() || card->start() ? 0 : STA_NOINIT;
}

extern "C" DSTATUS disk_status(BYTE drive) {
  SDCard* card = SDCard::attached();
  if(drive != 0 || card == nullptr) {
    return STA_NOINIT;
  }
  return card->is_ready() ? 0 : STA_NOINIT;
}

extern "C" DRESULT disk_read(BYTE drive, BYTE* buffer, LBA_t sector, UINT count) {
  SDCard* card = SDCard::attached();
  if(drive != 0 || count == 0) {
    return RES_PARERR;
  }
  if(card == nullptr || !card->is_ready()) {
    return RES_NOTRDY;
  }
  return card->read(buffer, sector, count) ? RES_OK : RES_ERROR;
}

extern "C" DRESULT disk_write(BYTE drive, const BYTE* buffer, LBA_t sector, UINT count) {
  SDCard* card = SDCard::attached();
  if(drive != 0 || count == 0) {
    return RES_PARERR;
  }
  if(card == nullptr || !card->is_ready()) {
    return RES_NOTRDY;
  }
  return card->write(buffer, sector, count) ? RES_OK : RES_ERROR;
}

extern "C" DRESULT disk_ioctl(BYTE drive, BYTE command, void* buffer) {
  SDCard* card = SDCard::attached();
  if(drive != 0) {
    return RES_PARERR;
  }
  if(card == nullptr || !card->is_ready()) {
    return RES_NOTRDY;
  }

  switch(command) {
  case CTRL_SYNC:
    return card->sync() ? RES_OK : RES_ERROR;
  case GET_SECTOR_COUNT:
    return card->sector_count(*(uint32_t*)buffer) ? RES_OK : RES_ERROR;
  case GET_BLOCK_SIZE:
    return card->block_size(*(uint32_t*)buffer) ? RES_OK : RES_ERROR;
  default:
    return RES_PARERR;
  }
}
