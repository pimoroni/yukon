// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cstdio>
#include "pico/stdlib.h"
#include "audio_amp.hpp"
#include "tca9555.h"
#include "../float_repr.hpp"

namespace pimoroni {

  namespace {
    // The amp's page 0 registers that enable() and set_volume() write, by datasheet section
    constexpr uint8_t PAGE = 0x00;          // Device Page Section 8.9.5
    constexpr uint8_t MODE_CTRL = 0x02;     // Device operational mode Section 8.9.7
    constexpr uint8_t CHNL_0 = 0x03;        // Y Bridge and Channel settings Section 8.9.8
    constexpr uint8_t DC_BLK0 = 0x04;       // SAR Filter and DC Path Blocker Section 8.9.9
    constexpr uint8_t DVC = 0x1A;           // Digital Volume Control Section 8.9.31
    constexpr uint8_t INT_MASK0 = 0x3B;     // Interrupt Mask 0 Section 8.9.66
    constexpr uint8_t INT_MASK1 = 0x3C;     // Interrupt Mask 1 Section 8.9.67
    constexpr uint8_t INT_MASK4 = 0x3D;     // Interrupt Mask 4 Section 8.9.68
    constexpr uint8_t INT_MASK2 = 0x40;     // Interrupt Mask 2 Section 8.9.69
    constexpr uint8_t INT_MASK3 = 0x41;     // Interrupt Mask 3 Section 8.9.70
    constexpr uint8_t INT_CLK_CFG = 0x5C;   // Clock Setting and IRQZ Section 8.9.87
    constexpr uint8_t PVDD_UVLO = 0x71;     // UVLO Threshold Section 8.9.101
  }

  const ModuleType AudioAmpModule::TYPE = { "Audio Amp", AudioAmpModule::is_module };

  // | ADC1  | ADC2  | SLOW1 | SLOW2 | SLOW3 | Module               | Condition (if any)          |
  // |-------|-------|-------|-------|-------|----------------------|-----------------------------|
  // | FLOAT | ALL   | 0     | 1     | 1     | Audio Amp            |                             |
  bool AudioAmpModule::is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3) {
    (void)adc2_level;
    return adc1_level == ADC_FLOAT && slow1 == IO_LOW && slow2 == IO_HIGH && slow3 == IO_HIGH;
  }

  AudioAmpModule::AudioAmpModule(uint pio, uint sm, float temperature_limit)
    : pio_index(pio)
    , sm(sm)
    , temperature_limit(std::min(temperature_limit, TEMPERATURE_THRESHOLD)) {
    if(pio > 1) {
      panic("pio out of range. Expected 0 or 1");
    }
    if(sm > 3) {
      panic("sm out of range. Expected 0 to 3");
    }
    clear_readings();
  }

  void AudioAmpModule::initialise(const Slot& slot, Yukon& yukon) {
    // Store the enable pin, and the "I2C" pins and their bits on the expander
    amp_en = slot.SLOW1;
    slow_sda = slot.SLOW2;
    slow_scl = slot.SLOW3;
    chip = CHIP_FROM_GPIO(slow_sda);
    sda_bit = 1u << (slow_sda % TCA9555_GPIO_COUNT);
    scl_bit = 1u << (slow_scl % TCA9555_GPIO_COUNT);

    // Create the player, with the needed I2S pins
    wav_player.emplace(pio_index, sm, slot.FAST2, slot.FAST3, slot.FAST1);

    // Pass the slot up to the parent now that module specific initialisation has finished
    YukonModule::initialise(slot, yukon);
  }

  void AudioAmpModule::reset() {
    init_slow_output(slow_sda, true);
    init_slow_output(slow_scl, true);
    init_slow_output(amp_en, false);

    // Stop the player's audio, if it has any
    wav_player->stop_i2s();
  }

  WavPlayer& AudioAmpModule::player() {
    check_initialised();
    return *wav_player;
  }

  void AudioAmpModule::enable() {
    check_initialised();
    if(is_enabled()) {
      return;
    }

    tca_gpio_set_output(amp_en, true);

    // Pre-Reset Configuration
    write_i2c_reg(PAGE, 0x01);  // Page 1
    write_i2c_reg(0x37, 0x3a);  // Bypass

    write_i2c_reg(PAGE, 0xFD);  // Page FD
    write_i2c_reg(0x0D, 0x0D);  // Access page
    write_i2c_reg(0x06, 0xC1);  // Set Dmin

    write_i2c_reg(PAGE, 0x01);  // Page 1
    write_i2c_reg(0x19, 0xC0);  // Force modulation
    write_i2c_reg(PAGE, 0xFD);  // Page FD
    write_i2c_reg(0x0D, 0x0D);  // Access page
    write_i2c_reg(0x06, 0xD5);  // Set Dmin

    // Software Reset
    write_i2c_reg(PAGE, 0x00);  // Page 0
    write_i2c_reg(0x7F, 0x00);  // Book 0
    write_i2c_reg(0x01, 0x01);  // Software Reset

    // Post-Reset Configuration
    write_i2c_reg(PAGE, 0x01);  // Page 1
    write_i2c_reg(0x37, 0x3a);  // Bypass

    write_i2c_reg(PAGE, 0xFD);  // Page FD
    write_i2c_reg(0x0D, 0x0D);  // Access page
    write_i2c_reg(0x06, 0xC1);  // Set Dmin
    write_i2c_reg(0x06, 0xD5);  // Set Dmin

    // Initial Device Configuration - PWR_MODE0
    write_i2c_reg(PAGE, 0x00);  // Page 0
    write_i2c_reg(0x0E, 0x44);  // TDM tx vsns transmit enable with slot 4
    write_i2c_reg(0x0F, 0x40);  // TDM tx isns transmit enable with slot 0

    write_i2c_reg(PAGE, 0x01);  // Page 1
    write_i2c_reg(0x21, 0x00);  // Disable Comparator Hysterisis
    write_i2c_reg(0x17, 0xC8);  // SARBurstMask=0
    write_i2c_reg(0x19, 0x00);  // LSR Mode
    write_i2c_reg(0x35, 0x74);  // Noise minimized

    write_i2c_reg(PAGE, 0xFD);  // Page FD
    write_i2c_reg(0x0D, 0x0D);  // Access page
    write_i2c_reg(0x3E, 0x4A);  // Optimal Dmin
    write_i2c_reg(0x0D, 0x00);  // Remove access

    write_i2c_reg(PAGE, 0x00);            // Page 0
    write_i2c_reg(CHNL_0, 0xA8);          // PWR_MODE0 selected
    write_i2c_reg(PVDD_UVLO, 0x00);       // PVDD UVLO set to 2.76V
    write_i2c_reg(DC_BLK0, 0xA1);         // VBAT1S_MODE set to internally generated
    write_i2c_reg(DVC, 0x68);             // Go to a low default
    write_i2c_reg(INT_CLK_CFG, 0x99 + 0b0100000);   // CLK_PWR_UD_EN enabled with a long time, so the output stays active without muting

    write_i2c_reg(INT_MASK0, 0xFF);
    write_i2c_reg(INT_MASK1, 0xFF);
    write_i2c_reg(INT_MASK2, 0xFF);
    write_i2c_reg(INT_MASK3, 0xFF);
    write_i2c_reg(INT_MASK4, 0xFF);

    write_i2c_reg(MODE_CTRL, 0x80);       // Play audio, power up with playback, IV enabled

    // Start the I2S output, which plays silence until something plays
    wav_player->start_i2s();
  }

  void AudioAmpModule::disable() {
    check_initialised();
    if(is_enabled()) {
      wav_player->stop_i2s();
    }

    tca_gpio_set_output(amp_en, false);
  }

  bool AudioAmpModule::is_enabled() {
    check_initialised();
    return tca_gpio_get_output(amp_en);
  }

  void AudioAmpModule::exit_soft_shutdown() {
    write_i2c_reg(MODE_CTRL, 0x80);
  }

  void AudioAmpModule::set_volume(float volume) {
    if(volume < 0.0f || volume > 1.0f) {
      panic("Volume out of range. Expected 0.0 to 1.0");
    }

    write_i2c_reg(DVC, (uint8_t)((1.0f - volume) * 0xC8));
  }

  float AudioAmpModule::read_temperature(uint samples) {
    return read_adc2_as_temp(samples);
  }

  void AudioAmpModule::assign_monitor_action(MonitorAction callback_function) {
    monitor_action_callback = callback_function;
  }

  YukonError AudioAmpModule::monitor() {
    // Read more of any WAV file playing, as this runs often while a program waits
    wav_player->update();

    float temperature_now = read_temperature();
    if(temperature_now > temperature_limit) {
      return set_error(YukonError::OVER_TEMPERATURE, "Temperature of %sC exceeded the set limit of %sC! Turning off output",
                       FloatRepr(temperature_now).c_str(), FloatRepr(temperature_limit).c_str());
    }

    // Run some user action based on the latest readings
    if(monitor_action_callback != nullptr) {
      monitor_action_callback(temperature_now);
    }

    readings.temperature.add(temperature_now);
    count_avg++;
    return YukonError::NONE;
  }

  void AudioAmpModule::print_readings() const {
    printf("[Slot%u] ", slot != nullptr ? slot->ID : 0);
    readings.temperature.print("T");
  }

  void AudioAmpModule::process_readings() {
    readings.temperature.process(count_avg);
    count_avg = 0;    // Clear the count to prevent process readings acting more than once
  }

  void AudioAmpModule::clear_readings() {
    readings.temperature.clear();
    count_avg = 0;
  }

  void AudioAmpModule::write_i2c_reg(uint8_t reg, uint8_t data) {
    check_initialised();
    start_i2c();
    write_i2c_byte(AMP_I2C_ADDRESS << 1);
    write_i2c_byte(reg);
    write_i2c_byte(data);
    end_i2c();
  }

  uint8_t AudioAmpModule::read_i2c_reg(uint8_t reg) {
    check_initialised();
    start_i2c();
    write_i2c_byte(AMP_I2C_ADDRESS << 1);
    write_i2c_byte(reg);
    end_i2c();

    start_i2c();
    write_i2c_byte((AMP_I2C_ADDRESS << 1) | 0x01);
    uint8_t number = read_i2c_byte();
    end_i2c();
    return number;
  }

  bool AudioAmpModule::detect_i2c() {
    check_initialised();
    start_i2c();
    bool ack = write_i2c_byte((AMP_I2C_ADDRESS << 1) | 0x01);
    end_i2c();
    return ack;
  }

  void AudioAmpModule::start_i2c() {
    tca_change_output_mask(chip, sda_bit, 0);   // Data to low
    tca_change_output_mask(chip, scl_bit, 0);   // Clock to low
  }

  void AudioAmpModule::end_i2c() {
    tca_change_output_mask(chip, scl_bit, scl_bit);   // Clock to high
    tca_change_output_mask(chip, sda_bit, sda_bit);   // Data to high
  }

  bool AudioAmpModule::write_i2c_byte(uint8_t number) {
    uint16_t mask = scl_bit | sda_bit;    // Change both the data and the clock together
    for(uint8_t bit = 0x80; bit > 0; bit >>= 1) {
      tca_change_output_mask(chip, mask, (number & bit) ? sda_bit : 0);   // New data and clock to low
      tca_change_output_mask(chip, scl_bit, scl_bit);                     // Clock to high
    }
    tca_change_output_mask(chip, scl_bit, 0);                             // Clock to low

    // Release the data line for the acknowledge, which the amp pulls low
    tca_gpio_set_config(slow_sda, false);
    tca_change_output_mask(chip, scl_bit, scl_bit);   // Clock to high
    bool ack = !tca_gpio_get_input(slow_sda);
    tca_change_output_mask(chip, scl_bit, 0);         // Clock to low
    tca_gpio_set_config(slow_sda, true);
    return ack;
  }

  uint8_t AudioAmpModule::read_i2c_byte() {
    tca_gpio_set_config(slow_sda, false);
    uint8_t number = 0;
    for(uint8_t bit = 0x80; bit > 0; bit >>= 1) {
      tca_change_output_mask(chip, scl_bit, scl_bit);   // Clock to high
      if(tca_gpio_get_input(slow_sda)) {
        number |= bit;
      }
      tca_change_output_mask(chip, scl_bit, 0);         // Clock to low
    }

    // Clock out a not-acknowledge, ending the read
    tca_change_output_mask(chip, scl_bit, scl_bit);     // Clock to high
    tca_change_output_mask(chip, scl_bit, 0);           // Clock to low
    tca_gpio_set_config(slow_sda, true);
    return number;
  }

}
