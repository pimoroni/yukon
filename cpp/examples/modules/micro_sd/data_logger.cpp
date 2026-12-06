#include <cstdio>
#include <cstring>
#include "pico/stdlib.h"
#include "yukon.hpp"

/*
Log Yukon's input voltage, current and temperature to a file on the card in a
Micro SD Card Module connected to Slot1.

Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// Constants
const Slot& SLOT = SLOT1;
const char* const FILENAME = "/yukon_log.csv";    // The file to add the readings to
constexpr float INTERVAL = 1.0f;                  // The time to wait between each reading

// Variables
Yukon yukon;                                      // Create a new Yukon object
MicroSDModule module;                             // Create a MicroSDModule object
FIL file;                                         // The file on the card to add readings to

// Function to write a line to the file, returning whether all of it was written
bool write_line(const char* line) {
  UINT written = 0;
  return f_write(&file, line, strlen(line), &written) == FR_OK && written == strlen(line);
}

int main() {
  stdio_init_all();
  yukon.init();

  yukon.register_with_slot(module, SLOT);                 // Register the MicroSDModule object with the slot
  YukonError error = yukon.verify_and_initialise();       // Verify that a MicroSDModule is attached to Yukon, and initialise it

  if(error == YukonError::NONE) {
    if(!module.mount()) {                                 // Mount the card so its files can be accessed
      printf("Could not read the card. Check it is inserted and formatted as FAT or exFAT\n");
    }

    // Open the file for adding to, and write a heading line
    else if(f_open(&file, FILENAME, FA_WRITE | FA_OPEN_APPEND) != FR_OK) {
      printf("Could not open %s\n", FILENAME);
    }
    else {
      write_line("Time (s),Voltage (V),Current (A),Temperature (C)\n");
      absolute_time_t start = get_absolute_time();

      // Loop until the BOOT/USER button is pressed
      while(!yukon.is_boot_pressed()) {
        float seconds = absolute_time_diff_us(start, get_absolute_time()) / 1000000.0f;
        float voltage = yukon.read_input_voltage();
        float current = yukon.read_current();
        float temperature = yukon.read_temperature();

        char line[64];
        snprintf(line, sizeof(line), "%.1f,%.2f,%.2f,%.1f", seconds, voltage, current, temperature);
        if(!write_line(line) || !write_line("\n")) {
          printf("Could not write to %s\n", FILENAME);
          break;
        }
        f_sync(&file);                                    // Save the line to the card, in case power is lost
        printf("%s\n", line);

        sleep_ms((uint32_t)(INTERVAL * 1000.0f));         // Sleep for a number of seconds
      }

      f_close(&file);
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
