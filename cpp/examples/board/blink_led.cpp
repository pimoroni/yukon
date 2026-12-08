#include "pico/stdlib.h"
#include "yukon.hpp"

/*
Blink one of Yukon's onboard LEDs.

Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// Constants
constexpr uint LED = Yukon::SWITCH_A;   // Accepted values are Yukon::SWITCH_A or Yukon::SWITCH_B
constexpr uint32_t SLEEP_MS = 500;      // The time to sleep between each toggle

// Variables
Yukon yukon;                            // A new Yukon object
bool led_state = false;                 // The state of the LED

int main() {
  stdio_init_all();
  yukon.init();

  // Loop until the BOOT/USER button is pressed
  while(!yukon.is_boot_pressed()) {

    led_state = !led_state;             // Toggle the LED state
    yukon.set_led(LED, led_state);      // Set the LED to the new state

    sleep_ms(SLEEP_MS);                 // Sleep for a number of milliseconds
  }

  // Put the board back into a safe state, regardless of how the program may have ended
  yukon.reset();

  // Keep running rather than return from main(), which halts the chip and its USB connection
  while(true) {
    sleep_ms(100);
  }
}
