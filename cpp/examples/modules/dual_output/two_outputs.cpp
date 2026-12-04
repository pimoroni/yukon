#include <cstdio>
#include "pico/stdlib.h"
#include "yukon.hpp"

/*
Control up to 2 powered outputs from a Dual Output Module connected to Slot1.

Press "A" to toggle the state of Output 1.
Press "B" to toggle the state of Output 2.
Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// Constants
const Slot& SLOT = SLOT1;
const char* const OUTPUT_NAMES[] = { "Small Fan", "Big Fan" };  // The names to give the two outputs when printing
constexpr float VOLTAGE_LIMIT = 12.1f;                          // The voltage to not exceed, to protect the outputs

// Variables
Yukon yukon(VOLTAGE_LIMIT);                 // Create a new Yukon object, with a lower voltage limit set
DualOutputModule module;                    // Create a DualOutputModule object
bool last_button_states[] = { false, false };   // The last states of the buttons

int main() {
  stdio_init_all();
  yukon.init();

  yukon.register_with_slot(module, SLOT);              // Register the DualOutputModule object with the slot
  YukonError error = yukon.verify_and_initialise();    // Verify that a DualOutputModule is attached to Yukon, and initialise it
  if(error == YukonError::NONE) {
    error = yukon.enable_main_output();                 // Turn on power to the module slots
  }

  if(error == YukonError::NONE) {
    module.enable();                                    // Enable the output switches

    printf("\n");
    printf("Controls:\n");
    printf("- Press 'A' to toggle the state of the '%s' output\n", OUTPUT_NAMES[0]);
    printf("- Press 'B' to toggle the state of the '%s' output\n", OUTPUT_NAMES[1]);
    printf("\n");

    // Loop until the BOOT/USER button is pressed
    while(!yukon.is_boot_pressed()) {
      for(uint i = 0; i < DualOutputModule::NUM_OUTPUTS; i++) {
        bool state = yukon.is_pressed(i);               // Read the state of each onboard button

        // Has the button been newly pressed?
        if(state && state != last_button_states[i]) {
          bool next_out_state = !gpio_get_out_level(module.outputs[i]);   // Read the current output state, and invert it
          gpio_put(module.outputs[i], next_out_state);                    // Set the output to the inverted state
          yukon.set_led(i, next_out_state);                               // Set the button LED to match

          // Print out the new state of the output with its name
          printf("%s = %s\n", OUTPUT_NAMES[i], next_out_state ? "On" : "Off");
        }
        last_button_states[i] = state;                  // Record the button state
      }

      // Perform a single check of Yukon's internal voltage, current, and temperature sensors
      error = yukon.monitor_once();
      if(error != YukonError::NONE) {
        break;
      }
    }
  }

  if(error != YukonError::NONE) {
    printf("%s: %s\n", error_name(error), yukon.last_error_message());
  }

  // Put the board back into a safe state, regardless of how the program may have ended
  yukon.reset();

  // Keep running rather than return from main(), which halts the chip and its USB connection
  while(true) {
    sleep_ms(100);
  }
}
