#include <cstdio>
#include <cstring>
#include "pico/stdlib.h"
#include "yukon.hpp"

/*
List all the files and folders on the card in a Micro SD Card Module connected to Slot1.
*/

using namespace pimoroni;

// Constants
const Slot& SLOT = SLOT1;

constexpr uint MAX_PATH = 256;     // The longest path to a folder that can be listed

// Variables
Yukon yukon;                  // Create a new Yukon object
MicroSDModule module;         // Create a MicroSDModule object

// The path of the folder being listed, and the details of the file or folder within it being printed.
// Each is shared by every level of print_directory(), to keep the stack small.
char path[MAX_PATH] = "";
FILINFO info;


// Function to print the contents of the folder at path, and of every folder within it
void print_directory(uint tabs = 0) {
  DIR folder;
  if(f_opendir(&folder, path) != FR_OK) {
    printf("Could not open %s\n", path);
    return;
  }

  while(f_readdir(&folder, &info) == FR_OK && info.fname[0] != '\0') {
    bool is_folder = info.fattrib & AM_DIR;

    char size[16] = "";
    if(!is_folder) {
      if(info.fsize < 1000) {
        snprintf(size, sizeof(size), "%u B", (uint)info.fsize);
      }
      else if(info.fsize < 1000000) {
        snprintf(size, sizeof(size), "%.1f KB", info.fsize / 1000.0f);
      }
      else {
        snprintf(size, sizeof(size), "%.1f MB", info.fsize / 1000000.0f);
      }
    }

    // Indent the name to show how deep it is, and mark folders with a slash
    int printed = printf("%*s%s%s", (int)(tabs * 3), "", info.fname, is_folder ? "/" : "");
    printf("%*s %10s\n", printed < 40 ? 40 - printed : 0, "", size);

    // Print the contents of the folder too
    if(is_folder) {
      size_t length = strlen(path);
      if(length + strlen(info.fname) + 2 > MAX_PATH) {
        printf("Path too long to list\n");
        continue;
      }
      snprintf(path + length, MAX_PATH - length, "/%s", info.fname);
      print_directory(tabs + 1);
      path[length] = '\0';
    }
  }

  f_closedir(&folder);
}


int main() {
  stdio_init_all();
  yukon.init();

  yukon.register_with_slot(module, SLOT);                 // Register the MicroSDModule object with the slot
  YukonError error = yukon.verify_and_initialise();       // Verify that a MicroSDModule is attached to Yukon, and initialise it

  if(error == YukonError::NONE) {
    if(!module.card_present()) {
      printf("No card detected. Insert a card and run the program again\n");
    }
    else if(!module.mount()) {                            // Mount the card so its files can be accessed
      printf("Could not read the card. Check it is formatted as FAT or exFAT\n");
    }
    else {
      printf("Files on card:\n");
      printf("==============\n");
      print_directory();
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
