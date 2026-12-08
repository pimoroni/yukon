#include <cstdio>
#include "pico/stdlib.h"
#include "yukon.hpp"

// Include any other headers here
// e.g. #include <cmath>

/*
This is a boilerplate example for Yukon. Use it as a base for your own programs.

Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// Constants
constexpr float SLEEP_TIME = 0.1f;

// Choose the slots needed for your modules
// e.g. const Slot& SLOT = SLOT1;

// Place other constants here
// e.g. constexpr float VOLTAGE_LIMIT = 12.0f;

// Variables
Yukon yukon;        // Create a new Yukon object. These optional parameters are supported, in order:
                    // voltage_limit, current_limit, temperature_limit, and logging_level

// Create your module objects here
// e.g. DualMotorModule module;

// Place other variables here
// e.g. bool button_state = false;


// Put any functions needed for your program here
// e.g. void my_function() {
//      }


int main() {
  stdio_init_all();
  yukon.init();

  // Register your module with their respective slots
  // e.g. yukon.register_with_slot(module, SLOT);

  // Verify that the correct modules are attached to Yukon, and initialise them
  // This is not necessary if your program uses Yukon's IO directly, or via proto modules
  YukonError error = YukonError::NONE;
  // error = yukon.verify_and_initialise();

  if(error == YukonError::NONE) {
    error = yukon.enable_main_output();               // Turn on power to the module slots
  }

  if(error == YukonError::NONE) {
    // Enable any modules or objects
    // e.g. module.enable();

    absolute_time_t current_time = get_absolute_time(); // Record the start time of the program loop. Only needed if using monitor_until()

    // Loop until the BOOT/USER button is pressed
    while(!yukon.is_boot_pressed()) {

      ///////////////////////
      // Put your program here
      ///////////////////////

      // Choose one of three options for monitoring Yukon's sensors

      // 1) Perform a single check of Yukon's internal voltage, current, and temperature sensors
      // error = yukon.monitor_once();

      // 2) Monitor sensors for a number of seconds, recording the min, max, and average for each
      // error = yukon.monitored_sleep(SLEEP_TIME);

      // 3) Advance the current time by a number of seconds
      current_time = delayed_by_ms(current_time, (uint32_t)(SLEEP_TIME * 1000.0f));

      // Monitor sensors until the current time is reached, recording the min, max, and average for each
      // This approach accounts for the updates taking a non-zero amount of time to complete
      error = yukon.monitor_until(current_time);
      if(error != YukonError::NONE) {
        break;
      }

      // Print out any readings from the monitoring period that may be useful
      printf("Vi_avg = %s\n", FloatRepr(yukon.get_readings().voltage_in_avg).c_str());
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
