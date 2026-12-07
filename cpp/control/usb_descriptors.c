// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// Yukon Control's USB descriptors, two serial ports joined by interface associations so each
// operating system loads its built-in serial driver. The interface names say which port is which,
// though not every system shows them to programs, so a computer finds the protocol port by asking.

#include "tusb.h"
#include "pico/unique_id.h"

#define USB_VID (0x2E8A)
#define USB_PID (0x105B)                  // Yukon's product ID, shared with its MicroPython firmware

// A device release number apart from the MicroPython firmware's 0x0100, so the two firmwares report
// different hardware IDs although they share a product ID
#define USB_RELEASE (0x0200)

enum {
  ITF_PROTOCOL = 0,
  ITF_PROTOCOL_DATA,
  ITF_LOG,
  ITF_LOG_DATA,
  ITF_TOTAL
};

enum {
  STR_LANGUAGE = 0,
  STR_MANUFACTURER,
  STR_PRODUCT,
  STR_SERIAL,
  STR_PROTOCOL,
  STR_LOG,
  STR_TOTAL
};

#define EP_PROTOCOL_NOTIFY  (0x81)
#define EP_PROTOCOL_OUT     (0x02)
#define EP_PROTOCOL_IN      (0x82)
#define EP_LOG_NOTIFY       (0x83)
#define EP_LOG_OUT          (0x04)
#define EP_LOG_IN           (0x84)

#define CONFIG_LENGTH (TUD_CONFIG_DESC_LEN + 2 * TUD_CDC_DESC_LEN)

static const tusb_desc_device_t device_descriptor = {
  .bLength = sizeof(tusb_desc_device_t),
  .bDescriptorType = TUSB_DESC_DEVICE,
  .bcdUSB = 0x0200,
  .bDeviceClass = TUSB_CLASS_MISC,
  .bDeviceSubClass = MISC_SUBCLASS_COMMON,
  .bDeviceProtocol = MISC_PROTOCOL_IAD,
  .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
  .idVendor = USB_VID,
  .idProduct = USB_PID,
  .bcdDevice = USB_RELEASE,
  .iManufacturer = STR_MANUFACTURER,
  .iProduct = STR_PRODUCT,
  .iSerialNumber = STR_SERIAL,
  .bNumConfigurations = 1
};

static const uint8_t config_descriptor[] = {
  TUD_CONFIG_DESCRIPTOR(1, ITF_TOTAL, 0, CONFIG_LENGTH, 0, 250),
  TUD_CDC_DESCRIPTOR(ITF_PROTOCOL, STR_PROTOCOL, EP_PROTOCOL_NOTIFY, 8, EP_PROTOCOL_OUT, EP_PROTOCOL_IN, 64),
  TUD_CDC_DESCRIPTOR(ITF_LOG, STR_LOG, EP_LOG_NOTIFY, 8, EP_LOG_OUT, EP_LOG_IN, 64),
};

static const char* strings[STR_TOTAL] = {
  NULL,
  "Pimoroni",
  "Yukon Control",
  NULL,                                   // Filled from the flash's unique ID
  "Yukon Protocol",
  "Yukon Log",
};

const uint8_t* tud_descriptor_device_cb(void) {
  return (const uint8_t*)&device_descriptor;
}

const uint8_t* tud_descriptor_configuration_cb(uint8_t index) {
  (void)index;
  return config_descriptor;
}

const uint16_t* tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
  (void)langid;
  static uint16_t descriptor[32];
  static char serial[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];

  uint8_t length;
  if(index == STR_LANGUAGE) {
    descriptor[1] = 0x0409;               // English
    length = 1;
  }
  else {
    if(index >= STR_TOTAL) {
      return NULL;
    }
    const char* text = strings[index];
    if(index == STR_SERIAL) {
      if(serial[0] == '\0') {
        pico_get_unique_board_id_string(serial, sizeof(serial));
      }
      text = serial;
    }
    for(length = 0; length < 31 && text[length]; length++) {
      descriptor[1 + length] = text[length];
    }
  }

  // The first byte is the descriptor's length in bytes, and the second its type
  descriptor[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * length + 2));
  return descriptor;
}
