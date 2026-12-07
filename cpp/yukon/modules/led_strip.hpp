// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#pragma once

#include <optional>
#include "ws2812.hpp"
#include "apa102.hpp"
#include "common.hpp"

namespace pimoroni {

  class LEDStripModule : public YukonModule {
  public:
    static const ModuleType TYPE;
    static bool is_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3);

    static constexpr uint NEOPIXEL = 0;
    static constexpr uint DUAL_NEOPIXEL = 1;
    static constexpr uint DOTSTAR = 2;
    static constexpr uint STRIP_1 = 0;     // Only for DUAL_NEOPIXEL strip_type
    static constexpr uint STRIP_2 = 1;     // Only for DUAL_NEOPIXEL strip_type
    static constexpr float TEMPERATURE_THRESHOLD = 80.0f;

    // A function that monitor() calls with each set of readings that passed its checks
    typedef void (*MonitorAction)(bool power_good, float temperature);

    // The readings gathered by monitor() since clear_readings(). power_good is whether it stayed good.
    struct Readings {
      bool power_good;
      ReadingRange temperature;
    };

    // Whether monitor() returns a FAULT when the strip power reports as not good
    bool halt_on_not_pgood;

  private:
    float temperature_limit;
    uint strip_type;
    uint pio_index;
    uint sm;
    uint num_leds[2];
    float brightness;
    char module_name[32];

    std::optional<plasma::WS2812> ws2812_strips[2];
    std::optional<plasma::APA102> apa102_strip;
    uint power_good = 0;
    uint power_en = 0;
    bool last_pgood = false;

    MonitorAction monitor_action_callback = nullptr;
    Readings readings = { true, {} };
    uint count_avg = 0;

  public:
    // Construct a module driving a NEOPIXEL or DOTSTAR strip of num_leds, or two DUAL_NEOPIXEL strips
    // of num_leds each, from the PIO (0 or 1) and state machine (0 to 3) given. A second
    // DUAL_NEOPIXEL strip uses the next state machine. brightness only applies to DOTSTAR.
    // temperature_limit= lowers, but cannot raise, the temperature at which monitor() turns off the output.
    LEDStripModule(uint strip_type, uint pio, uint sm, uint num_leds, float brightness = 1.0f, bool halt_on_not_pgood = false,
                   float temperature_limit = TEMPERATURE_THRESHOLD);

    // Construct a module driving two DUAL_NEOPIXEL strips of different lengths, such as {30, 60}
    LEDStripModule(uint strip_type, uint pio, uint sm, const uint (&num_leds)[2], float brightness = 1.0f, bool halt_on_not_pgood = false,
                   float temperature_limit = TEMPERATURE_THRESHOLD);

    const ModuleType& type() const override { return TYPE; }
    const char* name() const override { return module_name; }
    void initialise(const Slot& slot, Yukon& yukon) override;
    void reset() override;

    // The number of strips, 2 with the DUAL_NEOPIXEL strip_type and 1 otherwise
    uint num_strips() const;

    // The strip of a NEOPIXEL module, the strips of a DUAL_NEOPIXEL module, or the strip of a DOTSTAR
    // module. Each stops the program with panic() for any other strip_type.
    plasma::WS2812& strip();
    plasma::WS2812& strip1();
    plasma::WS2812& strip2();
    plasma::APA102& dotstar_strip();

    void enable();
    void disable();
    bool is_enabled();
    bool read_power_good();
    float read_temperature(uint samples = 1);

    void assign_monitor_action(MonitorAction callback_function);
    YukonError monitor() override;
    Readings get_readings() const { return readings; }
    void print_readings() const override;
    void process_readings() override;
    void clear_readings() override;

  private:
    void setup(uint strip_type, uint pio, uint sm, uint num_leds_1, uint num_leds_2, bool dual_lengths);
  };

}
