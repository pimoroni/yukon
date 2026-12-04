#include <cmath>
#include <cstdio>
#include <vector>
#include "pico/stdlib.h"
#include "yukon.hpp"
#include "devices/dynamixel_servo.hpp"

/*
Move a set of Dynamixel AX servos attached to a set of Serial Bus Servo modules connected to Slots.
A wave pattern will be played on the attached servos.

Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// Constants
constexpr float VOLTAGE_LIMIT = 12.0f;      // The voltage to not exceed, to protect the servos
constexpr float SPEED = 0.005f;             // How much to advance the servo phase offset by each update
constexpr uint UPDATES = 50;                // How many times to update the servos per second
constexpr float SERVO_EXTENT = 45.0f;       // How far from zero to move the servos
constexpr float WAVE_SPEED = 100.0f;        // The speed (in degrees per second) the servos follow the wave at, faster than it ever moves
constexpr float RESPONSE_TIMEOUT = 0.005f;  // How long to wait for a serial servo to respond
constexpr float POWER_ON_DELAY = 1.0f;      // The time to sleep after turning on the power, for serial servos to power on
constexpr float START_SPEED = 45.0f;        // The speed (in degrees per second) the servos will move to their starting angles at
constexpr float START_DURATION = 2.0f;      // The time to wait for the servos to reach their starting angles

// Variables
Yukon yukon(VOLTAGE_LIMIT);                 // Create a new Yukon object, with a lower voltage limit set
SerialServoModule modules[] = {             // SerialServoModule objects, one for each slot that has the module,
  SerialServoModule(AXServo::BAUD_RATE),    // at the baud rate of Dynamixel servos
  SerialServoModule(AXServo::BAUD_RATE),
  SerialServoModule(AXServo::BAUD_RATE),
  SerialServoModule(AXServo::BAUD_RATE),
  SerialServoModule(AXServo::BAUD_RATE),
  SerialServoModule(AXServo::BAUD_RATE)
};
uint num_modules = 0;                       // How many of the SerialServoModule objects are in use
std::vector<AXServo> servos;                // A list to store AXServo objects created later
float phase_offset = 0.0f;                  // The offset used to animate the servos

// Function to get a servo angle from its index
float angle_from_index(uint index, float offset = 0.0f) {
  float phase = (((float)index / servos.size()) + offset) * M_PI * 2.0f;
  float angle = sinf(phase) * SERVO_EXTENT;
  return angle;
}

int main() {
  stdio_init_all();
  yukon.init();

  // Find out which slots of Yukon have SerialServoModules attached
  SlotList slots;
  YukonError error = yukon.find_slots_with(SerialServoModule::TYPE, slots);
  if(error == YukonError::NONE) {
    for(const Slot* slot : SLOTS) {
      if(slots.contains(slot->ID)) {
        yukon.register_with_slot(modules[num_modules], *slot);  // Register a SerialServoModule object with the slot
        num_modules++;
      }
    }

    error = yukon.verify_and_initialise();              // Verify that SerialServoModules are attached to Yukon, and initialise them
  }
  if(error == YukonError::NONE) {
    error = yukon.enable_main_output();                 // Turn on power to the module slots
  }
  if(error == YukonError::NONE) {
    error = yukon.monitored_sleep(POWER_ON_DELAY);      // Wait for serial servos to power up
  }

  if(error == YukonError::NONE) {
    // Go through each servo ID
    for(uint m = 0; m < num_modules; m++) {
      SerialServoModule& module = modules[m];
      for(uint servo_id = 0; servo_id < AXServo::BROADCAST_ID; servo_id++) {
        // Is there a servo with the current ID?
        if(AXServo::detect(servo_id, module.uart(), module.duplexer(), RESPONSE_TIMEOUT)) {
          AXServo& servo = servos.emplace_back(servo_id, module.uart(), module.duplexer());
          if(!servo.init()) {
            servos.pop_back();                          // Leave out a servo that did not reply to its ID check
          }
        }
      }
    }

    // Record the number of servos that will be driven
    printf("%u servos available\n", servos.size());

    // Move all servos to their starting angles
    for(uint i = 0; i < servos.size(); i++) {
      servos[i].move_to(angle_from_index(i), START_SPEED);
    }

    error = yukon.monitored_sleep(START_DURATION);      // Wait for serial servos to move to their starting angles
  }

  if(error == YukonError::NONE) {
    absolute_time_t current_time = get_absolute_time(); // Record the start time of the program loop

    // Loop until the BOOT/USER button is pressed
    while(!yukon.is_boot_pressed()) {

      // Move all the servos to new values
      for(uint i = 0; i < servos.size(); i++) {
        float angle = angle_from_index(i, phase_offset);
        servos[i].move_to(angle, WAVE_SPEED);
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
