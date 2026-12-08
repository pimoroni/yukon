#include <cmath>
#include <cstdio>
#include "pico/stdlib.h"
#include "yukon.hpp"
#include "devices/feetech_servo.hpp"

/*
Calibrate a Feetech STS servo's angle offset with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.

Press "A" to increment the servo angle offset.
Press "B" to decrement the servo angle offset.
Press "Boot/User" to exit the program.

STS servos keep their angle offset in EEPROM, so each change is saved on the servo as it is made.
*/

using namespace pimoroni;

// Constants
const Slot& SLOT = SLOT1;
constexpr uint8_t SERVO_ID = 1;             // The ID of the servo to control (1 is the factory default)
constexpr float VOLTAGE_LIMIT = 8.4f;       // The voltage to not exceed, to protect the servos (a 7.4V STS3215's maximum)
constexpr float ANGLE_INCREMENT = 5.0f;     // The angle (in degrees) to change the offset by when button 'A' or 'B' are pressed
constexpr float POWER_ON_DELAY = 1.0f;      // The time to sleep after turning on the power, for serial servos to power on
constexpr float START_DURATION = 2.0f;      // The duration over which the servo will move to its starting angle
constexpr float OFFSET_DURATION = 0.5f;     // The duration over which the servo will move to its new zero after each offset change

// Variables
Yukon yukon(VOLTAGE_LIMIT);                 // Create a new Yukon object, with a lower voltage limit set
SerialServoModule module(STSServo::BAUD_RATE);  // Create a SerialServoModule object, at the baud rate of Feetech servos
bool last_button_states[] = { false, false };   // The last states of the buttons

// Function to check if the button has been newly pressed
bool button_newly_pressed(uint button) {
  bool button_state = yukon.is_pressed(button);
  bool button_pressed = button_state && !last_button_states[button];
  last_button_states[button] = button_state;

  return button_pressed;
}

// Function to change the servo's angle offset by an amount, then move it to its new zero
void change_offset(STSServo& servo, float& angle_offset, float change) {
  angle_offset += change;
  servo.set_angle_offset(angle_offset);
  servo.move_to(0.0f, OFFSET_DURATION);             // Move to the new zero
  printf("Angle Offset: %s\n", FloatRepr(angle_offset).c_str());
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
    // Create an STSServo object to interact with the servo,
    // giving it access to the module's UART and Duplexer
    STSServo servo(SERVO_ID, module.uart(), module.duplexer());

    if(servo.init()) {
      printf("\n");
      printf("Controls:\n");
      printf("- Press 'A' to increment the servo angle offset by %s\n", FloatRepr(ANGLE_INCREMENT).c_str());
      printf("- Press 'B' to decrement the servo angle offset by %s\n", FloatRepr(ANGLE_INCREMENT).c_str());
      printf("- Press 'Boot/User' to exit the program.\n");
      printf("\n");

      // Print out the initial angle offset stored on the servo, and start changing offsets from it
      float angle_offset = servo.angle_offset().value_or(0.0f);
      printf("Angle Offset: %s\n", FloatRepr(angle_offset).c_str());

      servo.move_to(0.0f, START_DURATION);              // Move the servo to its starting angle
      error = yukon.monitored_sleep(START_DURATION);    // Wait for the serial servo to move to its starting angle

      // Loop until the BOOT/USER button is pressed
      while(error == YukonError::NONE && !yukon.is_boot_pressed()) {

        // Has the A button been pressed?
        if(button_newly_pressed(Yukon::SWITCH_A)) {
          change_offset(servo, angle_offset, ANGLE_INCREMENT);
          yukon.set_led(Yukon::SWITCH_A, true);         // Show that A was pressed
        }
        else {
          yukon.set_led(Yukon::SWITCH_A, false);        // A is no longer newly pressed
        }

        // Has the B button been pressed?
        if(button_newly_pressed(Yukon::SWITCH_B)) {
          change_offset(servo, angle_offset, -ANGLE_INCREMENT);
          yukon.set_led(Yukon::SWITCH_B, true);         // Show that B was pressed
        }
        else {
          yukon.set_led(Yukon::SWITCH_B, false);        // B is no longer newly pressed
        }

        // Perform a single check of Yukon's internal voltage, current, and temperature sensors
        error = yukon.monitor_once();
      }

      // Print out the angle offset saved on the servo
      printf("Saved Angle Offset: %s\n", FloatRepr(servo.angle_offset().value_or(NAN)).c_str());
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
