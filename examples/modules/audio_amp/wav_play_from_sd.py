from pimoroni_yukon import Yukon
from pimoroni_yukon import SLOT1 as CARD_SLOT
from pimoroni_yukon import SLOT2 as AMP_SLOT
from pimoroni_yukon import SLOT3 as POT_SLOT
from pimoroni_yukon.modules import AudioAmpModule, MicroSDModule, PotModule
from pimoroni_yukon.timing import ticks_ms, ticks_diff

"""
Play wave files from the card in a Micro SD Card Module connected to Slot1, out of an Audio Amp
Module connected to Slot2. A Potentiometer + RGB Module connected to Slot3 sets the volume, with its
LED going from green to red as the volume rises.
You will need to copy the files "ahoy.wav" and "bye.wav" over to the root of your card.
Use mono files for your own sounds, as stereo needs more than the card can be read at.

Press "A" to start the first WAV file, or stop if anything is already playing.
Press "B" to start the second WAV file, or stop if anything is already playing.
Press "Boot/User" to exit the program.
"""

# Constants
I2S_ID = 0                  # The I2S instance to use for audio (only 0 and 1 supported)
PATH = "/sd"                # Where to mount the card
WAV_FILE_A = "ahoy.wav"     # The first wave file. Make sure this file is present in the root of your card
WAV_FILE_B = "bye.wav"      # The second wave file. Make sure this file is present in the root of your card
SAMPLES = 10                # How many readings of the potentiometer to average
POT_INTERVAL_MS = 50        # How often to read the potentiometer
VOLUME_STEP = 0.01          # The smallest change in volume to send to the amp
LOUD_HUE = 0.0              # The LED hue at full volume (red)
QUIET_HUE = 0.333           # The LED hue at zero volume (green)

# Variables
yukon = Yukon()                                 # Create a new Yukon object
card = MicroSDModule()                          # Create a MicroSDModule object
amp = AudioAmpModule(I2S_ID)                    # Create an AudioAmpModule object
pot = PotModule()                               # Create a PotModule object
last_button_states = {'A': False, 'B': False}   # The last states of the buttons
volume = -1.0                                   # The volume last sent to the amp
last_pot_ms = 0                                 # When the potentiometer was last read


# Function to check if the button has been newly pressed
def button_newly_pressed(btn):
    button_state = yukon.is_pressed(btn)
    button_pressed = button_state and not last_button_states[btn]
    last_button_states[btn] = button_state

    return button_pressed


# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    yukon.register_with_slot(card, CARD_SLOT)   # Register the MicroSDModule object with the slot
    yukon.register_with_slot(amp, AMP_SLOT)     # Register the AudioAmpModule object with the slot
    yukon.register_with_slot(pot, POT_SLOT)     # Register the PotModule object with the slot
    yukon.verify_and_initialise()               # Verify that the modules are attached to Yukon, and initialise them

    if not card.card_present():
        print("No card detected. Insert a card and run the program again")
    else:
        card.mount(PATH)                        # Mount the card so its files can be accessed
        yukon.enable_main_output()              # Turn on power to the module slots

        amp.enable()                            # Enable the audio amplifier
        amp.player.set_root(PATH)               # Play files from the card rather than Yukon's filesystem

        print()  # New line
        print("Controls:")
        print(f"- Press 'A' to play '{WAV_FILE_A}', or stop what is currently playing")
        print(f"- Press 'B' to play '{WAV_FILE_B}', or stop what is currently playing")
        print("- Turn the potentiometer to change the volume")
        print()  # New line

        # Loop until the BOOT/USER button is pressed
        while not yukon.is_boot_pressed():

            # Has the button been pressed?
            if button_newly_pressed('A'):
                # Is nothing playing?
                if not amp.player.is_playing():
                    amp.player.play_wav(WAV_FILE_A)     # Play file A
                    yukon.set_led('A', True)            # Show that file A is playing
                    print("Playing the first WAV file")
                else:
                    amp.player.stop()                   # Stop whichever file is currently playing
                    print("Stopping playback")

            # Has the button been pressed?
            if button_newly_pressed('B'):
                # Is nothing playing?
                if not amp.player.is_playing():
                    amp.player.play_wav(WAV_FILE_B)     # Play file B
                    yukon.set_led('B', True)            # Show that file B is playing
                    print("Playing the second WAV file")
                else:
                    amp.player.stop()                   # Stop whichever file is currently playing
                    print("Stopping playback")

            # Has either file stopped playing?
            if not amp.player.is_playing():
                yukon.set_led('A', False)
                yukon.set_led('B', False)

            # Read the potentiometer every so often, leaving time for the card to be read between
            if ticks_diff(ticks_ms(), last_pot_ms) >= POT_INTERVAL_MS:
                last_pot_ms = ticks_ms()
                reading = pot.read(SAMPLES)

                # Has the volume changed? If so, send it to the amp and show it on the potentiometer's LED
                if abs(reading - volume) >= VOLUME_STEP:
                    volume = reading
                    amp.set_volume(volume)
                    pot.set_hsv(QUIET_HUE + (LOUD_HUE - QUIET_HUE) * volume, 1.0, 1.0)

            # Perform a single check of Yukon's internal voltage, current, and temperature sensors
            yukon.monitor_once()

finally:
    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
