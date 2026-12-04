#include <cmath>
#include <cstdio>
#include "pico/stdlib.h"
#include "yukon.hpp"

/*
Drive up to 2 motors from a Dual Motor Module connected to Slot1.
A wave pattern will be played on the attached motors.

Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// Constants
const Slot& SLOT = SLOT1;
constexpr float SPEED = 0.005f;         // How much to advance the motor phase offset by each update
constexpr uint UPDATES = 50;            // How many times to update the motors per second
constexpr float SPEED_EXTENT = 1.0f;    // How far from zero to drive the motors
constexpr float CURRENT_LIMIT = 0.5f;   // The maximum current (in amps) the motors will be driven with

// Variables
Yukon yukon;                            // Create a new Yukon object
DualMotorModule module;                 // Create a DualMotorModule object
float phase_offset = 0.0f;              // The offset used to animate the motors

// Calculate a speed for a motor, from its index and the current phase offset
float speed_from_index(uint index, float offset = 0.0f) {
  float phase = (((float)index / DualMotorModule::NUM_MOTORS) + offset) * (float)M_PI * 2.0f;
  return sinf(phase) * SPEED_EXTENT;
}

int main() {
  stdio_init_all();
  yukon.init();

  yukon.register_with_slot(module, SLOT);              // Register the DualMotorModule object with the slot
  YukonError error = yukon.verify_and_initialise();    // Verify that a DualMotorModule is attached to Yukon, and initialise it
  if(error == YukonError::NONE) {
    error = yukon.enable_main_output();                 // Turn on power to the module slots
  }

  if(error == YukonError::NONE) {
    module.set_current_limit(CURRENT_LIMIT);            // Change the current limit (in amps) of the motor driver
    module.enable();                                    // Enable the motor driver on the DualMotorModule

    absolute_time_t current_time = get_absolute_time(); // Record the start time of the program loop

    // Loop until the BOOT/USER button is pressed
    while(!yukon.is_boot_pressed()) {

      // Give all the motors new speeds
      for(uint i = 0; i < DualMotorModule::NUM_MOTORS; i++) {
        module.motors(i).speed(speed_from_index(i, phase_offset));
      }

      // Advance the phase offset, wrapping if it exceeds 1.0
      phase_offset += SPEED;
      if(phase_offset >= 1.0f) {
        phase_offset -= 1.0f;
      }

      printf("Phase = %s\n", FloatRepr(phase_offset).c_str());

      // Advance the current time by a number of milliseconds
      current_time = delayed_by_ms(current_time, 1000 / UPDATES);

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
