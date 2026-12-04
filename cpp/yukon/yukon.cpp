// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <iterator>
#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "tca9555.h"
#include "yukon.hpp"
#include "conversion.hpp"

namespace pimoroni {

  namespace {
    // The shared ADC's GPIO29 is ADC input 3
    constexpr uint SHARED_ADC_INPUT = 3;

    // The multiplexer pins are all on the first expander. Its masks address pins 0 to 15.
    constexpr uint8_t ADC_IO_CHIP = 0;
    constexpr uint16_t ADC_IO_EN_1 = 1u << (yukon_pins::ADC_MUX_EN_1 % TCA9555_GPIO_COUNT);
    constexpr uint16_t ADC_IO_EN_2 = 1u << (yukon_pins::ADC_MUX_EN_2 % TCA9555_GPIO_COUNT);
    constexpr uint16_t ADC_IO_ADDR_1 = 1u << (yukon_pins::ADC_ADDR_1 % TCA9555_GPIO_COUNT);
    constexpr uint16_t ADC_IO_ADDR_2 = 1u << (yukon_pins::ADC_ADDR_2 % TCA9555_GPIO_COUNT);
    constexpr uint16_t ADC_IO_ADDR_3 = 1u << (yukon_pins::ADC_ADDR_3 % TCA9555_GPIO_COUNT);
    constexpr uint16_t ADC_IO_MASK = ADC_IO_EN_1 | ADC_IO_EN_2 | ADC_IO_ADDR_1 | ADC_IO_ADDR_2 | ADC_IO_ADDR_3;

    // The expander state init() writes, the same as the MicroPython firmware writes at boot. Every
    // output is low except the two active-low multiplexer enables, so the main output starts
    // disabled. A set config bit makes a pin an input.
    constexpr uint16_t EXPANDER0_OUTPUT = 0x8800;
    constexpr uint16_t EXPANDER0_CONFIG = 0x07BF;
    constexpr uint16_t EXPANDER1_OUTPUT = 0x0000;
    constexpr uint16_t EXPANDER1_CONFIG = 0xFCE6;
  }


  //--------------------------------------------------
  // SlotList
  //--------------------------------------------------
  SlotList::SlotList(std::initializer_list<uint> slot_ids) : mask(0) {
    for(uint slot_id : slot_ids) {
      add(slot_id);
    }
  }

  void SlotList::add(uint slot_id) {
    if(slot_id < 1 || slot_id > NUM_SLOTS) {
      panic("slot index out of range. Expected 1 to 6");
    }
    mask |= 1u << (slot_id - 1);
  }

  bool SlotList::contains(uint slot_id) const {
    return slot_id >= 1 && slot_id <= NUM_SLOTS && (mask & (1u << (slot_id - 1))) != 0;
  }


  //--------------------------------------------------
  // Yukon
  //--------------------------------------------------
  Yukon::Yukon(float voltage_limit, float current_limit, float temperature_limit, logging::Level logging_level)
    : voltage_limit(std::min(voltage_limit, ABSOLUTE_MAX_VOLTAGE_LIMIT))
    , current_limit(current_limit)
    , temperature_limit(temperature_limit) {
    logging::level = logging_level;
    clear_counts_and_readings();

    // Copy the library's module types in their listed order, where the first to match an address wins
    static_assert(std::size(KNOWN_MODULES) <= MAX_KNOWN_MODULES);
    for(const ModuleType* module_type : KNOWN_MODULES) {
      known_modules[num_known_modules++] = module_type;
    }
  }

  void Yukon::init() {
    logging::info("> Running Yukon C++ library\n");

    // Isolate the slot GPIO, so nothing drives a module before its class sets the pins up
    for(uint gpio = SLOT1.FAST1; gpio <= SLOT6.FAST4; gpio++) {
      gpio_init(gpio);
      hw_clear_bits(&pads_bank0_hw->io[gpio], PADS_BANK0_GPIO0_IE_BITS | PADS_BANK0_GPIO0_PUE_BITS | PADS_BANK0_GPIO0_PDE_BITS);
      hw_set_bits(&pads_bank0_hw->io[gpio], PADS_BANK0_GPIO0_OD_BITS);
    }

    // Write each expander's outputs before its config, so a pin becoming an output starts at its set level
    tca_set_output_port(0, EXPANDER0_OUTPUT);
    tca_set_polarity_port(0, 0x0000);
    tca_set_config_port(0, EXPANDER0_CONFIG);

    tca_set_output_port(1, EXPANDER1_OUTPUT);
    tca_set_polarity_port(1, 0x0000);
    tca_set_config_port(1, EXPANDER1_CONFIG);

    adc_init();
    adc_gpio_init(yukon_pins::SHARED_ADC);

    clear_counts_and_readings();
  }

  void Yukon::reset() {
    logging::debug("[Yukon] Resetting\n");

    // Only disable the output if enabled (avoids duplicate messages)
    if(is_main_output_enabled()) {
      disable_main_output();
    }

    deselect_address();

    set_led(SWITCH_A, false);
    set_led(SWITCH_B, false);

    // Configure each module so they go back to their default states
    for(YukonModule* module : slot_assignments) {
      if(module != nullptr && module->is_initialised()) {
        module->reset();
      }
    }
  }

  void Yukon::change_logging(logging::Level logging_level) {
    logging::level = logging_level;
  }

  YukonError Yukon::set_error(YukonError error, const char* format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(error_message, ERROR_MESSAGE_LENGTH, format, args);
    va_end(args);
    return error;
  }

  const Slot& Yukon::check_slot(uint slot_id) {
    if(slot_id < 1 || slot_id > NUM_SLOTS) {
      panic("slot index out of range. Expected 1 to 6");
    }
    return *SLOTS[slot_id - 1];
  }

  YukonError Yukon::check_output_dissipated(const char* message) {
    logging::info("> Checking output voltage ...\n");
    float voltage = read_output_voltage();
    logging::debug("Output Voltage = %s V\n", FloatRepr(voltage).c_str());
    if(voltage >= OUTPUT_DISSIPATE_LEVEL) {
      logging::warn("> Waiting for output voltage to dissipate ...\n");

      uint64_t start = time_us_64();
      bool below = false;
      uint64_t first_below_time = 0;
      while(true) {
        float new_voltage = read_output_voltage();
        logging::debug("Output Voltage = %s V\n", FloatRepr(new_voltage).c_str());
        uint64_t new_time = time_us_64();
        if(new_voltage < OUTPUT_DISSIPATE_LEVEL) {
          if(!below) {
            below = true;
            first_below_time = new_time;
          }
          else if(new_time - first_below_time > OUTPUT_DISSIPATE_TIME_US) {
            break;
          }
        }
        else {
          below = false;
        }

        if(new_time - start > OUTPUT_DISSIPATE_TIMEOUT_US) {
          return set_error(YukonError::FAULT, "[Yukon] Output voltage did not dissipate in an acceptable time. Aborting %s", message);
        }
      }
    }
    return YukonError::NONE;
  }

  void Yukon::add_known_module(const ModuleType& module_type, bool first) {
    if(is_known_module(module_type)) {
      panic("'%s' is already a known module", module_type.NAME);
    }
    if(num_known_modules >= MAX_KNOWN_MODULES) {
      panic("Cannot add '%s'. The list of known modules is full", module_type.NAME);
    }

    // Check if a known type would take an address this type matches
    if(!first) {
      for(uint i = 0; i < num_known_modules; i++) {
        if(shares_address(module_type, *known_modules[i])) {
          panic("'%s' shares an address with '%s'. Give it a different is_module(), or add it with `first=true` to have it detected instead of '%s'",
                module_type.NAME, known_modules[i]->NAME, known_modules[i]->NAME);
        }
      }
    }

    if(first) {
      for(uint i = num_known_modules; i > 0; i--) {
        known_modules[i] = known_modules[i - 1];
      }
      known_modules[0] = &module_type;
    }
    else {
      known_modules[num_known_modules] = &module_type;
    }
    num_known_modules++;
  }

  bool Yukon::shares_address(const ModuleType& type_a, const ModuleType& type_b) {
    const ADCLevel levels[] = { ADC_LOW, ADC_HIGH, ADC_FLOAT };
    const bool states[] = { false, true };
    for(ADCLevel adc1 : levels) {
      for(ADCLevel adc2 : levels) {
        for(bool slow1 : states) {
          for(bool slow2 : states) {
            for(bool slow3 : states) {
              if(type_a.is_module(adc1, adc2, slow1, slow2, slow3) && type_b.is_module(adc1, adc2, slow1, slow2, slow3)) {
                return true;
              }
            }
          }
        }
      }
    }
    return false;
  }

  bool Yukon::is_known_module(const ModuleType& module_type) const {
    for(uint i = 0; i < num_known_modules; i++) {
      if(known_modules[i] == &module_type) {
        return true;
      }
    }
    return false;
  }

  YukonError Yukon::find_slots_with(const ModuleType& module_type, SlotList& slots) {
    if(is_main_output_enabled()) {
      panic("Cannot find slots with modules whilst the main output is active");
    }

    YukonError error = check_output_dissipated("module finding");
    if(error != YukonError::NONE) {
      return error;
    }

    logging::info("> Finding slots with '%s' module\n", module_type.NAME);

    slots = SlotList();
    for(const Slot* slot : SLOTS) {
      logging::info("[Slot%u] ", slot->ID);
      const ModuleType* detected = detect_module(*slot);

      if(detected == &module_type) {
        logging::info("Found '%s' module\n", detected->NAME);
        slots.add(slot->ID);
      }
      else {
        logging::info("No '%s' module\n", module_type.NAME);
      }
    }

    logging::info("\n");
    return YukonError::NONE;
  }

  void Yukon::register_with_slot(YukonModule& module, uint slot_id) {
    if(is_main_output_enabled()) {
      panic("Cannot register modules with slots whilst the main output is active");
    }

    const Slot& slot = check_slot(slot_id);

    if(!is_known_module(module.type())) {
      panic("'%s' is not a known module. If this is a custom module, add it with add_known_module()", module.name());
    }

    if(slot_assignments[slot.ID - 1] != nullptr) {
      panic("The selected slot is already populated");
    }
    slot_assignments[slot.ID - 1] = &module;
  }

  void Yukon::register_with_slot(YukonModule& module, const Slot& slot) {
    register_with_slot(module, slot.ID);
  }

  void Yukon::deregister_slot(uint slot_id) {
    if(is_main_output_enabled()) {
      panic("Cannot deregister module slots whilst the main output is active");
    }

    const Slot& slot = check_slot(slot_id);

    YukonModule* module = slot_assignments[slot.ID - 1];
    if(module != nullptr) {
      module->deregister();
      slot_assignments[slot.ID - 1] = nullptr;
    }
  }

  void Yukon::deregister_slot(const Slot& slot) {
    deregister_slot(slot.ID);
  }

  const ModuleType* Yukon::match_module(ADCLevel adc1_level, ADCLevel adc2_level, bool slow1, bool slow2, bool slow3) {
    for(uint i = 0; i < num_known_modules; i++) {
      if(known_modules[i]->is_module(adc1_level, adc2_level, slow1, slow2, slow3)) {
        return known_modules[i];
      }
    }
    if(YukonModule::is_module(adc1_level, adc2_level, slow1, slow2, slow3)) {
      return &YukonModule::TYPE;
    }
    return nullptr;
  }

  const ModuleType* Yukon::detect_module(const Slot& slot) {
    tca_gpio_set_config(slot.SLOW1, false);
    tca_gpio_set_config(slot.SLOW2, false);
    tca_gpio_set_config(slot.SLOW3, false);

    float adc1_val = read_slot_adc1(slot, DETECTION_SAMPLES);
    float adc2_val = read_slot_adc2(slot, DETECTION_SAMPLES);

    bool slow1 = tca_gpio_get_input(slot.SLOW1);
    bool slow2 = tca_gpio_get_input(slot.SLOW2);
    bool slow3 = tca_gpio_get_input(slot.SLOW3);

    logging::debug("ADC1 = %s, ADC2 = %s, SLOW1 = %u, SLOW2 = %u, SLOW3 = %u, ",
                   FloatRepr(adc1_val).c_str(), FloatRepr(adc2_val).c_str(), slow1, slow2, slow3);

    // Convert the ADC voltage to a LOW, FLOAT, or HIGH level
    ADCLevel adc1_level = adc1_val <= DETECTION_ADC_LOW ? ADC_LOW : adc1_val >= DETECTION_ADC_HIGH ? ADC_HIGH : ADC_FLOAT;
    ADCLevel adc2_level = adc2_val <= DETECTION_ADC_LOW ? ADC_LOW : adc2_val >= DETECTION_ADC_HIGH ? ADC_HIGH : ADC_FLOAT;

    const ModuleType* detected = match_module(adc1_level, adc2_level, slow1, slow2, slow3);

    deselect_address();

    return detected;
  }

  YukonError Yukon::detect_in_slot(uint slot_id, const ModuleType*& detected) {
    if(is_main_output_enabled()) {
      panic("Cannot detect module whilst the main output is active");
    }

    YukonError error = check_output_dissipated("module detection");
    if(error != YukonError::NONE) {
      return error;
    }

    detected = detect_module(check_slot(slot_id));
    return YukonError::NONE;
  }

  YukonError Yukon::detect_in_slot(const Slot& slot, const ModuleType*& detected) {
    return detect_in_slot(slot.ID, detected);
  }

  YukonError Yukon::verify_modules(SlotList allow_unregistered, SlotList allow_undetected, SlotList allow_discrepencies, bool allow_no_modules) {
    bool raise_unregistered = false;
    bool raise_undetected = false;
    bool raise_discrepency = false;
    uint unregistered_slots = 0;

    for(const Slot* slot : SLOTS) {
      YukonModule* module = slot_assignments[slot->ID - 1];
      logging::info("[Slot%u] ", slot->ID);
      const ModuleType* detected = detect_module(*slot);

      if(detected == nullptr) {
        if(module != nullptr) {
          logging::info("No module detected! Expected a '%s' module.\n", module->name());
          if(!allow_undetected.contains(slot->ID)) {
            raise_undetected = true;
          }
        }
        else {
          logging::info("Module slot is empty.\n");
          unregistered_slots++;
        }
      }
      else {
        if(module != nullptr) {
          if(&module->type() == detected) {
            logging::info("'%s' module detected and registered.\n", module->name());
          }
          else {
            logging::info("Module discrepency! Expected a '%s' module, but detected a '%s' module.\n", module->name(), detected->NAME);
            if(!allow_discrepencies.contains(slot->ID)) {
              raise_discrepency = true;
            }
          }
        }
        else {
          logging::info("'%s' module detected but not registered.\n", detected->NAME);
          if(!allow_unregistered.contains(slot->ID)) {
            raise_unregistered = true;
          }
          unregistered_slots++;
        }
      }
    }

    if(!allow_no_modules && unregistered_slots == NUM_SLOTS) {
      return set_error(YukonError::VERIFICATION, "No modules have been registered with Yukon. At least one module needs to be registered to enable the output, or disable this warning with `allow_no_modules=true`.");
    }

    if(raise_discrepency) {
      return set_error(YukonError::VERIFICATION, "Detected a different combination of modules than what was registered with Yukon. Please check the modules attached to your board and the program you are running, or disable this warning with `allow_discrepencies=true`.");
    }

    if(raise_undetected) {
      return set_error(YukonError::VERIFICATION, "Some or all modules registered with Yukon have not been detected. Please check that the modules are correctly attached to your board, or disable this warning with `allow_undetected=true`.");
    }

    if(raise_unregistered) {
      return set_error(YukonError::VERIFICATION, "Detected modules that have not been registered with Yukon, which could behave unexpectedly when connected to power. Please register these modules with Yukon using `.register_with_slot()`, disconnect them from your board, or disable this warning with `allow_unregistered=true`.");
    }

    logging::info("\n");
    return YukonError::NONE;
  }

  YukonError Yukon::check_peripherals(SlotList allow_shared_hardware) {
    // Record the slot that first claims each peripheral, so a second claim can name both. Clashes are
    // grouped by their pair of slots, so the error lists each pair once.
    struct Owner {
      PeripheralClaim claim;
      uint slot_id;
    };
    struct Clash {
      uint first_slot;
      uint second_slot;
      char hardware[96];
    };
    Owner owners[NUM_SLOTS * PeripheralClaims::MAX];
    uint num_owners = 0;
    Clash clashes[NUM_SLOTS * NUM_SLOTS];
    uint num_clashes = 0;

    for(const Slot* slot : SLOTS) {
      YukonModule* module = slot_assignments[slot->ID - 1];
      if(module == nullptr) {
        continue;
      }

      PeripheralClaims claims;
      module->peripherals(*slot, claims);
      for(uint c = 0; c < claims.count; c++) {
        const PeripheralClaim& claim = claims.claims[c];

        // Has another slot already claimed this peripheral? If not, record this slot as its owner
        uint other_slot_id = 0;
        for(uint o = 0; o < num_owners; o++) {
          if(owners[o].claim.number == claim.number && strcmp(owners[o].claim.name, claim.name) == 0) {
            other_slot_id = owners[o].slot_id;
            break;
          }
        }
        if(other_slot_id == 0) {
          owners[num_owners++] = { claim, slot->ID };
          continue;
        }

        // Is the clash allowed? If so, only warn about it
        if(allow_shared_hardware.contains(slot->ID) || allow_shared_hardware.contains(other_slot_id)) {
          logging::warn("[Yukon] Slot%u and Slot%u share %s %u, which is allowed\n", other_slot_id, slot->ID, claim.name, claim.number);
          continue;
        }

        // Add the hardware to the clash for this pair of slots, starting one if there is none yet
        Clash* clash = nullptr;
        for(uint k = 0; k < num_clashes; k++) {
          if(clashes[k].first_slot == other_slot_id && clashes[k].second_slot == slot->ID) {
            clash = &clashes[k];
            break;
          }
        }
        if(clash == nullptr) {
          clash = &clashes[num_clashes++];
          clash->first_slot = other_slot_id;
          clash->second_slot = slot->ID;
          clash->hardware[0] = '\0';
        }
        size_t used = strlen(clash->hardware);
        snprintf(clash->hardware + used, sizeof(clash->hardware) - used, "%s%s %u", used > 0 ? ", " : "", claim.name, claim.number);
      }
    }

    if(num_clashes > 0) {
      char details[ERROR_MESSAGE_LENGTH] = {};
      size_t used = 0;
      for(uint k = 0; k < num_clashes && used < sizeof(details); k++) {
        used += snprintf(details + used, sizeof(details) - used, "%sSlot%u and Slot%u both need %s", k > 0 ? "; " : "",
                         clashes[k].first_slot, clashes[k].second_slot, clashes[k].hardware);
      }
      return set_error(YukonError::VERIFICATION, "Some registered modules need the same hardware, so cannot be used in these slots together: %s. Please move one of each pair to another slot, or disable this check with `allow_shared_hardware=true`.", details);
    }
    return YukonError::NONE;
  }

  YukonError Yukon::verify_and_initialise(SlotList allow_unregistered, SlotList allow_undetected, SlotList allow_discrepencies, bool allow_no_modules, SlotList allow_shared_hardware) {
    if(is_main_output_enabled()) {
      panic("Cannot verify modules whilst the main output is active");
    }

    YukonError error = check_output_dissipated("module initialisation");
    if(error != YukonError::NONE) {
      return error;
    }

    logging::info("> Verifying modules\n");

    error = verify_modules(allow_unregistered, allow_undetected, allow_discrepencies, allow_no_modules);
    if(error != YukonError::NONE) {
      return error;
    }

    error = check_peripherals(allow_shared_hardware);
    if(error != YukonError::NONE) {
      return error;
    }

    logging::info("> Initialising modules\n");

    for(const Slot* slot : SLOTS) {
      YukonModule* module = slot_assignments[slot->ID - 1];
      if(module != nullptr) {
        logging::info("[Slot%u '%s'] Initialising ... ", slot->ID, module->name());
        module->initialise(*slot, *this);
        logging::info("done\n");
      }
    }

    logging::info("\n");
    return YukonError::NONE;
  }

  bool Yukon::is_pressed(uint switch_id) {
    if(switch_id > SWITCH_B) {
      panic("switch out of range. Expected SWITCH_A (0) or SWITCH_B (1)");
    }
    return !tca_gpio_get_input(switch_id == SWITCH_A ? yukon_pins::SW_A : yukon_pins::SW_B);
  }

  bool Yukon::is_boot_pressed() {
    return !tca_gpio_get_input(yukon_pins::USER_SW);
  }

  bool Yukon::is_led_on(uint switch_id) {
    if(switch_id > SWITCH_B) {
      panic("switch out of range. Expected SWITCH_A (0) or SWITCH_B (1)");
    }
    return tca_gpio_get_output(switch_id == SWITCH_A ? yukon_pins::LED_A : yukon_pins::LED_B);
  }

  void Yukon::set_led(uint switch_id, bool value) {
    if(switch_id > SWITCH_B) {
      panic("switch out of range. Expected SWITCH_A (0) or SWITCH_B (1)");
    }
    tca_gpio_set_output(switch_id == SWITCH_A ? yukon_pins::LED_A : yukon_pins::LED_B, value);
  }

  YukonError Yukon::enable_main_output() {
    if(is_main_output_enabled()) {
      return YukonError::NONE;
    }

    logging::info("> Checking input voltage ...\n");
    float voltage_in = read_input_voltage();
    if(voltage_in > ABSOLUTE_MAX_VOLTAGE_LIMIT) {
      return set_error(YukonError::OVER_VOLTAGE, "[Yukon] Input voltage of %sV exceeds the maximum of %sV! Aborting enable output",
                       FloatRepr(voltage_in).c_str(), FloatRepr(ABSOLUTE_MAX_VOLTAGE_LIMIT).c_str());
    }

    if(voltage_in > voltage_limit) {
      return set_error(YukonError::OVER_VOLTAGE, "[Yukon] Input voltage of %sV exceeds the user set limit of %sV! Aborting enable output",
                       FloatRepr(voltage_in).c_str(), FloatRepr(voltage_limit).c_str());
    }

    if(voltage_in < VOLTAGE_ZERO_LEVEL) {
      return set_error(YukonError::UNDER_VOLTAGE, "[Yukon] No input voltage detected! Make sure power is being provided to the XT-30 (yellow) connector");
    }

    if(voltage_in < VOLTAGE_LOWER_LIMIT) {
      return set_error(YukonError::UNDER_VOLTAGE, "[Yukon] Input voltage of %sV below minimum operating level of %sV! Aborting enable output",
                       FloatRepr(voltage_in).c_str(), FloatRepr(VOLTAGE_LOWER_LIMIT).c_str());
    }

    uint64_t start = time_us_64();

    float old_voltage = read_output_voltage();
    bool stable = false;
    uint64_t first_stable_time = 0;
    float new_voltage = 0.0f;

    logging::info("> Enabling output ...\n");
    tca_gpio_set_output(yukon_pins::MAIN_EN, true);
    absolute_time_t next_sample = get_absolute_time();
    while(true) {
      busy_wait_until(next_sample);
      next_sample = delayed_by_us(next_sample, OUTPUT_STABLISE_SAMPLE_US);
      new_voltage = read_output_voltage();
      if(new_voltage > voltage_limit) {  // User limit cannot be beyond the absolute max, so this check is fine
        disable_main_output();
        if(new_voltage > ABSOLUTE_MAX_VOLTAGE_LIMIT) {
          return set_error(YukonError::OVER_VOLTAGE, "[Yukon] Output voltage of %sV exceeded the maximum of %sV! Turning off output",
                           FloatRepr(new_voltage).c_str(), FloatRepr(ABSOLUTE_MAX_VOLTAGE_LIMIT).c_str());
        }
        return set_error(YukonError::OVER_VOLTAGE, "[Yukon] Output voltage of %sV exceeded the user set limit of %sV! Turning off output",
                         FloatRepr(new_voltage).c_str(), FloatRepr(voltage_limit).c_str());
      }

      uint64_t new_time = time_us_64();
      if(fabsf(new_voltage - old_voltage) < OUTPUT_STABLISE_V_DIFF) {
        if(!stable) {
          stable = true;
          first_stable_time = new_time;
        }
        else if(new_time - first_stable_time > OUTPUT_STABLISE_TIME_US) {
          break;
        }
      }
      else {
        stable = false;
      }

      if(new_time - start > OUTPUT_STABLISE_TIMEOUT_US) {
        disable_main_output();
        return set_error(YukonError::FAULT, "[Yukon] Output voltage did not stablise in an acceptable time. Turning off output");
      }

      old_voltage = new_voltage;
    }

    // Short Circuit
    if(new_voltage < VOLTAGE_SHORT_LEVEL) {
      disable_main_output();
      return set_error(YukonError::FAULT, "[Yukon] Possible short circuit! Output voltage was %sV whilst the input voltage was %sV. Turning off output",
                       FloatRepr(new_voltage).c_str(), FloatRepr(voltage_in).c_str());
    }

    // Under Voltage
    if(new_voltage < VOLTAGE_LOWER_LIMIT) {
      disable_main_output();
      return set_error(YukonError::UNDER_VOLTAGE, "[Yukon] Output voltage of %sV below minimum operating level. Turning off output",
                       FloatRepr(new_voltage).c_str());
    }

    clear_readings();

    logging::info("> Output enabled\n");
    return YukonError::NONE;
  }

  void Yukon::disable_main_output() {
    tca_gpio_set_output(yukon_pins::MAIN_EN, false);
    logging::info("> Output disabled\n");
  }

  bool Yukon::is_main_output_enabled() {
    return tca_gpio_get_output(yukon_pins::MAIN_EN);
  }

  void Yukon::deselect_address() {
    // Deselect the muxes and reset the address to zero
    tca_change_output_mask(ADC_IO_CHIP, ADC_IO_MASK, ADC_IO_EN_1 | ADC_IO_EN_2);
  }

  void Yukon::select_address(uint address) {
    if(address > 0b1111) {
      panic("address is greater than number of available addresses");
    }

    uint16_t state = 0x0000;

    if(address & 0b0001) {
      state |= ADC_IO_ADDR_1;
    }

    if(address & 0b0010) {
      state |= ADC_IO_ADDR_2;
    }

    if(address & 0b0100) {
      state |= ADC_IO_ADDR_3;
    }

    // Addresses 8 to 15 are on the second multiplexer, so disable the first, and the reverse
    if(address & 0b1000) {
      state |= ADC_IO_EN_1;
    }
    else {
      state |= ADC_IO_EN_2;
    }

    tca_change_output_mask(ADC_IO_CHIP, ADC_IO_MASK, state);
  }

  float Yukon::shared_adc_u16(uint samples) {
    adc_select_input(SHARED_ADC_INPUT);
    uint32_t total = 0;
    for(uint i = 0; i < samples; i++) {
      busy_wait_us_32(ADC_SAMPLE_INTERVAL_US);

      // Scale the 12-bit reading to 16 bits the same way MicroPython's ADC.read_u16() does, since the
      // calibration in conversion.hpp was measured through it
      uint32_t raw = adc_read();
      total += (raw << 4) | (raw >> 8);
    }
    return (float)total / samples;
  }

  float Yukon::shared_adc_voltage(uint samples) {
    return (shared_adc_u16(samples) * 3.3f) / 65535.0f;
  }

  float Yukon::read_input_voltage(uint samples) {
    select_address(VOLTAGE_IN_SENSE_ADDR);
    return conversion::u16_to_voltage_in(shared_adc_u16(samples));
  }

  float Yukon::read_output_voltage(uint samples) {
    select_address(VOLTAGE_OUT_SENSE_ADDR);
    return conversion::u16_to_voltage_out(shared_adc_u16(samples));
  }

  float Yukon::read_current(uint samples) {
    select_address(CURRENT_SENSE_ADDR);
    return conversion::u16_to_current(shared_adc_u16(samples));
  }

  float Yukon::read_temperature(uint samples) {
    select_address(TEMP_SENSE_ADDR);
    return conversion::analog_to_temp(shared_adc_voltage(samples));
  }

  float Yukon::read_slot_adc1(const Slot& slot, uint samples) {
    select_address(slot.ADC1_ADDR);
    return shared_adc_voltage(samples);
  }

  float Yukon::read_slot_adc2(const Slot& slot, uint samples) {
    select_address(slot.ADC2_THERM_ADDR);
    return shared_adc_voltage(samples);
  }

  void Yukon::assign_monitor_action(MonitorAction callback_function) {
    monitor_action_callback = callback_function;
  }

  YukonError Yukon::monitor(uint under_voltage_counter) {
    float voltage_in = read_input_voltage();

    // Over Voltage
    if(voltage_in > voltage_limit) {  // User limit cannot be beyond the absolute max, so this check is fine
      disable_main_output();
      if(voltage_in > ABSOLUTE_MAX_VOLTAGE_LIMIT) {
        return set_error(YukonError::OVER_VOLTAGE, "[Yukon] Input voltage of %sV exceeded the maximum of %sV! Turning off output",
                         FloatRepr(voltage_in).c_str(), FloatRepr(ABSOLUTE_MAX_VOLTAGE_LIMIT).c_str());
      }
      return set_error(YukonError::OVER_VOLTAGE, "[Yukon] Input voltage of %sV exceeded the user set limit of %sV! Turning off output",
                       FloatRepr(voltage_in).c_str(), FloatRepr(voltage_limit).c_str());
    }

    // Under Voltage
    if(voltage_in < VOLTAGE_LOWER_LIMIT) {
      undervoltage_count++;
      if(undervoltage_count > under_voltage_counter || voltage_in < VOLTAGE_SHORT_LEVEL) {
        disable_main_output();
        return set_error(YukonError::UNDER_VOLTAGE, "[Yukon] Input voltage of %sV below minimum operating level of %sV. Turning off output",
                         FloatRepr(voltage_in).c_str(), FloatRepr(VOLTAGE_LOWER_LIMIT).c_str());
      }
    }
    else {
      undervoltage_count = 0;
    }

    float voltage_out = read_output_voltage();

    // Only check the output voltage if the main output is enabled
    if(is_main_output_enabled()) {
      // Short Circuit
      if(voltage_out < VOLTAGE_SHORT_LEVEL && voltage_in >= VOLTAGE_LOWER_LIMIT) {
        disable_main_output();
        return set_error(YukonError::FAULT, "[Yukon] Possible short circuit! Output voltage was %sV whilst the input voltage was %sV. Turning off output",
                         FloatRepr(voltage_out).c_str(), FloatRepr(voltage_in).c_str());
      }
    }

    // Over Current
    float current = read_current();
    if(current > current_limit) {
      disable_main_output();
      return set_error(YukonError::OVER_CURRENT, "[Yukon] Current of %sA exceeded the user set limit of %sA! Turning off output",
                       FloatRepr(current).c_str(), FloatRepr(current_limit).c_str());
    }

    // Over Temperature
    float temperature = read_temperature();
    if(temperature > temperature_limit) {
      disable_main_output();
      return set_error(YukonError::OVER_TEMPERATURE, "[Yukon] Temperature of %sC exceeded the user set limit of %sC! Turning off output",
                       FloatRepr(temperature).c_str(), FloatRepr(temperature_limit).c_str());
    }

    // Run some user action based on the latest readings
    if(monitor_action_callback != nullptr) {
      monitor_action_callback(voltage_in, voltage_out, current, temperature);
    }

    for(YukonModule* module : slot_assignments) {
      if(module != nullptr) {
        YukonError error = module->monitor();
        if(error != YukonError::NONE) {
          disable_main_output();
          return set_error(error, "%s", module->last_error_message());
        }
      }
    }

    readings.voltage_in_max = std::max(voltage_in, readings.voltage_in_max);
    readings.voltage_in_min = std::min(voltage_in, readings.voltage_in_min);
    readings.voltage_in_avg += voltage_in;

    readings.voltage_out_max = std::max(voltage_out, readings.voltage_out_max);
    readings.voltage_out_min = std::min(voltage_out, readings.voltage_out_min);
    readings.voltage_out_avg += voltage_out;

    readings.current_max = std::max(current, readings.current_max);
    readings.current_min = std::min(current, readings.current_min);
    readings.current_avg += current;

    readings.temperature_max = std::max(temperature, readings.temperature_max);
    readings.temperature_min = std::min(temperature, readings.temperature_min);
    readings.temperature_avg += temperature;

    count_avg++;
    return YukonError::NONE;
  }

  YukonError Yukon::monitored_sleep(float seconds, bool include_modules) {
    if(seconds < 0.0f) {
      panic("sleep length must be non-negative");
    }

    // Convert and handle the sleep as milliseconds
    return monitored_sleep_ms((uint32_t)(1000.0f * seconds + 0.5f), include_modules);
  }

  YukonError Yukon::monitored_sleep_ms(uint32_t ms, bool include_modules) {
    // Calculate the time this sleep should end at, and monitor until then
    return monitor_until(make_timeout_time_ms(ms), include_modules);
  }

  YukonError Yukon::monitor_until(absolute_time_t end, bool include_modules) {
    // Clear any readings from previous monitoring attempts
    clear_readings();

    // Ensure that at least one monitor check is performed
    YukonError error = monitor();
    if(error != YukonError::NONE) {
      return error;
    }

    // Perform any subsequent monitors until the end time is reached
    while(absolute_time_diff_us(get_absolute_time(), end) > 0) {
      error = monitor();
      if(error != YukonError::NONE) {
        return error;
      }
    }

    // Process any readings that need it (e.g. averages)
    process_readings();

    if(logging::level >= logging::LOG_DEBUG) {
      print_readings(include_modules);
    }
    return YukonError::NONE;
  }

  YukonError Yukon::monitor_once(bool include_modules) {
    // Clear any readings from previous monitoring attempts
    clear_readings();

    // Perform a single monitoring check
    YukonError error = monitor(0);
    if(error != YukonError::NONE) {
      return error;
    }

    // Process any readings that need it (e.g. averages)
    process_readings();

    if(logging::level >= logging::LOG_DEBUG) {
      print_readings(include_modules);
    }
    return YukonError::NONE;
  }

  Yukon::Readings Yukon::get_readings() const {
    return readings;
  }

  void Yukon::print_readings(bool include_modules) const {
    printf("[Yukon] Vi_max = %s, Vi_min = %s, Vi_avg = %s, ", FloatRepr(readings.voltage_in_max).c_str(),
           FloatRepr(readings.voltage_in_min).c_str(), FloatRepr(readings.voltage_in_avg).c_str());
    printf("Vo_max = %s, Vo_min = %s, Vo_avg = %s, ", FloatRepr(readings.voltage_out_max).c_str(),
           FloatRepr(readings.voltage_out_min).c_str(), FloatRepr(readings.voltage_out_avg).c_str());
    printf("C_max = %s, C_min = %s, C_avg = %s, ", FloatRepr(readings.current_max).c_str(),
           FloatRepr(readings.current_min).c_str(), FloatRepr(readings.current_avg).c_str());
    printf("T_max = %s, T_min = %s, T_avg = %s, ", FloatRepr(readings.temperature_max).c_str(),
           FloatRepr(readings.temperature_min).c_str(), FloatRepr(readings.temperature_avg).c_str());

    if(include_modules) {
      for(const YukonModule* module : slot_assignments) {
        if(module != nullptr) {
          module->print_readings();
        }
      }
    }
    printf("\n");
  }

  void Yukon::process_readings() {
    if(count_avg > 0) {
      readings.voltage_in_avg /= count_avg;
      readings.voltage_out_avg /= count_avg;
      readings.current_avg /= count_avg;
      readings.temperature_avg /= count_avg;
      count_avg = 0;    // Clear the count to prevent process readings acting more than once
    }

    for(YukonModule* module : slot_assignments) {
      if(module != nullptr) {
        module->process_readings();
      }
    }
  }

  void Yukon::clear_counts_and_readings() {
    undervoltage_count = 0;

    readings.voltage_in_max = -INFINITY;
    readings.voltage_in_min = INFINITY;
    readings.voltage_in_avg = 0.0f;

    readings.voltage_out_max = -INFINITY;
    readings.voltage_out_min = INFINITY;
    readings.voltage_out_avg = 0.0f;

    readings.current_max = -INFINITY;
    readings.current_min = INFINITY;
    readings.current_avg = 0.0f;

    readings.temperature_max = -INFINITY;
    readings.temperature_min = INFINITY;
    readings.temperature_avg = 0.0f;

    count_avg = 0;
  }

  void Yukon::clear_readings() {
    clear_counts_and_readings();
    for(YukonModule* module : slot_assignments) {
      if(module != nullptr) {
        module->clear_readings();
      }
    }
  }

}
