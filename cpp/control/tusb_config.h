// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// TinyUSB settings for the Yukon Control firmware, a device with two serial ports and nothing else.

#pragma once

#define CFG_TUSB_RHPORT0_MODE     (OPT_MODE_DEVICE)
#define CFG_TUD_ENDPOINT0_SIZE    (64)

#define CFG_TUD_CDC               (2)
#define CFG_TUD_MSC               (0)
#define CFG_TUD_HID               (0)
#define CFG_TUD_MIDI              (0)
#define CFG_TUD_VENDOR            (0)

// Room for a whole line or reply in each direction
#define CFG_TUD_CDC_RX_BUFSIZE    (512)
#define CFG_TUD_CDC_TX_BUFSIZE    (512)
#define CFG_TUD_CDC_EP_BUFSIZE    (64)
