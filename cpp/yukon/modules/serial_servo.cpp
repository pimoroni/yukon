// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include "serial_servo.hpp"
#include "hardware/gpio.h"
#include "hardware/sync.h"
#include "hardware/structs/sio.h"

namespace pimoroni {

  //--------------------------------------------------
  // Duplexer
  //--------------------------------------------------
  Duplexer::Duplexer(uint tx_to_data, uint rx_to_data, bool active_low)
    : tx_to_data_en(tx_to_data)
    , data_to_rx_en(rx_to_data)
    , active_low(active_low) {
  }

  void Duplexer::reset() {
    for(uint pin : { tx_to_data_en, data_to_rx_en }) {
      gpio_init(pin);
      gpio_put(pin, active_low);
      gpio_set_dir(pin, GPIO_OUT);
    }
  }

  void Duplexer::send_on_data() {
    gpio_put(data_to_rx_en, active_low);
    gpio_put(tx_to_data_en, !active_low);
  }

  void Duplexer::receive_on_data() {
    gpio_put(tx_to_data_en, active_low);
    gpio_put(data_to_rx_en, !active_low);
  }

  uint32_t Duplexer::receive_flip() const {
    uint32_t mask = (1u << tx_to_data_en) | (1u << data_to_rx_en);
    uint32_t receive_levels = active_low ? (1u << tx_to_data_en) : (1u << data_to_rx_en);
    return (sio_hw->gpio_out ^ receive_levels) & mask;
  }

  void Duplexer::send_then_receive(uart_inst_t* uart, const uint8_t* packet, uint size) {
    send_on_data();

    // Clear out the receive FIFO of anything not in reply to this request
    while(uart_is_readable(uart)) {
      uart_getc(uart);
    }

    // Let anything the UART is still sending finish, so the FIFO holds only this packet
    uart_tx_wait_blocking(uart);

    uint32_t flip = receive_flip();
    uart_hw_t* hw = uart_get_hw(uart);
    uint32_t interrupts = save_and_disable_interrupts();
    for(uint i = 0; i < size; i++) {
      // Wait for room in the FIFO, which a packet longer than the FIFO needs
      while(hw->fr & UART_UARTFR_TXFF_BITS) {
        tight_loop_contents();
      }
      hw->dr = packet[i];
    }
    while((hw->fr & (UART_UARTFR_TXFE_BITS | UART_UARTFR_BUSY_BITS)) != UART_UARTFR_TXFE_BITS) {
      tight_loop_contents();
    }
    gpio_xor_mask(flip);    // Release the data line and connect it to RX in a single write
    restore_interrupts(interrupts);
  }

  bool read_bus_byte(uart_inst_t* uart, uint8_t& byte) {
    while(uart_is_readable(uart)) {
      // Skip the zero entry a break leaves
      uint32_t entry = uart_get_hw(uart)->dr;
      if((entry & UART_UARTDR_BE_BITS) == 0) {
        byte = entry & 0xFF;
        return true;
      }
    }
    return false;
  }


  //--------------------------------------------------
  // SerialServoModule
  //--------------------------------------------------
  const ModuleType SerialServoModule::TYPE = { "Serial Bus Servo", SerialServoModule::is_module };

  // | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
  // |-------|-------|-------|-------|-------|----------------------|-----------------------------|
  // | HIGH  | HIGH  | 1     | 0     | 0     | Serial Servo         |                             |
  bool SerialServoModule::is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3) {
    return adc1_level == ADC_HIGH && adc2_level == ADC_HIGH && slow1 == IO_HIGH && slow2 == IO_LOW && slow3 == IO_LOW;
  }

  SerialServoModule::SerialServoModule(uint baudrate)
    : baudrate(baudrate) {
  }

  uint SerialServoModule::uart_index(const Slot& slot) {
    return ((slot.ID * 4) / 8) % 2;
  }

  void SerialServoModule::peripherals(const Slot& slot, PeripheralClaims& claims) const {
    YukonModule::peripherals(slot, claims);
    claims.add("UART", uart_index(slot));
  }

  void SerialServoModule::initialise(const Slot& slot, Yukon& yukon) {
    // Set up the UART on the slot's first two fast pins
    uart_peripheral = uart_get_instance(uart_index(slot));
    uart_init(uart_peripheral, baudrate);
    gpio_set_function(slot.FAST1, GPIO_FUNC_UART);
    gpio_set_function(slot.FAST2, GPIO_FUNC_UART);

    data_duplexer.emplace(slot.FAST3, slot.FAST4, true);

    // Pass the slot up to the parent now that module specific initialisation has finished
    YukonModule::initialise(slot, yukon);
  }

  void SerialServoModule::reset() {
    // Let a request still in the UART finish sending, or releasing the buffers would cut it short
    uart_tx_wait_blocking(uart_peripheral);

    while(uart_is_readable(uart_peripheral)) {
      uart_getc(uart_peripheral);
    }

    data_duplexer->reset();
  }

  uart_inst_t* SerialServoModule::uart() {
    check_initialised();
    return uart_peripheral;
  }

  Duplexer& SerialServoModule::duplexer() {
    check_initialised();
    return *data_duplexer;
  }

}
