#include <cstdio>
#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#include "yukon.hpp"

/*
A boilerplate example showing how to detect if the RM2 Wireless Module
is attached to Yukon prior to performing any wireless operations.
*/

using namespace pimoroni;

// Constants
const Slot& SLOT = SLOT5;

// Variables
Yukon yukon;                    // Create a new Yukon object
RM2WirelessModule module;       // Create a RM2WirelessModule object

int main() {
  stdio_init_all();
  yukon.init();

  yukon.register_with_slot(module, SLOT);              // Register the RM2WirelessModule object with the slot
  YukonError error = yukon.verify_and_initialise();    // Verify that a RM2WirelessModule is attached to Yukon, and initialise it

  if(error == YukonError::NONE) {
    // Do wireless things here
  }

  if(error != YukonError::NONE) {
    printf("%s: %s\n", error_name(error), yukon.last_error_message());
  }

  // Put the board back into a safe state, regardless of how the program may have ended
  yukon.reset();

  // Disconnect from wireless here

  // Keep running rather than return from main(), which halts the chip and its USB connection
  while(true) {
    sleep_ms(100);
  }
}
