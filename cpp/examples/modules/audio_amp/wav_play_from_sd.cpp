#include <cmath>
#include <cstdio>
#include "pico/stdlib.h"
#include "yukon.hpp"

/*
Play wave files from the card in a Micro SD Card Module connected to Slot1, out of an Audio Amp
Module connected to Slot2. A Potentiometer + RGB Module connected to Slot3 sets the volume, with its
LED going from green to red as the volume rises.
You will need to copy the files "ahoy.wav" and "bye.wav" over to the root of your card.

Press "A" to start the first WAV file, or stop if anything is already playing.
Press "B" to start the second WAV file, or stop if anything is already playing.
Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// Constants
const Slot& CARD_SLOT = SLOT1;
const Slot& AMP_SLOT = SLOT2;
const Slot& POT_SLOT = SLOT3;
constexpr uint AUDIO_PIO = 0;                   // The PIO to output audio with (0 or 1)
constexpr uint AUDIO_SM = 0;                    // The state machine of the PIO to output audio with (0 to 3)
const char* const WAV_FILE_A = "ahoy.wav";      // The first wave file. Make sure this file is present in the root of your card
const char* const WAV_FILE_B = "bye.wav";       // The second wave file. Make sure this file is present in the root of your card
constexpr uint SAMPLES = 10;                    // How many readings of the potentiometer to average
constexpr uint32_t POT_INTERVAL_MS = 50;        // How often to read the potentiometer
constexpr float VOLUME_STEP = 0.01f;            // The smallest change in volume to send to the amp
constexpr float LOUD_HUE = 0.0f;                // The LED hue at full volume (red)
constexpr float QUIET_HUE = 0.333f;             // The LED hue at zero volume (green)

// Variables
Yukon yukon;                                    // Create a new Yukon object
MicroSDModule card;                             // Create a MicroSDModule object
AudioAmpModule amp(AUDIO_PIO, AUDIO_SM);        // Create an AudioAmpModule object
PotModule pot;                                  // Create a PotModule object
bool last_button_states[] = { false, false };   // The last states of the buttons
float volume = -1.0f;                           // The volume last sent to the amp
absolute_time_t last_pot_time = nil_time;       // When the potentiometer was last read

// Function to check if the button has been newly pressed
bool button_newly_pressed(uint button) {
  bool button_state = yukon.is_pressed(button);
  bool button_pressed = button_state && !last_button_states[button];
  last_button_states[button] = button_state;

  return button_pressed;
}

// Function to play a WAV file if nothing is playing, or stop what is playing
void play_or_stop(const char* wav_file, uint button, const char* name) {
  if(!amp.player().is_playing()) {
    if(amp.player().play_wav(wav_file)) {           // Play the file
      yukon.set_led(button, true);                  // Show that the file is playing
      printf("Playing the %s WAV file\n", name);
    }
  }
  else {
    amp.player().stop();                            // Stop whichever file is currently playing
    printf("Stopping playback\n");
  }
}

int main() {
  stdio_init_all();
  yukon.init();

  yukon.register_with_slot(card, CARD_SLOT);           // Register the MicroSDModule object with the slot
  yukon.register_with_slot(amp, AMP_SLOT);             // Register the AudioAmpModule object with the slot
  yukon.register_with_slot(pot, POT_SLOT);             // Register the PotModule object with the slot
  YukonError error = yukon.verify_and_initialise();    // Verify that the modules are attached to Yukon, and initialise them

  if(error == YukonError::NONE) {
    if(!card.card_present()) {
      printf("No card detected. Insert a card and run the program again\n");
    }
    else if(!card.mount()) {                            // Mount the card so its files can be accessed
      printf("Could not read the card. Check it is formatted as FAT or exFAT\n");
    }
    else {
      error = yukon.enable_main_output();               // Turn on power to the module slots
    }
  }

  if(error == YukonError::NONE && card.is_mounted()) {
    amp.enable();                                       // Enable the audio amplifier

    printf("\n");
    printf("Controls:\n");
    printf("- Press 'A' to play '%s', or stop what is currently playing\n", WAV_FILE_A);
    printf("- Press 'B' to play '%s', or stop what is currently playing\n", WAV_FILE_B);
    printf("- Turn the potentiometer to change the volume\n");
    printf("\n");

    // Loop until the BOOT/USER button is pressed
    while(!yukon.is_boot_pressed()) {

      // Has the button been pressed?
      if(button_newly_pressed(Yukon::SWITCH_A)) {
        play_or_stop(WAV_FILE_A, Yukon::SWITCH_A, "first");
      }

      // Has the button been pressed?
      if(button_newly_pressed(Yukon::SWITCH_B)) {
        play_or_stop(WAV_FILE_B, Yukon::SWITCH_B, "second");
      }

      // Has either file stopped playing?
      if(!amp.player().is_playing()) {
        yukon.set_led(Yukon::SWITCH_A, false);
        yukon.set_led(Yukon::SWITCH_B, false);
      }

      // Read the potentiometer every so often, leaving time for the card to be read between
      if(absolute_time_diff_us(last_pot_time, get_absolute_time()) >= POT_INTERVAL_MS * 1000) {
        last_pot_time = get_absolute_time();
        float reading = pot.read(SAMPLES);

        // Has the volume changed? If so, send it to the amp and show it on the potentiometer's LED
        if(fabsf(reading - volume) >= VOLUME_STEP) {
          volume = reading;
          amp.set_volume(volume);
          pot.set_hsv(QUIET_HUE + (LOUD_HUE - QUIET_HUE) * volume, 1.0f, 1.0f);
        }
      }

      // Perform a single check of Yukon's internal voltage, current, and temperature sensors.
      // This also reads more of the playing WAV file from the card.
      error = yukon.monitor_once();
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
