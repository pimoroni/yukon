// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// The Yukon class, which runs the board the way the Python library's Yukon class does. It detects
// and verifies the modules in each slot, and enables the main output only when the input voltage is
// safe. Once enabled, monitor() checks voltage, current and temperature, and disables the output on
// any breach. The modules themselves derive from YukonModule in modules/common.hpp.
//
// A call that can fail at run time returns a YukonError, and last_error_message() describes the
// failure. Where the Python library disables the output before raising, so does this.
//
// Misuse stops the program with panic(), where the Python library raises a ValueError or
// RuntimeError. An out of range slot is one example.

#pragma once

#include <initializer_list>
#include "pico/stdlib.h"
#include "errors.hpp"
#include "float_repr.hpp"
#include "logging.hpp"
#include "slots.hpp"
#include "modules.hpp"

namespace pimoroni {

  // A set of slots, given as true for all of them, false for none, or a list of slot IDs such as
  // {1, 3}. It stands in for the Python library's arguments that take a bool or a list of slots.
  class SlotList {
  public:
    static constexpr uint8_t ALL_SLOTS = (1u << NUM_SLOTS) - 1;

  private:
    uint8_t mask;

  public:
    SlotList(bool all = false) : mask(all ? ALL_SLOTS : 0) {}
    SlotList(std::initializer_list<uint> slot_ids);

    // A bare number would otherwise convert to true and mean every slot, so a single slot is given as {3}
    SlotList(int) = delete;
    SlotList(uint) = delete;

    void add(uint slot_id);
    bool contains(uint slot_id) const;
    bool empty() const { return mask == 0; }
    uint8_t bits() const { return mask; }
  };

  class Yukon {
  public:
    static constexpr uint SWITCH_A = 0;
    static constexpr uint SWITCH_B = 1;
    static constexpr uint SWITCH_USER = 2;

    static constexpr float DEFAULT_VOLTAGE_LIMIT = 17.2f;
    static constexpr float VOLTAGE_LOWER_LIMIT = 4.8f;
    static constexpr float VOLTAGE_ZERO_LEVEL = 0.2f;
    static constexpr float VOLTAGE_SHORT_LEVEL = 0.5f;
    static constexpr float DEFAULT_CURRENT_LIMIT = 20.0f;
    static constexpr float DEFAULT_TEMPERATURE_LIMIT = 80.0f;
    static constexpr float ABSOLUTE_MAX_VOLTAGE_LIMIT = 18.0f;
    static constexpr uint UNDERVOLTAGE_COUNT_LIMIT = 3;

    static constexpr uint DETECTION_SAMPLES = 64;
    static constexpr float DETECTION_ADC_LOW = 0.2f;
    static constexpr float DETECTION_ADC_HIGH = 3.2f;

    // The wait before each shared ADC sample. Back-to-back sampling pulls down a high-impedance input,
    // such as a Potentiometer module's ADC1, enough to change its detected level
    static constexpr uint32_t ADC_SAMPLE_INTERVAL_US = 20;

    static constexpr uint CURRENT_SENSE_ADDR = 12;      // 0b1100
    static constexpr uint TEMP_SENSE_ADDR = 13;         // 0b1101
    static constexpr uint VOLTAGE_OUT_SENSE_ADDR = 14;  // 0b1110
    static constexpr uint VOLTAGE_IN_SENSE_ADDR = 15;   // 0b1111

    static constexpr uint32_t OUTPUT_STABLISE_TIMEOUT_US = 200 * 1000;  // The time to wait for the output voltage to stablise after being enabled
    static constexpr uint32_t OUTPUT_STABLISE_TIME_US = 10 * 1000;
    static constexpr float OUTPUT_STABLISE_V_DIFF = 0.1f;

    // The time between output readings while it stabilises, matching the Python library's loop on
    // an RP2040 at 125 MHz. OUTPUT_STABLISE_V_DIFF is a change between successive readings, so a
    // rising output only gets the same verdict from both when they read at the same rate.
    static constexpr uint32_t OUTPUT_STABLISE_SAMPLE_US = 330;

    static constexpr uint32_t OUTPUT_DISSIPATE_TIMEOUT_US = 5 * 1000 * 1000;  // The time to wait for the voltage to dissipate below the level needed for module detection
    static constexpr uint32_t OUTPUT_DISSIPATE_TIME_US = 10 * 1000;
    static constexpr float OUTPUT_DISSIPATE_LEVEL = 2.0f;                     // The voltage below which we can reliably obtain the address of attached modules

    // The most module types add_known_module() can hold
    static constexpr uint MAX_KNOWN_MODULES = 16;

    // A function that monitor() calls with each set of board readings that passed its checks
    typedef void (*MonitorAction)(float voltage_in, float voltage_out, float current, float temperature);

    // The minimum, maximum and average of each board reading since clear_readings(). The averages
    // hold sums until process_readings() divides them.
    struct Readings {
      float voltage_in_max;
      float voltage_in_min;
      float voltage_in_avg;
      float voltage_out_max;
      float voltage_out_min;
      float voltage_out_avg;
      float current_max;
      float current_min;
      float current_avg;
      float temperature_max;
      float temperature_min;
      float temperature_avg;
    };

  private:
    static constexpr uint ERROR_MESSAGE_LENGTH = 384;   // Holds the longest message, about 300 characters

    float voltage_limit;
    float current_limit;
    float temperature_limit;

    YukonModule* slot_assignments[NUM_SLOTS] = {};

    const ModuleType* known_modules[MAX_KNOWN_MODULES] = {};
    uint num_known_modules = 0;

    MonitorAction monitor_action_callback = nullptr;

    uint undervoltage_count = 0;
    Readings readings;
    uint count_avg = 0;

    char error_message[ERROR_MESSAGE_LENGTH] = {};

  public:
    Yukon(float voltage_limit = DEFAULT_VOLTAGE_LIMIT, float current_limit = DEFAULT_CURRENT_LIMIT,
          float temperature_limit = DEFAULT_TEMPERATURE_LIMIT, logging::Level logging_level = logging::LOG_INFO);

    // Set up the expanders, the shared ADC and the slot pins. The main output starts disabled. Call
    // once, after stdio_init_all() if the log messages are wanted.
    void init();
    void reset();

    void change_logging(logging::Level logging_level);

    // Add a module type to those that detection and registration recognise. A type that shares an
    // address with a known type stops the program, unless first= puts it ahead of the known types so
    // it takes the addresses they share.
    void add_known_module(const ModuleType& module_type, bool first = false);

    YukonError find_slots_with(const ModuleType& module_type, SlotList& slots);
    void register_with_slot(YukonModule& module, uint slot_id);
    void register_with_slot(YukonModule& module, const Slot& slot);
    void deregister_slot(uint slot_id);
    void deregister_slot(const Slot& slot);

    // Detect the module in a slot. detected is nullptr for an empty slot, and YukonModule::TYPE for
    // an occupied slot whose address no known module claims.
    YukonError detect_in_slot(uint slot_id, const ModuleType*& detected);
    YukonError detect_in_slot(const Slot& slot, const ModuleType*& detected);

    // Verify the modules in each slot against those registered, check no two registered modules need
    // the same hardware, such as a PWM slice, then initialise them. allow_shared_hardware= lets the
    // slots given share hardware, with only a warning.
    YukonError verify_and_initialise(SlotList allow_unregistered = false, SlotList allow_undetected = false,
                                     SlotList allow_discrepencies = false, bool allow_no_modules = false,
                                     SlotList allow_shared_hardware = false);

    bool is_pressed(uint switch_id);
    bool is_boot_pressed();
    bool is_led_on(uint switch_id);
    void set_led(uint switch_id, bool value);

    YukonError enable_main_output();
    void disable_main_output();
    bool is_main_output_enabled();

    float read_input_voltage(uint samples = 1);
    float read_output_voltage(uint samples = 1);
    float read_current(uint samples = 1);
    float read_temperature(uint samples = 1);
    float read_slot_adc1(const Slot& slot, uint samples = 1);
    float read_slot_adc2(const Slot& slot, uint samples = 1);

    void assign_monitor_action(MonitorAction callback_function);

    // Check the board and every registered module once. under_voltage_counter is how many
    // consecutive low input readings are tolerated before UNDER_VOLTAGE is returned.
    YukonError monitor(uint under_voltage_counter = UNDERVOLTAGE_COUNT_LIMIT);
    YukonError monitored_sleep(float seconds, bool include_modules = true);
    YukonError monitored_sleep_ms(uint32_t ms, bool include_modules = true);
    YukonError monitor_until(absolute_time_t end, bool include_modules = true);
    YukonError monitor_once(bool include_modules = true);

    Readings get_readings() const;
    void print_readings(bool include_modules = true) const;
    void process_readings();
    void clear_readings();

    // The message describing the last error a call returned
    const char* last_error_message() const { return error_message; }

  private:
    YukonError set_error(YukonError error, const char* format, ...) __attribute__((format(printf, 3, 4)));
    const Slot& check_slot(uint slot_id);
    YukonError check_output_dissipated(const char* message);
    const ModuleType* match_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3);
    const ModuleType* detect_module(const Slot& slot);
    YukonError verify_modules(SlotList allow_unregistered, SlotList allow_undetected,
                              SlotList allow_discrepencies, bool allow_no_modules);
    YukonError check_peripherals(SlotList allow_shared_hardware);
    // Check if any address matches both module types
    static bool shares_address(const ModuleType& type_a, const ModuleType& type_b);
    bool is_known_module(const ModuleType& module_type) const;
    void deselect_address();
    void select_address(uint address);
    float shared_adc_u16(uint samples);
    float shared_adc_voltage(uint samples);
    void clear_counts_and_readings();
  };

}
