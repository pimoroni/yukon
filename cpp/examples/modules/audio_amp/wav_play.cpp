#include <cstdio>
#include "pico/stdlib.h"
#include "yukon.hpp"

/*
Play wave files out of an Audio Amp Module connected to Slot1.
The files "ahoy.wav" and "bye.wav" are built into the program, from wav_files.S.

Press "A" to start the first WAV file, or stop if anything is already playing.
Press "B" to start the second WAV file, or stop if anything is already playing.
Press "Boot/User" to exit the program.
*/

using namespace pimoroni;

// The WAV files, from wav_files.S
extern "C" const uint8_t ahoy_wav[], ahoy_wav_end[];
extern "C" const uint8_t bye_wav[], bye_wav_end[];

// Constants
const Slot& SLOT = SLOT1;
constexpr uint AUDIO_PIO = 0;               // The PIO to output audio with (0 or 1)
constexpr uint AUDIO_SM = 0;                // The state machine of the PIO to output audio with (0 to 3)
constexpr float VOLUME_A = 0.6f;            // The volume (between 0.0 and 1.0) to play the first file at
constexpr float VOLUME_B = 0.6f;            // The volume (between 0.0 and 1.0) to play the second file at

// Variables
Yukon yukon;                                // Create a new Yukon object
AudioAmpModule amp(AUDIO_PIO, AUDIO_SM);    // Create an AudioAmpModule object
bool last_button_states[] = { false, false };   // The last states of the buttons

// Function to check if the button has been newly pressed
bool button_newly_pressed(uint button) {
  bool button_state = yukon.is_pressed(button);
  bool button_pressed = button_state && !last_button_states[button];
  last_button_states[button] = button_state;

  return button_pressed;
}

// Function to play a WAV file if nothing is playing, or stop what is playing
void play_or_stop(const uint8_t* wav, const uint8_t* wav_end, float volume, uint button, const char* name) {
  if(!amp.player().is_playing()) {
    amp.player().play_wav(wav, wav_end - wav);      // Play the file
    amp.set_volume(volume);                         // Set the volume to play the file at
    yukon.set_led(button, true);                    // Show that the file is playing
    printf("Playing the %s WAV file\n", name);
  }
  else {
    amp.player().stop();                            // Stop whichever file is currently playing
    printf("Stopping playback\n");
  }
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
    amp.enable();                                       // Enable the audio amplifier

    printf("\n");
    printf("Controls:\n");
    printf("- Press 'A' to play 'ahoy.wav', or stop what is currently playing\n");
    printf("- Press 'B' to play 'bye.wav', or stop what is currently playing\n");
    printf("\n");

    // Loop until the BOOT/USER button is pressed
    while(!yukon.is_boot_pressed()) {

      // Has the button been pressed?
      if(button_newly_pressed(Yukon::SWITCH_A)) {
        play_or_stop(ahoy_wav, ahoy_wav_end, VOLUME_A, Yukon::SWITCH_A, "first");
      }

      // Has the button been pressed?
      if(button_newly_pressed(Yukon::SWITCH_B)) {
        play_or_stop(bye_wav, bye_wav_end, VOLUME_B, Yukon::SWITCH_B, "second");
      }

      // Has either file stopped playing?
      if(!amp.player().is_playing()) {
        yukon.set_led(Yukon::SWITCH_A, false);
        yukon.set_led(Yukon::SWITCH_B, false);
      }

      // Perform a single check of Yukon's internal voltage, current, and temperature sensors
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
