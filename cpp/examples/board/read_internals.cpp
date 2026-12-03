#include <cstdio>
#include "pico/stdlib.h"
#include "yukon.hpp"

/*
Read the internal sensors of Yukon.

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

    // Read Yukon's voltage sensors
    float voltage_in = yukon.read_input_voltage();
    float voltage_out = yukon.read_output_voltage();

    // Read Yukon's current sensor, but only if the input voltage
    // is high enough to turn it on, otherwise set the value to zero
    float current = voltage_in > 2.5f ? yukon.read_current() : 0.0f;

    // Read Yukon's temperature sensor
    float temperature = yukon.read_temperature();

    // Print out the readings in a nice format
    printf("Vin = %s V, ", FloatRepr(voltage_in).c_str());
    printf("Vout = %s V, ", FloatRepr(voltage_out).c_str());
    printf("Cur = %s A, ", FloatRepr(current).c_str());
    printf("Temp = %s C\n", FloatRepr(temperature).c_str());

    sleep_ms(SLEEP_MS);             // Sleep for a number of milliseconds
  }

  // Put the board back into a safe state
  yukon.reset();

  // Keep running rather than return from main(), which halts the chip and its USB connection
  while(true) {
    sleep_ms(100);
  }
}
