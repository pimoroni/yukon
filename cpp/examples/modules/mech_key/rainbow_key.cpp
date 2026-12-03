#include <cmath>
#include <cstdio>
#include "pico/stdlib.h"
#include "yukon.hpp"

/*
Show a cycling rainbow on the LED of a Mechanical Key + RGB Module connected to Slot1.
The LED turns white while the key is held.

Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// Constants
const Slot& SLOT = SLOT1;
constexpr float SPEED = 0.005f;         // How much to advance the hue by each update
constexpr float BRIGHTNESS = 0.5f;      // The brightness of the LED, from 0.0 to 1.0
constexpr uint32_t SLEEP_MS = 20;       // The time to sleep between each update

// Variables
Yukon yukon;                            // Create a new Yukon object
MechKeyModule module;                   // Create a MechKeyModule object
float hue = 0.0f;                       // The hue to show on the LED
bool last_state = false;                // The last state of the key

int main() {
  stdio_init_all();
  yukon.init();

  yukon.register_with_slot(module, SLOT);                 // Register the MechKeyModule object with the slot
  YukonError error = yukon.verify_and_initialise();       // Verify that a MechKeyModule is attached to Yukon, and initialise it
  if(error != YukonError::NONE) {
    printf("%s: %s\n", error_name(error), yukon.last_error_message());
  }
  else {
    // Loop until the BOOT/USER button is pressed
    while(!yukon.is_boot_pressed()) {
      bool state = module.is_pressed();                   // Read the state of the key

      // Has the key been newly pressed or released?
      if(state != last_state) {
        printf(state ? "Pressed\n" : "Released\n");
        last_state = state;
      }

      if(state) {
        module.set_hsv(0.0f, 0.0f, BRIGHTNESS);           // Show white while the key is held
      }
      else {
        module.set_hsv(hue, 1.0f, BRIGHTNESS);            // Otherwise show the current hue
        hue = fmodf(hue + SPEED, 1.0f);                   // Advance the hue, wrapping back to red
      }

      sleep_ms(SLEEP_MS);                                 // Sleep for a number of milliseconds
    }
  }

  // Put the board back into a safe state, regardless of how the program may have ended
  yukon.reset();

  // Keep running rather than return from main(), which halts the chip and its USB connection
  while(true) {
    sleep_ms(100);
  }
}
