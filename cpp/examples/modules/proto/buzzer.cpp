#include "pico/stdlib.h"
#include "yukon.hpp"

/*
Drive a buzzer soldered between Fast3 and Ground on a proto module connected to Slot1.

Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// Constants
const Slot& BUZZER_SLOT = SLOT1;
constexpr float PERIOD = 0.5f;                // The time between each buzz of the buzzer, in seconds
constexpr float DUTY = 0.5f;                  // The percentage of the time that the buzz will be on for

// Variables
Yukon yukon;                                  // Create a new Yukon object
const uint buzzer = BUZZER_SLOT.FAST3;        // The pin the buzzer is attached to

int main() {
  stdio_init_all();
  yukon.init();

  gpio_init(buzzer);                          // Set up the buzzer pin as an output
  gpio_set_dir(buzzer, GPIO_OUT);

  // Loop until the BOOT/USER button is pressed
  while(!yukon.is_boot_pressed()) {

    // Toggle the buzzer on and off repeatedly
    gpio_put(buzzer, true);
    sleep_ms((uint32_t)(PERIOD * DUTY * 1000.0f));
    gpio_put(buzzer, false);
    sleep_ms((uint32_t)(PERIOD * (1.0f - DUTY) * 1000.0f));
  }

  // Put the board back into a safe state, regardless of how the program may have ended
  yukon.reset();

  // Keep running rather than return from main(), which halts the chip and its USB connection
  while(true) {
    sleep_ms(100);
  }
}
