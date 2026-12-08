#include <cstdio>
#include "pico/stdlib.h"
#include "tca9555.h"
#include "yukon.hpp"

/*
Read the IO pins of a single Yukon slot.

Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// Constants
const Slot& SLOT = SLOT1;
constexpr uint32_t SLEEP_MS = 500;  // The time to sleep between each reading

// Variables
Yukon yukon;                        // A new Yukon object

int main() {
  stdio_init_all();
  yukon.init();

  // Configure the slot's 'Fast' pins as inputs. These are the RP2040's own GPIO
  for(uint pin : { SLOT.FAST1, SLOT.FAST2, SLOT.FAST3, SLOT.FAST4 }) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
  }

  // Configure the slot's 'Slow' pins as inputs. These are on Yukon's IO expanders
  for(uint pin : { SLOT.SLOW1, SLOT.SLOW2, SLOT.SLOW3 }) {
    tca_gpio_set_config(pin, false);
  }

  // Loop until the BOOT/USER button is pressed
  while(!yukon.is_boot_pressed()) {

    // Read the slot's four 'Fast' pins
    bool state_f1 = gpio_get(SLOT.FAST1);
    bool state_f2 = gpio_get(SLOT.FAST2);
    bool state_f3 = gpio_get(SLOT.FAST3);
    bool state_f4 = gpio_get(SLOT.FAST4);

    // Read the slot's three 'Slow' pins. These have internal
    // pull-ups so will read 1 if left disconnected
    bool state_s1 = tca_gpio_get_input(SLOT.SLOW1);
    bool state_s2 = tca_gpio_get_input(SLOT.SLOW2);
    bool state_s3 = tca_gpio_get_input(SLOT.SLOW3);

    // Read the slot's two analog pins
    float adc1 = yukon.read_slot_adc1(SLOT);
    float adc2 = yukon.read_slot_adc2(SLOT);

    // Print out the pin states in a nice format
    printf("F1 = %d, ", state_f1);
    printf("F2 = %d, ", state_f2);
    printf("F3 = %d, ", state_f3);
    printf("F4 = %d, ", state_f4);
    printf("S1 = %d, ", state_s1);
    printf("S2 = %d, ", state_s2);
    printf("S3 = %d, ", state_s3);
    printf("A1 = %s, ", FloatRepr(adc1).c_str());
    printf("A2 = %s\n", FloatRepr(adc2).c_str());

    sleep_ms(SLEEP_MS);             // Sleep for a number of milliseconds
  }

  // Put the board back into a safe state, regardless of how the program may have ended
  yukon.reset();

  // Keep running rather than return from main(), which halts the chip and its USB connection
  while(true) {
    sleep_ms(100);
  }
}
