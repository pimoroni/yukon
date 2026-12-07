// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include "link.hpp"

#include <cstring>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/stdio/driver.h"
#include "pico/util/queue.h"
#include "hardware/pio.h"
#include "tusb.h"
#include "uart.pio.h"

namespace yukon_control {

  static constexpr uint8_t PROTOCOL_PORT = 0;
  static constexpr uint8_t LOG_PORT = 1;
  static constexpr uint LINE_QUEUE_DEPTH = 8;
  static constexpr uint OUTPUT_QUEUE_DEPTH = 16;
  static constexpr uint LOG_QUEUE_DEPTH = 4096;

  // PIO1 holds the UART alone, as Big Motor encoders use PIO0, which fits the four a Yukon can have
  static PIO const UART_PIO = pio1;
  static constexpr uint UART_TX_SM = 0;
  static constexpr uint UART_RX_SM = 1;

  struct Output {
    char text[OUTPUT_LIMIT];
    uint32_t new_baud;                    // A baud rate for the UART to change to once sent, or 0
  };

  // Gathers the characters a transport receives into lines for core 0
  class LineBuilder {
  private:
    Line line;
    size_t length = 0;
    bool too_long = false;

  public:
    explicit LineBuilder(Transport transport) { line.transport = transport; }

    void add(char c, queue_t& queue) {
      if(c == '\n') {
        line.kind = too_long ? Line::TOO_LONG : Line::TEXT;
        line.text[too_long ? 0 : length] = '\0';
        queue_add_blocking(&queue, &line);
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
  };

  static queue_t line_queue;              // Core 1 to core 0, from both transports
  static queue_t usb_output_queue;        // Core 0 to core 1, replies, events and stream samples
  static queue_t uart_output_queue;
  static queue_t log_queue;               // Core 0's printf output, one character per entry
  static stdio_driver_t log_driver = {};

  // The UART output being sent, which core 1 feeds to the transmit FIFO as it empties
  static Output uart_sending;
  static size_t uart_sent = 0;
  static size_t uart_length = 0;
  static uint32_t uart_baud = DEFAULT_BAUD;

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

  // Send queued output to the USB protocol port, or discard it while no computer has the port open,
  // so that core 0 never waits on a computer that has gone
  static void send_usb_outputs() {
    bool connected = tud_cdc_n_connected(PROTOCOL_PORT);
    bool wrote = false;
    Output output;
    while(queue_try_peek(&usb_output_queue, &output)) {
      if(connected) {
        size_t length = strlen(output.text);
        if(tud_cdc_n_write_available(PROTOCOL_PORT) < length + 2) {
          break;
        }
        tud_cdc_n_write(PROTOCOL_PORT, output.text, length);
        tud_cdc_n_write(PROTOCOL_PORT, "\r\n", 2);
        wrote = true;
      }
      queue_try_remove(&usb_output_queue, &output);
    }
    if(wrote) {
      tud_cdc_n_write_flush(PROTOCOL_PORT);
    }
  }

  // Feed the UART's transmit FIFO from the output being sent, taking the next from the queue when
  // it is done, and change the baud rate when an output asks once its bytes have left the pin
  static void send_uart_outputs() {
    while(true) {
      if(uart_sent < uart_length) {
        if(pio_sm_is_tx_fifo_full(UART_PIO, UART_TX_SM)) {
          return;
        }
        pio_sm_put(UART_PIO, UART_TX_SM, (uint8_t)uart_sending.text[uart_sent++]);
        continue;
      }

      if(uart_sending.new_baud != 0) {
        // Check if the last byte has left the pin, which takes up to one byte's time after the FIFO empties
        if(!pio_sm_is_tx_fifo_empty(UART_PIO, UART_TX_SM)) {
          return;
        }
        busy_wait_us(11 * 1000000 / uart_baud + 1);
        uart_baud = uart_sending.new_baud;
        uart_program_set_baud(UART_PIO, UART_TX_SM, uart_baud);
        uart_program_set_baud(UART_PIO, UART_RX_SM, uart_baud);
        uart_sending.new_baud = 0;
      }

      if(!queue_try_remove(&uart_output_queue, &uart_sending)) {
        return;
      }
      uart_length = strlen(uart_sending.text);
      if(uart_length > 0) {
        uart_sending.text[uart_length++] = '\r';
        uart_sending.text[uart_length++] = '\n';
      }
      uart_sent = 0;
    }
  }

  static void start_uart() {
    uint tx_offset = pio_add_program(UART_PIO, &uart_tx_program);
    uint rx_offset = pio_add_program(UART_PIO, &uart_rx_program);
    pio_sm_claim(UART_PIO, UART_TX_SM);
    pio_sm_claim(UART_PIO, UART_RX_SM);
    uart_tx_program_init(UART_PIO, UART_TX_SM, tx_offset, UART_TX_PIN, DEFAULT_BAUD);
    uart_rx_program_init(UART_PIO, UART_RX_SM, rx_offset, UART_RX_PIN, DEFAULT_BAUD);
  }

  static void core1_main() {
    tusb_init();                          // On core 1, so the USB interrupt runs here too
    start_uart();

    LineBuilder usb_lines(Transport::USB);
    LineBuilder uart_lines(Transport::UART);
    bool was_connected = false;

    while(true) {
      tud_task();

      // Check if the computer has closed the USB protocol port since the last pass
      bool connected = tud_cdc_n_connected(PROTOCOL_PORT);
      if(was_connected && !connected) {
        Line closed;
        closed.kind = Line::DISCONNECTED;
        closed.transport = Transport::USB;
        closed.text[0] = '\0';
        queue_add_blocking(&line_queue, &closed);
      }
      was_connected = connected;

      char buffer[64];
      uint32_t count = tud_cdc_n_available(PROTOCOL_PORT) ? tud_cdc_n_read(PROTOCOL_PORT, buffer, sizeof(buffer)) : 0;
      for(uint32_t i = 0; i < count; i++) {
        usb_lines.add(buffer[i], line_queue);
      }

      // Each received byte sits in the top 8 bits of the word, as the program shifts in from the left
      while(!pio_sm_is_rx_fifo_empty(UART_PIO, UART_RX_SM)) {
        uart_lines.add((char)(pio_sm_get(UART_PIO, UART_RX_SM) >> 24), line_queue);
      }

      send_usb_outputs();
      send_uart_outputs();
      send_logs();
    }
  }

  void start_link() {
    queue_init(&line_queue, sizeof(Line), LINE_QUEUE_DEPTH);
    queue_init(&usb_output_queue, sizeof(Output), OUTPUT_QUEUE_DEPTH);
    queue_init(&uart_output_queue, sizeof(Output), OUTPUT_QUEUE_DEPTH);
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

  // Copy text into an output, leaving room for the line ending the UART adds
  static void fill_output(Output& output, const char* text) {
    strncpy(output.text, text, sizeof(output.text) - 3);
    output.text[sizeof(output.text) - 3] = '\0';
    output.new_baud = 0;
  }

  void send_line(const char* text, Transport transport) {
    Output output;
    fill_output(output, text);
    queue_add_blocking(transport == Transport::USB ? &usb_output_queue : &uart_output_queue, &output);
  }

  bool send_sample_line(const char* text, Transport transport) {
    Output output;
    fill_output(output, text);
    return queue_try_add(transport == Transport::USB ? &usb_output_queue : &uart_output_queue, &output);
  }

  void set_uart_baud(uint32_t baud) {
    Output output;
    fill_output(output, "");
    output.new_baud = baud;
    queue_add_blocking(&uart_output_queue, &output);
  }

}
