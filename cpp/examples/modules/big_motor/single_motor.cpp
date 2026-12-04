#include <cmath>
#include <cstdio>
#include "pico/stdlib.h"
#include "yukon.hpp"

/*
Drive a single motor from a Big Motor + Encoder Module connected to Slot1.
A wave pattern will be played on the attached motor, and its speed printed out.

Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// Constants
const Slot& SLOT = SLOT1;
constexpr float GEAR_RATIO = 30;                        // The gear ratio of the motor
constexpr float ENCODER_CPR = 12;                       // The number of counts a single encoder shaft revolution will produce
constexpr float MOTOR_CPR = GEAR_RATIO * ENCODER_CPR;   // The number of counts a single motor shaft revolution will produce
constexpr uint ENCODER_PIO = 0;                         // The PIO system to use (0 or 1) for the motor's encoder
constexpr uint ENCODER_SM = 0;                          // The State Machines (SM) to use for the motor's encoder
constexpr float SPEED = 0.005f;                         // How much to advance the motor phase offset by each update
constexpr uint UPDATES = 50;                            // How many times to update the motors per second
constexpr float SPEED_EXTENT = 1.0f;                    // How far from zero to drive the motors

// Variables
Yukon yukon;                                            // Create a new Yukon object
BigMotorModule module(BigMotorModule::DEFAULT_FREQUENCY,     // Create a BigMotorModule object, with details of the encoder
                      ENCODER_PIO, ENCODER_SM, MOTOR_CPR);
float phase_offset = 0.0f;                              // The offset used to animate the motor

int main() {
  stdio_init_all();
  yukon.init();

  yukon.register_with_slot(module, SLOT);              // Register the BigMotorModule object with the slot
  YukonError error = yukon.verify_and_initialise();    // Verify that a BigMotorModule is attached to Yukon, and initialise it
  if(error == YukonError::NONE) {
    error = yukon.enable_main_output();                 // Turn on power to the module slots
  }

  if(error == YukonError::NONE) {
    module.enable();                                    // Enable the motor driver on the BigMotorModule

    absolute_time_t current_time = get_absolute_time(); // Record the start time of the program loop

    // Loop until the BOOT/USER button is pressed
    while(!yukon.is_boot_pressed()) {
      encoder::Encoder::Capture capture = module.encoder().capture();   // Capture the state of the encoder
      printf("RPS = %s\n", FloatRepr(capture.revolutions_per_second()).c_str());  // Print out the measured speed of the motor

      // Give the motor a new speed
      float phase = phase_offset * (float)M_PI * 2.0f;
      float speed = sinf(phase) * SPEED_EXTENT;
      module.motor().speed(speed);

      // Advance the phase offset, wrapping if it exceeds 1.0
      phase_offset += SPEED;
      if(phase_offset >= 1.0f) {
        phase_offset -= 1.0f;
      }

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
