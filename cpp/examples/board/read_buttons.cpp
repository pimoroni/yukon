#include <cstdio>
#include "pico/stdlib.h"
#include "yukon.hpp"

/*
Read Yukon's onboard Buttons.

Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// Constants
constexpr uint32_t SLEEP_MS = 500;  // The time to sleep between each reading

// Variables
Yukon yukon;                        // A new Yukon object

int main() {
  stdio_init_all();
  yukon.init();

  // Loop until the BOOT/USER button is pressed
  while(!yukon.is_boot_pressed()) {

    // Read both buttons
    bool state_a = yukon.is_pressed(Yukon::SWITCH_A);
    bool state_b = yukon.is_pressed(Yukon::SWITCH_B);

    // Print out the button states in a nice format
    printf("A = %d, ", state_a);
    printf("B = %d\n", state_b);

    sleep_ms(SLEEP_MS);             // Sleep for a number of milliseconds
  }

  // Put the board back into a safe state, regardless of how the program may have ended
  yukon.reset();

  // Keep running rather than return from main(), which halts the chip and its USB connection
  while(true) {
    sleep_ms(100);
  }
}
