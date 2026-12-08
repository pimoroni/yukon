#include <cstdio>
#include "pico/stdlib.h"
#include "yukon.hpp"

/*
Use Yukon's monitoring function to read the internal sensors.
Power needs to be provided to the XT30 connector, otherwise
the monitoring will return an UnderVoltageError.

Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// Constants
constexpr float SLEEP = 0.5f;   // The time to sleep between each reading

// Variables
Yukon yukon;                    // A new Yukon object

int main() {
  stdio_init_all();
  yukon.init();

  // Loop until the BOOT/USER button is pressed
  while(!yukon.is_boot_pressed()) {

    // Monitor sensors for a number of seconds, recording the min, max, and average for each
    YukonError error = yukon.monitored_sleep(SLEEP);
    if(error != YukonError::NONE) {
      printf("%s: %s\n", error_name(error), yukon.last_error_message());
      break;
    }

    // Print out the readings taken during monitoring
    yukon.print_readings();
  }

  // Put the board back into a safe state, regardless of how the program may have ended
  yukon.reset();

  // Keep running rather than return from main(), which halts the chip and its USB connection
  while(true) {
    sleep_ms(100);
  }
}
