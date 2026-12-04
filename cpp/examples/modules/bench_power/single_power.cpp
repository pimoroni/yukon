#include <cmath>
#include <cstdio>
#include "pico/stdlib.h"
#include "yukon.hpp"

/*
Control the variable output of a Bench Power Module connected to Slot1,
and print out the voltage that is measured.

Press "A" to increase the output voltage.
Press "B" to decrease the output voltage.
Press "Boot/User" to exit the program.

Note: Due to variations in component values on the Bench Power module and Yukon
board itself, the measured voltage may over or under report what is actually output.
It is always best to verify the output voltage with a multimeter.
*/

using namespace pimoroni;

// Constants
const Slot& SLOT = SLOT1;
constexpr float INITIAL_VOLTAGE = 5.0f;     // The voltage to start the BenchPowerModule with
constexpr float VOLTAGE_STEP = 0.1f;        // How much to increase/decrease the voltage by each update loop
constexpr float DELAY = 0.5f;               // The time to monitor before reading back what was measured

// Variables
Yukon yukon;                                // Create a new Yukon object
BenchPowerModule module;                    // Create a BenchPowerModule object
float voltage = INITIAL_VOLTAGE;            // The voltage to have the BenchPowerModule output

// Monitor for a duration, then print out the target and measured voltages
YukonError monitor_and_print(float duration) {
  YukonError error = yukon.monitored_sleep(duration);
  if(error == YukonError::NONE) {
    float measured_avg = module.get_readings().voltage_out.avg;
    printf("Target = %s V, Measured = %s V\n", FloatRepr(roundf(voltage * 1000.0f) / 1000.0f).c_str(),
           FloatRepr(roundf(measured_avg * 1000.0f) / 1000.0f).c_str());
  }
  return error;
}

int main() {
  stdio_init_all();
  yukon.init();

  yukon.register_with_slot(module, SLOT);              // Register the BenchPowerModule object with the slot
  YukonError error = yukon.verify_and_initialise();    // Verify that a BenchPowerModule is attached to Yukon, and initialise it
  if(error == YukonError::NONE) {
    error = yukon.enable_main_output();                 // Turn on power to the module slots
  }

  if(error == YukonError::NONE) {
    module.set_voltage(voltage);                        // Set the initial voltage to output
    module.enable();                                    // Enable the BenchPowerModule's onboard regulator

    printf("\n");
    printf("Controls:\n");
    printf("- Press 'A' to increase the output voltage by %sV\n", FloatRepr(VOLTAGE_STEP).c_str());
    printf("- Press 'B' to decrease the output voltage by %sV\n", FloatRepr(VOLTAGE_STEP).c_str());
    printf("\n");

    error = monitor_and_print(DELAY);                   // Monitor for the set duration, then print out the measured voltage
  }

  if(error == YukonError::NONE) {
    // Loop until the BOOT/USER button is pressed
    while(!yukon.is_boot_pressed()) {
      bool state_a = yukon.is_pressed(Yukon::SWITCH_A);
      bool state_b = yukon.is_pressed(Yukon::SWITCH_B);
      yukon.set_led(Yukon::SWITCH_A, state_a);
      yukon.set_led(Yukon::SWITCH_B, state_b);

      if(state_a != state_b) {
        if(state_a) {
          voltage += VOLTAGE_STEP;                      // Increase the voltage
          module.set_voltage(voltage);                  // Set the new voltage to output
        }

        if(state_b) {
          voltage -= VOLTAGE_STEP;                      // Decrease the voltage
          module.set_voltage(voltage);                  // Set the new voltage to output
        }
      }

      error = monitor_and_print(DELAY);                 // Monitor for the set duration, then print out the measured voltage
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
