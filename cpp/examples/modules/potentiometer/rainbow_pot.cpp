#include <cstdio>
#include "pico/stdlib.h"
#include "yukon.hpp"

/*
Show a colour that matches the angle of a Potentiometer + RGB Module connected to Slot1,
from red at one end of its travel to blue at the other.

Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// Constants
const Slot& SLOT = SLOT1;
constexpr float HUE_SCALE = 0.667f;     // The hue that the maximum potentiometer angle will produce
constexpr float BRIGHTNESS = 0.5f;      // The brightness of the LED, from 0.0 to 1.0
constexpr uint SAMPLES = 10;            // How many readings of the potentiometer to average
constexpr uint32_t SLEEP_MS = 50;       // The time to sleep between each update

// Variables
Yukon yukon;                            // Create a new Yukon object
PotModule module;                       // Create a PotModule object

int main() {
  stdio_init_all();
  yukon.init();

  yukon.register_with_slot(module, SLOT);                 // Register the PotModule object with the slot
  YukonError error = yukon.verify_and_initialise();       // Verify that a PotModule is attached to Yukon, and initialise it
  if(error != YukonError::NONE) {
    printf("%s: %s\n", error_name(error), yukon.last_error_message());
  }
  else {
    // Loop until the BOOT/USER button is pressed
    while(!yukon.is_boot_pressed()) {
      float position = module.read(SAMPLES);              // Read the position of the potentiometer
      float hue = position * HUE_SCALE;                   // Scale the position to a hue, so the two ends differ
      module.set_hsv(hue, 1.0f, BRIGHTNESS);              // Set the LED to a colour matching the position

      printf("Position = %s\n", FloatRepr(position).c_str());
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
