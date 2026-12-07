#include <cmath>
#include <cstdio>
#include "pico/stdlib.h"
#include "pico/rand.h"
#include "pid.hpp"
#include "yukon.hpp"

/*
Drive a motor smoothly between random speeds, with the help of it's attached encoder and PID control.
This uses a Big Motor + Encoder Module connected to Slot1.

Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// Constants
const Slot& SLOT = SLOT1;
constexpr float GEAR_RATIO = 30;                        // The gear ratio of the motor
constexpr float ENCODER_CPR = 12;                       // The number of counts a single encoder shaft revolution will produce
constexpr float MOTOR_CPR = GEAR_RATIO * ENCODER_CPR;   // The number of counts a single motor shaft revolution will produce

constexpr Direction MOTOR_DIRECTION = NORMAL_DIR;       // The direction to spin the motor in. NORMAL_DIR (0), REVERSED_DIR (1)
constexpr Direction ENCODER_DIRECTION = NORMAL_DIR;     // The direction the encoder counts positive in. NORMAL_DIR (0), REVERSED_DIR (1)
constexpr float SPEED_SCALE = 3.4f;                     // The scaling to apply to the motor's speed to match its real-world speed

constexpr uint UPDATES = 100;                           // How many times to update the motor per second
constexpr float UPDATE_RATE = 1.0f / UPDATES;
constexpr uint TIME_FOR_EACH_MOVE = 1;                  // The time to travel between each random value, in seconds
constexpr uint UPDATES_PER_MOVE = TIME_FOR_EACH_MOVE * UPDATES;
constexpr uint PRINT_DIVIDER = 4;                       // How many of the updates should be printed (i.e. 2 would be every other update)

// Multipliers for the different printed values, so they appear nicely on the Thonny plotter
constexpr float ACC_PRINT_SCALE = 0.05f;                // Acceleration multiplier

constexpr float VELOCITY_EXTENT = 3.0f;                 // How far from zero to drive the motor at, in revolutions per second
constexpr uint INTERP_MODE = 2;                         // The interpolating mode between setpoints. STEP (0), LINEAR (1), COSINE (2)

// PID values
constexpr float VEL_KP = 30.0f;                         // Velocity proportional (P) gain
constexpr float VEL_KI = 0.0f;                          // Velocity integral (I) gain
constexpr float VEL_KD = 0.4f;                          // Velocity derivative (D) gain

// Variables
Yukon yukon;                                            // Create a new Yukon object
BigMotorModule module(BigMotorModule::DEFAULT_FREQUENCY, 0, 0, MOTOR_CPR);   // Create a BigMotorModule object
PID vel_pid(VEL_KP, VEL_KI, VEL_KD, UPDATE_RATE);       // Create a PID object for velocity control
uint update = 0;
uint print_count = 0;

// Function to give a random value between two extents
float random_between(float low, float high) {
  return low + (high - low) * ((float)get_rand_32() / (float)UINT32_MAX);
}

int main() {
  stdio_init_all();
  yukon.init();

  yukon.register_with_slot(module, SLOT);              // Register the BigMotorModule object with the slot
  YukonError error = yukon.verify_and_initialise();    // Verify that a BigMotorModule is attached to Yukon, and initialise it
  if(error == YukonError::NONE) {
    error = yukon.enable_main_output();                 // Turn on power to the module slots
  }

  if(error == YukonError::NONE) {
    module.motor().speed_scale(SPEED_SCALE);            // Set the motor's speed scale

    // Set the motor and encoder's direction
    module.motor().direction(MOTOR_DIRECTION);
    module.encoder().direction(ENCODER_DIRECTION);

    module.enable();                                    // Enable the motor driver on the BigMotorModule
    module.motor().enable();                            // Enable the motor to get started

    // Set the initial value and create a random end value between the extents
    float start_value = 0.0f;
    float end_value = random_between(-VELOCITY_EXTENT, VELOCITY_EXTENT);

    absolute_time_t current_time = get_absolute_time(); // Record the start time of the program loop

    // Loop until the BOOT/USER button is pressed
    while(!yukon.is_boot_pressed()) {

      encoder::Encoder::Capture capture = module.encoder().capture();   // Capture the state of the encoder

      // Calculate how far along this movement to be
      float percent_along = fminf((float)update / UPDATES_PER_MOVE, 1.0f);

      if(INTERP_MODE == 0) {
        // Move the motor instantly to the end value
        vel_pid.setpoint = end_value;
      }
      else if(INTERP_MODE == 2) {
        // Move the motor between values using cosine
        vel_pid.setpoint = (((-cosf(percent_along * (float)M_PI) + 1.0f) / 2.0f) * (end_value - start_value)) + start_value;
      }
      else {
        // Move the motor linearly between values
        vel_pid.setpoint = (percent_along * (end_value - start_value)) + start_value;
      }

      // Calculate the acceleration to apply to the motor to move it closer to the velocity setpoint
      float accel = vel_pid.calculate(capture.revolutions_per_second());

      // Accelerate or decelerate the motor
      module.motor().speed(module.motor().speed() + (accel * UPDATE_RATE));

      // Print out the current motor values and their setpoints, but only on every multiple
      if(print_count == 0) {
        printf("Vel = %s, ", FloatRepr(capture.revolutions_per_second()).c_str());
        printf("Vel SP = %s, ", FloatRepr(vel_pid.setpoint).c_str());
        printf("Accel = %s, ", FloatRepr(accel * ACC_PRINT_SCALE).c_str());
        printf("Speed = %s\n", FloatRepr(module.motor().speed()).c_str());
      }

      // Increment the print count, and wrap it
      print_count = (print_count + 1) % PRINT_DIVIDER;

      update++;     // Move along in time

      // Have we reached the end of this movement?
      if(update >= UPDATES_PER_MOVE) {
        update = 0; // Reset the counter

        // Set the start as the last end and create a new random end value
        start_value = end_value;
        end_value = random_between(-VELOCITY_EXTENT, VELOCITY_EXTENT);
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

    module.motor().disable();                           // Disable the motor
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
