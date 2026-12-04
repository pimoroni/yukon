#include <cstdio>
#include "pico/stdlib.h"
#include "yukon.hpp"

/*
Drive a Neopixel or Dotstar LED strip with a LED Strip Module connected to Slot1.
A cycling rainbow pattern will be played on the attached strip(s).

Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// Constants
const Slot& SLOT = SLOT1;
constexpr uint STRIP_TYPE = LEDStripModule::NEOPIXEL;   // Change to LEDStripModule::DOTSTAR for APA102 style strips
constexpr uint STRIP_PIO = 0;                           // The PIO system to use (0 or 1) to drive the strip(s)
constexpr uint STRIP_SM = 0;                            // The State Machines (SM) to use to drive the strip(s)
constexpr uint LEDS_PER_STRIP = 60;                     // How many LEDs are on the strip
constexpr float BRIGHTNESS = 1.0f;                      // The max brightness of the LEDs (only supported by APA102s)
constexpr uint32_t SLEEP_MS = 20;                       // The time to sleep between each update
constexpr float SPEED = 0.01f;                          // How much to advance the rainbow hue offset by each update
constexpr float RAINBOW_SAT = 1.0f;                     // The saturation of the rainbow
constexpr float RAINBOW_VAL = 1.0f;                     // The value (brightness) of the rainbow

// Variables
Yukon yukon;                                            // Create a new Yukon object
LEDStripModule module(STRIP_TYPE, STRIP_PIO, STRIP_SM,  // Create a LEDStripModule object, with the details of the attached strip(s)
                      LEDS_PER_STRIP, BRIGHTNESS);
float hue_offset = 0.0f;                                // The offset used to animate the rainbow

// Update a strip with a rainbow, offset by the given hue. Works with either strip driver.
template<typename Strip>
void update_rainbow(Strip& strip, float offset) {
  for(uint led = 0; led < strip.num_leds; led++) {
    float hue = ((float)led / strip.num_leds) + offset;
    strip.set_hsv(led, hue, RAINBOW_SAT, RAINBOW_VAL);
  }
  strip.update();
}

int main() {
  stdio_init_all();
  yukon.init();

  yukon.register_with_slot(module, SLOT);              // Register the LEDStripModule object with the slot
  YukonError error = yukon.verify_and_initialise();    // Verify that a LEDStripModule is attached to Yukon, and initialise it
  if(error == YukonError::NONE) {
    error = yukon.enable_main_output();                 // Turn on power to the module slots
  }

  if(error == YukonError::NONE) {
    module.enable();                                    // Enable the LEDStripModule's onboard regulator

    absolute_time_t current_time = get_absolute_time(); // Record the start time of the program loop

    // Loop until the BOOT/USER button is pressed
    while(!yukon.is_boot_pressed()) {
      if(STRIP_TYPE == LEDStripModule::DUAL_NEOPIXEL) {
        update_rainbow(module.strip1(), hue_offset);
        update_rainbow(module.strip2(), hue_offset);
      }
      else if(STRIP_TYPE == LEDStripModule::DOTSTAR) {
        update_rainbow(module.dotstar_strip(), hue_offset);
      }
      else {
        update_rainbow(module.strip(), hue_offset);
      }

      // Advance the hue offset, wrapping if it exceeds 1.0
      hue_offset += SPEED;
      if(hue_offset >= 1.0f) {
        hue_offset -= 1.0f;
      }

      // Advance the current time by a number of milliseconds
      current_time = delayed_by_ms(current_time, SLEEP_MS);

      // Monitor sensors until the current time is reached, recording the min, max, and average for each
      // This approach accounts for the updates taking a non-zero amount of time to complete
      error = yukon.monitor_until(current_time);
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
