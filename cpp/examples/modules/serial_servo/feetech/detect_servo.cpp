#include <cstdio>
#include "pico/stdlib.h"
#include "yukon.hpp"
#include "devices/feetech_servo.hpp"

/*
Detect any Feetech STS servos that are attached to a Serial Bus Servo module connected to Slot1.
*/

using namespace pimoroni;

// Constants
const Slot& SLOT = SLOT1;
constexpr float VOLTAGE_LIMIT = 8.4f;       // The voltage to not exceed, to protect the servos (a 7.4V STS3215's maximum)
constexpr float RESPONSE_TIMEOUT = 0.01f;   // How long to wait for a serial servo to respond
constexpr float POWER_ON_DELAY = 1.0f;      // The time to sleep after turning on the power, for serial servos to power on

// Variables
Yukon yukon(VOLTAGE_LIMIT);                 // Create a new Yukon object, with a lower voltage limit set
SerialServoModule module(STSServo::BAUD_RATE);   // Create a SerialServoModule object, at the baud rate of Feetech servos
uint servos_found = 0;                      // The number of servos found after the scan has completed

// Function to print the header row of the servo scan
void print_header_row() {
  printf("   ");
  for(uint i = 0; i < 0x10; i++) {
    printf("  %x", i);
  }
}

int main() {
  stdio_init_all();
  yukon.init();

  yukon.register_with_slot(module, SLOT);              // Register the SerialServoModule object with the slot
  YukonError error = yukon.verify_and_initialise();    // Verify that a SerialServoModule is attached to Yukon, and initialise it
  if(error == YukonError::NONE) {
    error = yukon.enable_main_output();                 // Turn on power to the module slots
  }
  if(error == YukonError::NONE) {
    error = yukon.monitored_sleep(POWER_ON_DELAY);      // Wait for serial servos to power up
  }

  if(error == YukonError::NONE) {
    printf("> Scanning for servos ...\n");
    print_header_row();

    // Go through each servo ID
    for(uint servo_id = 0; servo_id < STSServo::BROADCAST_ID; servo_id++) {
      // Print out the row heading, if this servo is the first of the block of 16
      if(servo_id % 0x10 == 0) {
        printf("\n%02x:", servo_id);
      }

      // Is there a servo with the current ID?
      if(STSServo::detect(servo_id, module.uart(), module.duplexer(), RESPONSE_TIMEOUT)) {
        printf(" %02x", servo_id);                      // Print out its ID
        servos_found++;                                 // Increment the number of servos found
      }
      else {
        printf(" --");                                  // Print a blank entry
      }
    }
    printf("\n");   // New Line

    printf("> Scan complete. Found %u servos\n", servos_found);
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
