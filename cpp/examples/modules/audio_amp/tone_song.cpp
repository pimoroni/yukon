#include <cstdio>
#include <cstring>
#include "pico/stdlib.h"
#include "yukon.hpp"

/*
Play a sequence of tones out of an Audio Amp Module connected to Slot1.

Press "A" to start or stop the tone song.
Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// A note's name and its frequency in Hz, for converting the song's notes into tones
struct Tone {
  const char* note;
  uint frequency;
};

const Tone TONES[] = {
  {"B0", 31}, {"C1", 33}, {"CS1", 35}, {"D1", 37}, {"DS1", 39}, {"E1", 41}, {"F1", 44}, {"FS1", 46},
  {"G1", 49}, {"GS1", 52}, {"A1", 55}, {"AS1", 58}, {"B1", 62}, {"C2", 65}, {"CS2", 69}, {"D2", 73},
  {"DS2", 78}, {"E2", 82}, {"F2", 87}, {"FS2", 93}, {"G2", 98}, {"GS2", 104}, {"A2", 110}, {"AS2", 117},
  {"B2", 123}, {"C3", 131}, {"CS3", 139}, {"D3", 147}, {"DS3", 156}, {"E3", 165}, {"F3", 175}, {"FS3", 185},
  {"G3", 196}, {"GS3", 208}, {"A3", 220}, {"AS3", 233}, {"B3", 247}, {"C4", 262}, {"CS4", 277}, {"D4", 294},
  {"DS4", 311}, {"E4", 330}, {"F4", 349}, {"FS4", 370}, {"G4", 392}, {"GS4", 415}, {"A4", 440}, {"AS4", 466},
  {"B4", 494}, {"C5", 523}, {"CS5", 554}, {"D5", 587}, {"DS5", 622}, {"E5", 659}, {"F5", 698}, {"FS5", 740},
  {"G5", 784}, {"GS5", 831}, {"A5", 880}, {"AS5", 932}, {"B5", 988}, {"C6", 1047}, {"CS6", 1109}, {"D6", 1175},
  {"DS6", 1245}, {"E6", 1319}, {"F6", 1397}, {"FS6", 1480}, {"G6", 1568}, {"GS6", 1661}, {"A6", 1760}, {"AS6", 1865},
  {"B6", 1976}, {"C7", 2093}, {"CS7", 2217}, {"D7", 2349}, {"DS7", 2489}, {"E7", 2637}, {"F7", 2794}, {"FS7", 2960},
  {"G7", 3136}, {"GS7", 3322}, {"A7", 3520}, {"AS7", 3729}, {"B7", 3951}, {"C8", 4186}, {"CS8", 4435}, {"D8", 4699},
  {"DS8", 4978}
};

// Put the notes for your song in here! "P" is a pause.
const char* const SONG[] = {
  "F6", "F6", "E6", "F6", "F5", "P", "F5", "P", "C6", "AS5", "A5", "C6", "F6", "P", "F6", "P",
  "G6", "FS6", "G6", "G5", "P", "G5", "P", "G6", "F6", "E6", "D6", "C6", "P", "C6", "P", "D6",
  "E6", "F6", "E6", "D6", "C6", "D6", "C6", "AS5", "A5", "AS5", "A5", "G5", "F5", "G5", "F5", "E5",
  "D5", "C5", "D5", "E5", "F5", "G5", "AS5", "A5", "G5", "A5", "F5", "P", "F5"
};

// Constants
const Slot& SLOT = SLOT1;
constexpr uint AUDIO_PIO = 0;               // The PIO to output audio with (0 or 1)
constexpr uint AUDIO_SM = 0;                // The state machine of the PIO to output audio with (0 to 3)
constexpr float NOTE_DURATION = 0.150f;     // The time (in seconds) to play each note for. Change this to make the song play faster or slower
constexpr float NOTE_VOLUME = 0.6f;         // The volume (between 0.0 and 1.0) to play the notes at

// Variables
Yukon yukon;                                // Create a new Yukon object
AudioAmpModule amp(AUDIO_PIO, AUDIO_SM);    // Create an AudioAmpModule object

// Variables for recording the button state and if it has been toggled
bool button_toggle = false;
bool last_button_state = false;

// Function to check if the button has been toggled
bool check_button_toggle() {
  bool button_state = yukon.is_pressed(Yukon::SWITCH_A);
  if(button_state && !last_button_state) {
    button_toggle = !button_toggle;
    yukon.set_led(Yukon::SWITCH_A, button_toggle);
  }
  last_button_state = button_state;

  return button_toggle;
}

// Function to get the frequency of a note, or 0 for one not in TONES
uint note_frequency(const char* note) {
  for(const Tone& tone : TONES) {
    if(strcmp(tone.note, note) == 0) {
      return tone.frequency;
    }
  }
  return 0;
}

int main() {
  stdio_init_all();
  yukon.init();

  yukon.register_with_slot(amp, SLOT);                 // Register the AudioAmpModule object with the slot
  YukonError error = yukon.verify_and_initialise();    // Verify that an AudioAmpModule is attached to Yukon, and initialise it
  if(error == YukonError::NONE) {
    error = yukon.enable_main_output();                 // Turn on power to the module slots
  }

  if(error == YukonError::NONE) {
    amp.enable();                                       // Enable the audio amp. This includes I2C configuration
    amp.set_volume(NOTE_VOLUME);                        // Set the output volume of the audio amp

    printf("\n");
    printf("Controls:\n");
    printf("- Press 'A' to start or stop the tone song\n");
    printf("\n");

    // Loop until the BOOT/USER button is pressed
    while(error == YukonError::NONE && !yukon.is_boot_pressed()) {

      yukon.set_led(Yukon::SWITCH_A, button_toggle);

      // Has the button been toggled?
      if(check_button_toggle()) {

        // Play the song
        for(const char* note : SONG) {
          if(!check_button_toggle() || error != YukonError::NONE) {
            break;
          }

          if(strcmp(note, "P") == 0) {
            amp.player().pause();                       // Pause for the duration of this note
          }
          else {
            amp.player().play_tone(note_frequency(note), 1.0f);   // Get the frequency of the note and play it
          }

          error = yukon.monitored_sleep(NOTE_DURATION);
        }

        button_toggle = false;

        amp.player().stop();
      }

      // Perform a single check of Yukon's internal voltage, current, and temperature sensors
      if(error == YukonError::NONE) {
        error = yukon.monitor_once();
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
