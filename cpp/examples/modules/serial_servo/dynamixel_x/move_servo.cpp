#include <cstdio>
#include "pico/stdlib.h"
#include "yukon.hpp"
#include "devices/dynamixel_x_servo.hpp"

/*
Move a Dynamixel X servo between two angles with Yukon's onboard buttons.
This uses a Serial Bus Servo module connected to Slot1.

Press "A" to move the servo to the first angle.
Press "B" to move the servo to the second angle.
Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// Constants
const Slot& SLOT = SLOT1;
constexpr uint8_t SERVO_ID = 1;             // The ID of the servo to control (1 is the factory default)
constexpr float VOLTAGE_LIMIT = 6.0f;       // The voltage to not exceed, to protect the servos (an XL330's maximum)
constexpr float ANGLE_A = -45.0f;           // The angle (in degrees) the servo will move to when button 'A' is pressed
constexpr float ANGLE_B = 45.0f;            // The angle (in degrees) the servo will move to when button 'B' is pressed
constexpr float MOVEMENT_DURATION = 1.0f;   // The time (in seconds) the servo will perform the movements over
constexpr float POWER_ON_DELAY = 1.0f;      // The time to sleep after turning on the power, for serial servos to power on
constexpr uint32_t SLEEP_MS = 100;          // The time to sleep between each update

// Variables
Yukon yukon(VOLTAGE_LIMIT);                 // Create a new Yukon object, with a lower voltage limit set
SerialServoModule module(XServo::BAUD_RATE);  // Create a SerialServoModule object, at the baud rate of Dynamixel X servos
bool last_button_states[] = { false, false };   // The last states of the buttons

// Function to check if the button has been newly pressed
bool button_newly_pressed(uint button) {
  bool button_state = yukon.is_pressed(button);
  bool button_pressed = button_state && !last_button_states[button];
  last_button_states[button] = button_state;

  return button_pressed;
}

// Function to print out sensor readings from the servo, with None for any it did not reply to
void print_readings(XServo& servo) {
  std::optional<float> angle = servo.read_angle();
  std::optional<int16_t> current = servo.read_current();
  std::optional<float> voltage = servo.read_voltage();
  std::optional<uint8_t> temperature = servo.read_temperature();
  char current_text[8] = "None";
  if(current) {
    snprintf(current_text, sizeof(current_text), "%d", *current);
  }
  char temperature_text[8] = "None";
  if(temperature) {
    snprintf(temperature_text, sizeof(temperature_text), "%u", *temperature);
  }
  printf("Angle: %s, Current: %s, Vin: %s, Temp: %s\n",
         angle ? FloatRepr(*angle).c_str() : "None",
         current_text,
         voltage ? FloatRepr(*voltage).c_str() : "None",
         temperature_text);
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
    // Create an XServo object to interact with the servo,
    // giving it access to the module's UART and Duplexer
    XServo servo(SERVO_ID, module.uart(), module.duplexer());

    if(servo.init()) {
      printf("\n");
      printf("Controls:\n");
      printf("- Press 'A' to move the servo to %s degrees\n", FloatRepr(ANGLE_A).c_str());
      printf("- Press 'B' to move the servo to %s degrees\n", FloatRepr(ANGLE_B).c_str());
      printf("\n");

      absolute_time_t current_time = get_absolute_time(); // Record the start time of the program loop

      // Loop until the BOOT/USER button is pressed
      while(!yukon.is_boot_pressed()) {

        // Has the A button been pressed?
        if(button_newly_pressed(Yukon::SWITCH_A)) {
          servo.move_to(ANGLE_A, MOVEMENT_DURATION);
          yukon.set_led(Yukon::SWITCH_A, true);         // Show that A was pressed
        }
        else {
          yukon.set_led(Yukon::SWITCH_A, false);        // A is no longer newly pressed
        }

        // Has the B button been pressed?
        if(button_newly_pressed(Yukon::SWITCH_B)) {
          servo.move_to(ANGLE_B, MOVEMENT_DURATION);
          yukon.set_led(Yukon::SWITCH_B, true);         // Show that B was pressed
        }
        else {
          yukon.set_led(Yukon::SWITCH_B, false);        // B is no longer newly pressed
        }

        print_readings(servo);

        // Advance the current time by a number of milliseconds
        current_time = delayed_by_ms(current_time, SLEEP_MS);

        // Monitor sensors until the current time is reached, recording the min, max, and average for each
        // This approach accounts for the updates taking a non-zero amount of time to complete
        error = yukon.monitor_until(current_time);
        if(error != YukonError::NONE) {
          break;
        }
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
