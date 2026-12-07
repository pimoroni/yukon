// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include "link.hpp"

#include <cstring>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/stdio/driver.h"
#include "pico/util/queue.h"
#include "tusb.h"

namespace yukon_control {

  static constexpr uint8_t PROTOCOL_PORT = 0;
  static constexpr uint8_t LOG_PORT = 1;
  static constexpr uint LINE_QUEUE_DEPTH = 8;
  static constexpr uint OUTPUT_QUEUE_DEPTH = 16;
  static constexpr uint LOG_QUEUE_DEPTH = 4096;

  struct Output {
    char text[OUTPUT_LIMIT];
  };

  static queue_t line_queue;              // Core 1 to core 0
  static queue_t output_queue;            // Core 0 to core 1, replies, events and stream samples
  static queue_t log_queue;               // Core 0's printf output, one character per entry
  static stdio_driver_t log_driver = {};

  static void log_out_chars(const char* buffer, int length) {
    for(int i = 0; i < length; i++) {
      queue_try_add(&log_queue, &buffer[i]);   // Dropped when full, rather than holding up core 0
    }
  }

  // Send queued log text to the log port, or discard it while no computer has the port open
  static void send_logs() {
    bool connected = tud_cdc_n_connected(LOG_PORT);
    bool wrote = false;
    char c;
    while(queue_try_peek(&log_queue, &c)) {
      if(connected) {
        if(tud_cdc_n_write_available(LOG_PORT) == 0) {
          break;
        }
        tud_cdc_n_write_char(LOG_PORT, c);
        wrote = true;
      }
      queue_try_remove(&log_queue, &c);
    }
    if(wrote) {
      tud_cdc_n_write_flush(LOG_PORT);
    }
  }

  // Send queued replies to the protocol port, or discard them while no computer has the port open,
  // so that core 0 never waits on a computer that has gone
  static void send_outputs() {
    bool connected = tud_cdc_n_connected(PROTOCOL_PORT);
    bool wrote = false;
    Output output;
    while(queue_try_peek(&output_queue, &output)) {
      if(connected) {
        size_t length = strlen(output.text);
        if(tud_cdc_n_write_available(PROTOCOL_PORT) < length + 2) {
          break;
        }
        tud_cdc_n_write(PROTOCOL_PORT, output.text, length);
        tud_cdc_n_write(PROTOCOL_PORT, "\r\n", 2);
        wrote = true;
      }
      queue_try_remove(&output_queue, &output);
    }
    if(wrote) {
      tud_cdc_n_write_flush(PROTOCOL_PORT);
    }
  }

  static void core1_main() {
    tusb_init();                          // On core 1, so the USB interrupt runs here too

    Line line;
    size_t length = 0;
    bool too_long = false;
    bool was_connected = false;

    while(true) {
      tud_task();

      // Check if the computer has closed the protocol port since the last pass
      bool connected = tud_cdc_n_connected(PROTOCOL_PORT);
      if(was_connected && !connected) {
        Line closed;
        closed.kind = Line::DISCONNECTED;
        closed.text[0] = '\0';
        queue_add_blocking(&line_queue, &closed);
      }
      was_connected = connected;

      char buffer[64];
      uint32_t count = tud_cdc_n_available(PROTOCOL_PORT) ? tud_cdc_n_read(PROTOCOL_PORT, buffer, sizeof(buffer)) : 0;
      for(uint32_t i = 0; i < count; i++) {
        char c = buffer[i];
        if(c == '\n') {
          line.kind = too_long ? Line::TOO_LONG : Line::TEXT;
          line.text[too_long ? 0 : length] = '\0';
          queue_add_blocking(&line_queue, &line);
          length = 0;
          too_long = false;
        }
        else if(c != '\r') {
          if(length < LINE_LIMIT) {
            line.text[length++] = c;
          }
          else {
            too_long = true;
          }
        }
      }

      send_outputs();
      send_logs();
    }
  }

  void start_link() {
    queue_init(&line_queue, sizeof(Line), LINE_QUEUE_DEPTH);
    queue_init(&output_queue, sizeof(Output), OUTPUT_QUEUE_DEPTH);
    queue_init(&log_queue, sizeof(char), LOG_QUEUE_DEPTH);

    log_driver.out_chars = log_out_chars;
#if PICO_STDIO_ENABLE_CRLF_SUPPORT
    log_driver.crlf_enabled = true;
#endif
    stdio_set_driver_enabled(&log_driver, true);

    multicore_launch_core1(core1_main);
  }

  bool next_line(Line& line) {
    return queue_try_remove(&line_queue, &line);
  }

  void send_line(const char* text) {
    Output output;
    strncpy(output.text, text, sizeof(output.text) - 1);
    output.text[sizeof(output.text) - 1] = '\0';
    queue_add_blocking(&output_queue, &output);
  }

  bool send_sample_line(const char* text) {
    Output output;
    strncpy(output.text, text, sizeof(output.text) - 1);
    output.text[sizeof(output.text) - 1] = '\0';
    return queue_try_add(&output_queue, &output);
  }

}
