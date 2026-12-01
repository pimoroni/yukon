# WavPlayer Class - Library Reference <!-- omit in toc -->

This is the library reference for the `WavPlayer` class used to play audio out of Pimoroni Yukon's [Audio Amp Module](https://pimoroni.com/yukon).

- [Buffering](#buffering)
- [Reference](#reference)
  - [Constants](#constants)
  - [Functions](#functions)


## Buffering

The player reads each WAV file a piece at a time, between the lines of your program, and queues the audio for the amplifier to play. By default it holds only around 23 milliseconds of 44.1kHz mono sound, so a program that spends longer than that in a single call, such as a write to Yukon's filesystem, can make playback stutter.

Giving `ibuf_ms` lets the player hold that many milliseconds of sound instead, at the cost of more memory while a sound plays. For example, `ibuf_ms=100` holds a tenth of a second, which uses around 9KB for 44.1kHz mono audio, or 18KB for stereo.


## Reference

### Constants

```python
# Internal states
PLAY = 0
PAUSE = 1
FLUSH = 2
STOP = 3
NONE = 4

MODE_WAV = 0
MODE_TONE = 1

TONE_SINE = 0
TONE_SQUARE = 1
TONE_TRIANGLE = 2

# Default buffer length
SILENCE_BUFFER_LENGTH = 1024
WAV_BUFFER_LENGTH = 1024
INTERNAL_BUFFER_LENGTH = 2048

TONE_SAMPLE_RATE = 44_100
TONE_BITS_PER_SAMPLE = 16
TONE_FULL_WAVES = 2
```


### Functions

```python
# Initialisation
WavPlayer(id: int,
          sck_pin: Pin,
          ws_pin: Pin,
          sd_pin: Pin,
          amp_enable: Pin | None=None,
          ibuf_len: int=INTERNAL_BUFFER_LENGTH,
          root: string="/",
          ibuf_ms: int | None=None)
deinit() -> None

# Directories
set_root(root: string) -> None

# Player Control
play_wav(wav_file: string, loop: bool=False, position: int=0) -> None
play_tone(frequency: float, amplitude: float, shape: int | list[int] | tuple[int]=TONE_SINE) -> None
pause() -> None
resume() -> None
stop() -> None
is_playing() -> bool
is_paused() -> bool
position() -> int | None
```
