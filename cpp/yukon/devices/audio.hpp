// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// A class for playing WAV audio and pure tones out of an I2S audio amp, matching the Python library's
// WavPlayer. The audio goes out through a PIO state machine, fed by two DMA channels that take turns, and
// each finished buffer is refilled from the DMA interrupt.
//
// A WAV plays from memory, such as a file built into the program, or from a file on a mounted Micro SD
// card. A file cannot be read in the interrupt, as it could land part way through the program's own use
// of the card. So update() reads ahead into a stream buffer that the interrupt plays from.

#pragma once

#include <cstddef>
#include <optional>
#include "pico/types.h"
#include "ff.h"

namespace pimoroni {

  class AudioAmpModule;

  class WavPlayer {
  public:
    // Tone shapes, for play_tone(). Combine them to mix shapes.
    static constexpr uint8_t TONE_SINE = 0x01;
    static constexpr uint8_t TONE_SQUARE = 0x02;
    static constexpr uint8_t TONE_TRIANGLE = 0x04;

    static constexpr uint TONE_SAMPLE_RATE = 44100;
    static constexpr uint TONE_FULL_WAVES = 2;

    // The FIFO words each DMA buffer holds. Each is a 16-bit frame, or half a 32-bit frame.
    static constexpr uint BUFFER_WORDS = 256;

    // The bytes of a WAV file read ahead of playback, 46 ms of 44.1 kHz 16-bit stereo. Must be a power of 2.
    static constexpr uint STREAM_BYTES = 8192;

    // The longest root set_root() takes
    static constexpr uint MAX_ROOT = 64;

  private:
    friend class AudioAmpModule;

    enum State : uint8_t {
      PLAY,
      PAUSE,
      FLUSH,
      STOP,
      NONE
    };

    enum Mode : uint8_t {
      MODE_WAV,
      MODE_TONE
    };

    // The longest tone held, two waves of the lowest frequency play_tone() takes, 20 Hz
    static constexpr uint MAX_TONE_SAMPLES = TONE_FULL_WAVES * (TONE_SAMPLE_RATE / 20);
    static constexpr uint TONE_BITS_PER_SAMPLE = 16;
    static constexpr uint MAX_PLAYERS = 4;

    // Buffers of silence played after a WAV ends, so what is still queued plays out before stopping
    static constexpr uint FLUSH_BUFFERS = 2;

    uint pio_index;
    uint sm;
    uint sck_pin;
    uint ws_pin;
    uint sd_pin;

    bool set_up = false;
    uint program_offset = 0;
    int dma_channels[2] = { -1, -1 };
    uint32_t buffers[2][BUFFER_WORDS];

    volatile State state = NONE;
    volatile Mode mode = MODE_WAV;
    uint flush_count = 0;

    // The WAV being played. Its data is in memory at wav_data, or else in file when file_open.
    const uint8_t* wav_data = nullptr;
    uint32_t wav_size = 0;
    volatile uint32_t wav_position = 0;
    uint16_t wav_block_align = 0;
    uint16_t wav_bits = 16;
    bool wav_stereo = false;
    bool loop_wav = false;
    uint loop_count = 0;

    // The WAV file being played, and how far update() has read into its data
    char root[MAX_ROOT + 1] = "/";
    FIL file;
    bool file_open = false;
    uint32_t file_data_start = 0;
    uint32_t file_position = 0;

    // The audio update() has read ahead, from which the interrupt plays. Each count only increases, and
    // wraps around the buffer, so the bytes waiting are stream_written - stream_read.
    uint8_t stream[STREAM_BYTES];
    volatile uint32_t stream_written = 0;
    volatile uint32_t stream_read = 0;
    volatile bool stream_ended = false;     // Whether update() has read to the end of a WAV not looping
    volatile bool stream_starved = false;   // Whether playback ran out of read-ahead audio since update()

    // The tone being played, and the next one, which the interrupt swaps in at its next refill
    int16_t tones[2][MAX_TONE_SAMPLES];
    uint tone_lengths[2] = { 0, 0 };
    volatile uint active_tone = 0;
    volatile bool tone_queued = false;
    uint tone_index = 0;

    static WavPlayer* players[MAX_PLAYERS];

  public:
    // Construct a player on PIO pio (0 or 1) and its state machine sm (0 to 3). ws_pin must be sck_pin + 1.
    WavPlayer(uint pio, uint sm, uint sck_pin, uint ws_pin, uint sd_pin);
    ~WavPlayer();

    // Play a whole WAV file held in memory, of 16 or 32-bit PCM audio, mono or stereo. position= is where
    // in its audio data to start, such as position() gave earlier. Returns false if the data is not a WAV
    // file it can play, after printing why.
    bool play_wav(const uint8_t* wav, size_t size, bool loop = false, uint32_t position = 0);

    // Play the WAV file wav_file within the root, from a mounted Micro SD card. Takes the same audio and
    // arguments as play_wav() for memory. Returns false if the file could not be opened or played, after
    // printing why. Call update() often while it plays.
    bool play_wav(const char* wav_file, bool loop = false, uint32_t position = 0);

    // Set the folder play_wav() finds its files in, "/" to begin with
    void set_root(const char* root);

    // Read more of a WAV file ahead of playback, and close the file once it has finished. A WAV played from
    // a file goes silent until this is next called if its read-ahead runs out. AudioAmpModule::monitor()
    // calls this, so a program that monitors with monitored_sleep() or monitor_once() need not.
    void update();

    // Play a tone of frequency Hz, from 20 to 20000, at amplitude 0.0 to 1.0, in one shape or a mix of the
    // shape constants above. A tone played while another plays follows it without a gap.
    void play_tone(float frequency, float amplitude, uint8_t shape = TONE_SINE);

    void pause();
    void resume();
    void stop();
    void deinit();
    bool is_playing() const;
    bool is_paused() const;

    // How far into the current WAV's data playback has reached, in bytes, for play_wav() to pick up from
    // later. Empty where no WAV is playing or paused.
    std::optional<uint32_t> position() const;

  private:
    void start_i2s(uint bits = 16, uint rate = 44100, State start_state = STOP, Mode start_mode = MODE_WAV);
    void stop_i2s();
    void set_up_hardware();
    void release_hardware();

    // Check a WAV's format chunk, of length bytes, recording what it holds. Returns false after printing
    // why if it is not audio the player takes.
    bool read_format(const uint8_t* format, uint32_t length, uint16_t& channels, uint32_t& sample_rate);
    void close_file();

    // Read the WAV file into the stream buffer until it is full or the audio has all been read
    void read_ahead();

    // Fill buffer with the next audio, as the state calls for. Runs in the DMA interrupt.
    void fill(uint32_t* buffer);
    void fill_wav(uint32_t* buffer);
    void fill_wav_stream(uint32_t* buffer);
    // Fill buffer with the tone, changing to a queued tone only between its waves. With playing false,
    // the tone plays to the end of its waves, then silence follows.
    void fill_tone(uint32_t* buffer, bool playing);
    void fill_silence(uint32_t* buffer, uint from);

    void dma_finished(uint which);
    static void dma_irq_handler();
  };

}
