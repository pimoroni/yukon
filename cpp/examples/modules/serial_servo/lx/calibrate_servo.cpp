#include <cmath>
#include <cstdio>
#include "pico/stdlib.h"
#include "yukon.hpp"
#include "devices/lx_servo.hpp"

/*
Calibrate a serial servo's angle offset with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.

Press "A" to increment the servo angle offset.
Press "B" to decrement the servo angle offset.
Press "Boot/User" to save the angle offset to the servo and exit the program.
*/

using namespace pimoroni;

// Constants
const Slot& SLOT = SLOT1;
constexpr uint8_t SERVO_ID = 1;             // The ID of the servo to control
constexpr float VOLTAGE_LIMIT = 8.4f;       // The voltage to not exceed, to protect the servos
constexpr float ANGLE_INCREMENT = 5.0f;     // The angle (in degrees) the servo will move to when button 'A' or 'B' are pressed
constexpr float POWER_ON_DELAY = 1.0f;      // The time to sleep after turning on the power, for serial servos to power on
constexpr float START_DURATION = 2.0f;      // The duration over which the servo will move to its starting angle
constexpr float SAVE_DURATION = 0.5f;       // The duration to wait after sending a save command, for it to take effect

// Variables
Yukon yukon(VOLTAGE_LIMIT);                 // Create a new Yukon object, with a lower voltage limit set
SerialServoModule module;                   // Create a SerialServoModule object
bool last_button_states[] = { false, false };   // The last states of the buttons
float angle_offset = 0.0f;                  // The angle offset being tried

// Function to check if the button has been newly pressed
bool button_newly_pressed(uint button) {
  bool button_state = yukon.is_pressed(button);
  bool button_pressed = button_state && !last_button_states[button];
  last_button_states[button] = button_state;

  return button_pressed;
}

int main() {
  stdio_init_all();
  yukon.init();

  yukon.register_with_slot(module, SLOT);              // Register the SerialServoModule object with the slot
  YukonError error = yukon.verify_and_initialise(true);    // Verify that a SerialServoModule is attached to Yukon, and initialise it
  if(error == YukonError::NONE) {
    error = yukon.enable_main_output();                 // Turn on power to the module slots
  }
  if(error == YukonError::NONE) {
    error = yukon.monitored_sleep(POWER_ON_DELAY);      // Wait for serial servos to power up
  }

  // Create an LXServo object to interact with the servo,
  // giving it access to the module's UART and Duplexer
  std::optional<LXServo> servo;
  if(error == YukonError::NONE) {
    servo.emplace(SERVO_ID, module.uart(), module.duplexer());
    if(!servo->init()) {
      servo.reset();
    }
  }

  if(servo) {
    printf("\n");
    printf("Controls:\n");
    printf("- Press 'A' to increment the servo angle offset by %s\n", FloatRepr(ANGLE_INCREMENT).c_str());
    printf("- Press 'B' to decrement the servo angle offset by %s\n", FloatRepr(ANGLE_INCREMENT).c_str());
    printf("- Press 'Boot/User' to save the angle offset to the servo and exit the program.\n");
    printf("\n");

    // Print out the initial angle offset stored on the servo
    printf("Angle Offset: %s\n", FloatRepr(servo->angle_offset().value_or(NAN)).c_str());

    servo->move_to(0.0f, START_DURATION);               // Move the servo to its starting angle
    error = yukon.monitored_sleep(START_DURATION);      // Wait for serial servos to move to their starting angles
  }

  if(servo && error == YukonError::NONE) {
    // Loop until the BOOT/USER button is pressed
    while(!yukon.is_boot_pressed()) {

      // Has the A button been pressed?
      if(button_newly_pressed(Yukon::SWITCH_A)) {
        angle_offset += ANGLE_INCREMENT;
        servo->try_angle_offset(angle_offset);
        printf("Trying Offset: %s\n", FloatRepr(angle_offset).c_str());
        yukon.set_led(Yukon::SWITCH_A, true);           // Show that A was pressed
      }
      else {
        yukon.set_led(Yukon::SWITCH_A, false);          // A is no longer newly pressed
      }

      // Has the B button been pressed?
      if(button_newly_pressed(Yukon::SWITCH_B)) {
        angle_offset -= ANGLE_INCREMENT;
        servo->try_angle_offset(angle_offset);
        printf("Trying Offset: %s\n", FloatRepr(angle_offset).c_str());
        yukon.set_led(Yukon::SWITCH_B, true);           // Show that B was pressed
      }
      else {
        yukon.set_led(Yukon::SWITCH_B, false);          // B is no longer newly pressed
      }

      // Perform a single check of Yukon's internal voltage, current, and temperature sensors
      error = yukon.monitor_once();
      if(error != YukonError::NONE) {
        break;
      }
    }
  }

  if(servo && error == YukonError::NONE) {
    // Print out the angle offset stored on the servo
    printf("Saving Angle Offset: %s\n", FloatRepr(servo->angle_offset().value_or(NAN)).c_str());

    servo->save_angle_offset();                         // Save the angle offset back onto the servo
    error = yukon.monitored_sleep(START_DURATION);      // Give the serial servo some time to save the new offset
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
