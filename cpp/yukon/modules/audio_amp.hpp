// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#pragma once

#include <optional>
#include "common.hpp"
#include "../devices/audio.hpp"

namespace pimoroni {

  class AudioAmpModule : public YukonModule {
  public:
    static const ModuleType TYPE;
    static bool is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3);

    static constexpr uint8_t AMP_I2C_ADDRESS = 0x38;
    static constexpr float TEMPERATURE_THRESHOLD = 50.0f;

    // A function that monitor() calls with each set of readings that passed its checks
    typedef void (*MonitorAction)(float temperature);

    // The readings gathered by monitor() since clear_readings()
    struct Readings {
      ReadingRange temperature;
    };

  private:
    uint pio_index;
    uint sm;
    float temperature_limit;
    std::optional<WavPlayer> wav_player;

    uint amp_en = 0;
    uint slow_sda = 0;
    uint slow_scl = 0;
    uint8_t chip = 0;
    uint16_t sda_bit = 0;
    uint16_t scl_bit = 0;

    MonitorAction monitor_action_callback = nullptr;
    Readings readings;
    uint count_avg = 0;

  public:
    // Construct a module playing audio from the PIO (0 or 1) and state machine (0 to 3) given, where the
    // Python library takes an I2S ID. temperature_limit= lowers, but cannot raise, the temperature at
    // which monitor() turns off the output.
    AudioAmpModule(uint pio, uint sm, float temperature_limit = TEMPERATURE_THRESHOLD);

    const ModuleType& type() const override { return TYPE; }
    void initialise(const Slot& slot, Yukon& yukon) override;
    void reset() override;

    // The WAV and tone player, the Python library's player attribute
    WavPlayer& player();

    // Power up and configure the amp, then start its audio, which is silence until something plays
    void enable();
    void disable();
    bool is_enabled();

    // Wake the amp after it has shut itself down, which it may do after a play. This adds around 16 ms.
    void exit_soft_shutdown();

    // Set the volume, from 0.0 to 1.0
    void set_volume(float volume);

    float read_temperature(uint samples = 1);

    void assign_monitor_action(MonitorAction callback_function);
    YukonError monitor() override;
    Readings get_readings() const { return readings; }
    void print_readings() const override;
    void process_readings() override;
    void clear_readings() override;

    // Read and write the amp's registers, over an I2C driven through the slot's slow IO
    void write_i2c_reg(uint8_t reg, uint8_t data);
    uint8_t read_i2c_reg(uint8_t reg);

    // Check if the amp acknowledges its address
    bool detect_i2c();

  private:
    void start_i2c();
    void end_i2c();

    // Write a byte, returning whether the amp acknowledged it
    bool write_i2c_byte(uint8_t number);
    uint8_t read_i2c_byte();
  };

}
