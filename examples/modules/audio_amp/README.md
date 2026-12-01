# Audio Amp Module - Micropython Examples <!-- omit in toc -->

<img src="https://shop.pimoroni.com/cdn/shop/files/yukon-06_1500x1500_crop_center.jpg" width="500">

These are micropython examples for the [Audio Amp Module for Yukon](https://shop.pimoroni.com/products/audio-amp-module-for-yukon).

- [Examples](#examples)
  - [Tone Song](#tone-song)
  - [Wav Play](#wav-play)
  - [Wav Play from SD](#wav-play-from-sd)


## Examples

### Tone Song
[tone_song.py](tone_song.py)

Play a sequence of tones out of an Audio Amp Module connected to Slot1.

### Wav Play
[wav_play.py](wav_play.py)

Play wave files out of an Audio Amp Module connected to Slot1.
You will need to copy the files "ahoy.wav" and "bye.wav" over to the root of your Yukon's filesystem.

### Wav Play from SD
[wav_play_from_sd.py](wav_play_from_sd.py)

Play wave files from the card in a Micro SD Card Module connected to Slot1, out of an Audio Amp
Module connected to Slot2. A Potentiometer + RGB Module connected to Slot3 sets the volume, with its
LED going from green to red as the volume rises.
You will need to copy the files "ahoy.wav" and "bye.wav" over to the root of your card.
