// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
#include "audio.hpp"
#include "audio_i2s.pio.h"
#include "../logging.hpp"

namespace pimoroni {

  namespace {
    // The DMA interrupt every player shares
    constexpr uint DMA_IRQ_INDEX = 1;
    constexpr uint DMA_IRQ = DMA_IRQ_1;

    // The tone amplitudes that sound equally loud for a sine, a square and a triangle
    constexpr float SINE_SCALE = 1.0f;
    constexpr float SQUARE_SCALE = 0.2f;
    constexpr float TRIANGLE_SCALE = 0.5f;

    // The longest format chunk, which WAVE_FORMAT_EXTENSIBLE writes
    constexpr uint32_t FORMAT_LENGTH = 40;

    uint16_t read_u16(const uint8_t* bytes) {
      return bytes[0] | (bytes[1] << 8);
    }

    uint32_t read_u32(const uint8_t* bytes) {
      return bytes[0] | (bytes[1] << 8) | (bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
    }

    // Pack a 16-bit frame into one FIFO word, the left sample in its upper half
    uint32_t frame_word(int16_t left, int16_t right) {
      return ((uint32_t)(uint16_t)left << 16) | (uint16_t)right;
    }
  }

  WavPlayer* WavPlayer::players[MAX_PLAYERS] = {};

  WavPlayer::WavPlayer(uint pio, uint sm, uint sck_pin, uint ws_pin, uint sd_pin)
    : pio_index(pio)
    , sm(sm)
    , sck_pin(sck_pin)
    , ws_pin(ws_pin)
    , sd_pin(sd_pin) {
    if(pio > 1) {
      panic("pio out of range. Expected 0 or 1");
    }
    if(sm > 3) {
      panic("sm out of range. Expected 0 to 3");
    }
    if(ws_pin != sck_pin + 1) {
      panic("ws_pin must follow sck_pin, as the PIO drives them as a pair");
    }
  }

  WavPlayer::~WavPlayer() {
    deinit();
  }

  bool WavPlayer::play_wav(const uint8_t* wav, size_t size, bool loop, uint32_t position) {
    stop_i2s();     // Stop any active playback and terminate the I2S output

    if(size < 12 || memcmp(wav, "RIFF", 4) != 0 || memcmp(&wav[8], "WAVE", 4) != 0) {
      logging::warn("not a WAV file\n");
      return false;
    }

    // Each chunk starts with an ID and a size, and its body is padded to an even length. Only the
    // format and the samples are read. Anything else is stepped over, such as the LIST chunk an
    // audio editor keeps its tags in.
    bool has_format = false;
    uint16_t channels = 0;
    uint32_t sample_rate = 0;
    size_t chunk = 12;
    while(true) {
      if(chunk + 8 > size) {
        logging::warn(has_format ? "no audio data found\n" : "not a WAV file\n");
        return false;
      }
      uint32_t chunk_size = read_u32(&wav[chunk + 4]);
      size_t body = chunk + 8;

      if(memcmp(&wav[chunk], "fmt ", 4) == 0) {
        uint32_t length = std::min(chunk_size, FORMAT_LENGTH);
        if(body + length > size) {
          logging::warn("not a WAV file\n");
          return false;
        }
        if(!read_format(&wav[body], length, channels, sample_rate)) {
          return false;
        }
        has_format = true;
      }
      else if(memcmp(&wav[chunk], "data", 4) == 0) {
        if(!has_format) {
          logging::warn("not a WAV file\n");
          return false;
        }
        wav_data = &wav[body];
        wav_size = std::min<size_t>(chunk_size, size - body);
        break;
      }

      chunk = body + chunk_size + (chunk_size & 1);
    }

    wav_stereo = channels == 2;
    loop_wav = loop;                // Record if the user wants the file to loop
    loop_count = 0;                 // Count loops for debugging purposes
    wav_position = position - (position % wav_block_align);

    start_i2s(wav_bits, sample_rate, PLAY, MODE_WAV);
    return true;
  }

  bool WavPlayer::play_wav(const char* wav_file, bool loop, uint32_t position) {
    stop_i2s();     // Stop any active playback and terminate the I2S output
    wav_data = nullptr;

    char path[MAX_ROOT + FF_MAX_LFN + 2];
    snprintf(path, sizeof(path), "%s%s", root, wav_file);
    if(f_open(&file, path, FA_READ) != FR_OK) {
      logging::warn("'%s' not found\n", wav_file);
      return false;
    }
    file_open = true;

    uint8_t header[FORMAT_LENGTH];
    UINT got = 0;
    if(f_read(&file, header, 12, &got) != FR_OK || got < 12 || memcmp(header, "RIFF", 4) != 0 || memcmp(&header[8], "WAVE", 4) != 0) {
      logging::warn("not a WAV file\n");
      close_file();
      return false;
    }

    // Walk the chunks as play_wav() does for memory, reading only each chunk's ID and size, and the format
    bool has_format = false;
    uint16_t channels = 0;
    uint32_t sample_rate = 0;
    FSIZE_t chunk = 12;
    FSIZE_t file_size = f_size(&file);
    while(true) {
      if(f_lseek(&file, chunk) != FR_OK || f_read(&file, header, 8, &got) != FR_OK || got < 8) {
        logging::warn(has_format ? "no audio data found\n" : "not a WAV file\n");
        close_file();
        return false;
      }
      uint32_t chunk_size = read_u32(&header[4]);
      FSIZE_t body = chunk + 8;

      if(memcmp(header, "fmt ", 4) == 0) {
        uint32_t length = std::min(chunk_size, FORMAT_LENGTH);
        if(f_read(&file, header, length, &got) != FR_OK || got < length || !read_format(header, length, channels, sample_rate)) {
          if(got < length) {
            logging::warn("not a WAV file\n");
          }
          close_file();
          return false;
        }
        has_format = true;
      }
      else if(memcmp(header, "data", 4) == 0) {
        if(!has_format) {
          logging::warn("not a WAV file\n");
          close_file();
          return false;
        }
        file_data_start = body;
        uint32_t size = (uint32_t)std::min<FSIZE_t>(chunk_size, file_size - body);
        wav_size = size - (size % wav_block_align);     // Only whole frames are read, so a loop restarts on time
        break;
      }

      chunk = body + chunk_size + (chunk_size & 1);
    }

    if(wav_size == 0) {
      logging::warn("no audio data found\n");
      close_file();
      return false;
    }

    wav_stereo = channels == 2;
    loop_wav = loop;                // Record if the user wants the file to loop
    loop_count = 0;                 // Count loops for debugging purposes

    // Start reading from the position a caller kept, if within the audio, before the interrupt starts playing
    position -= position % wav_block_align;
    if(position >= wav_size) {
      position = 0;
    }
    wav_position = position;
    file_position = position;
    f_lseek(&file, file_data_start + position);
    stream_written = 0;
    stream_read = 0;
    stream_ended = false;
    stream_starved = false;
    read_ahead();

    start_i2s(wav_bits, sample_rate, PLAY, MODE_WAV);
    return true;
  }

  void WavPlayer::set_root(const char* root) {
    // Keep the root with a single slash at its end, as the Python library does
    size_t length = strlen(root);
    while(length > 0 && root[length - 1] == '/') {
      length--;
    }
    if(length > MAX_ROOT - 1) {
      panic("root too long. Expected at most %u characters", MAX_ROOT - 1);
    }
    memcpy(this->root, root, length);
    this->root[length] = '/';
    this->root[length + 1] = '\0';
  }

  void WavPlayer::update() {
    if(!file_open) {
      return;
    }

    // Check if playback has finished, so the file is no longer needed
    if(state == STOP || state == NONE) {
      close_file();
      return;
    }

    if(stream_starved) {
      stream_starved = false;
      logging::debug("WAV playback ran out of read-ahead audio. Call update() more often\n");
    }

    // Read nothing more once the audio is being stopped
    if(state != FLUSH) {
      read_ahead();
    }
  }

  void WavPlayer::read_ahead() {
    // Read until the stream buffer is full, or to the end of the audio
    while(!stream_ended) {
      uint32_t space = STREAM_BYTES - (stream_written - stream_read);
      if(space == 0) {
        break;
      }

      // Check if the end of the audio has been read, so it either starts again or ends here
      if(file_position >= wav_size) {
        if(loop_wav) {
          f_lseek(&file, file_data_start);
          file_position = 0;
          continue;
        }
        stream_ended = true;
        break;
      }

      // Read as much as fits before the end of the buffer, then continue from its start
      uint32_t start = stream_written & (STREAM_BYTES - 1);
      uint32_t length = std::min<uint32_t>({ space, STREAM_BYTES - start, wav_size - file_position });
      UINT got = 0;
      if(f_read(&file, &stream[start], length, &got) != FR_OK || got == 0) {
        logging::warn("could not read the WAV file\n");
        stream_ended = true;      // Play out what has been read
        break;
      }
      file_position += got;

      // Write the audio before counting it, so the interrupt never plays bytes not yet read
      __compiler_memory_barrier();
      stream_written = stream_written + got;
    }
  }

  bool WavPlayer::read_format(const uint8_t* format, uint32_t length, uint16_t& channels, uint32_t& sample_rate) {
    if(length < 16) {
      logging::warn("not a WAV file\n");
      return false;
    }
    uint16_t audio_format = read_u16(&format[0]);
    channels = read_u16(&format[2]);
    sample_rate = read_u32(&format[4]);
    wav_block_align = read_u16(&format[12]);
    wav_bits = read_u16(&format[14]);

    // WAVE_FORMAT_EXTENSIBLE carries the real format code at the start of its sub-format
    if(audio_format == 0xFFFE && length >= 26) {
      audio_format = read_u16(&format[24]);
    }

    // Check if the audio is PCM at a sample size the I2S output takes, 16 or 32 bits
    if(audio_format != 1 || (wav_bits != 16 && wav_bits != 32)) {
      logging::warn("only 16-bit or 32-bit PCM audio is supported\n");
      return false;
    }
    if(channels != 1 && channels != 2) {
      logging::warn("only mono or stereo audio is supported\n");
      return false;
    }
    if(wav_block_align < channels * (wav_bits / 8)) {
      logging::warn("not a WAV file\n");
      return false;
    }
    return true;
  }

  void WavPlayer::close_file() {
    if(file_open) {
      file_open = false;
      f_close(&file);
    }
  }

  void WavPlayer::play_tone(float frequency, float amplitude, uint8_t shape) {
    if(frequency < 20.0f || frequency > 20000.0f) {
      panic("frequency out of range. Expected between 20Hz and 20KHz");
    }

    if(amplitude < 0.0f || amplitude > 1.0f) {
      panic("amplitude out of range. Expected 0.0 to 1.0");
    }

    // Check if a tone is already playing or paused, so this one can follow it without a gap. Clearing
    // the queued flag first stops the interrupt swapping tones while the next one is written.
    bool follow = mode == MODE_TONE && (state == PLAY || state == PAUSE);
    if(follow) {
      tone_queued = false;
    }
    else {
      stop_i2s();     // Stop any active playback and terminate the I2S output
      tone_queued = false;
      active_tone = 1;
    }

    // Fill the tone not playing with multiple cycles, to avoid it completing too quickly and causing drop outs
    uint target = 1 - active_tone;
    uint samples_per_cycle = (uint)(TONE_SAMPLE_RATE / frequency);
    uint length = samples_per_cycle * TONE_FULL_WAVES;
    float maximum = ((1u << (TONE_BITS_PER_SAMPLE - 1)) - 1) * amplitude;
    for(uint i = 0; i < length; i++) {
      float sample = 0.0f;
      if(shape & TONE_TRIANGLE) {
        float triangle = (float)((int)(i % samples_per_cycle) - (int)(samples_per_cycle / 2)) / samples_per_cycle;
        sample += triangle * TRIANGLE_SCALE;
      }
      if(shape & TONE_SINE) {
        sample += sinf(2.0f * (float)M_PI * i / samples_per_cycle) * SINE_SCALE;
      }
      if(shape & TONE_SQUARE) {
        sample += ((i % samples_per_cycle) < (samples_per_cycle / 2) ? 1.0f : -1.0f) * SQUARE_SCALE;
      }
      sample = std::clamp(sample, -1.0f, 1.0f);
      tones[target][i] = (int16_t)(sample * maximum);
    }
    tone_lengths[target] = length;

    if(follow) {
      tone_queued = true;
      state = PLAY;
    }
    else {
      active_tone = target;
      tone_index = 0;
      start_i2s(TONE_BITS_PER_SAMPLE, TONE_SAMPLE_RATE, PLAY, MODE_TONE);
    }
  }

  void WavPlayer::pause() {
    if(state == PLAY) {
      state = PAUSE;      // Enter the pause state on the next refill
    }
  }

  void WavPlayer::resume() {
    if(state == PAUSE) {
      state = PLAY;       // Enter the play state on the next refill
    }
  }

  void WavPlayer::stop() {
    if(state == PLAY || state == PAUSE) {
      // A WAV plays out what is already queued before stopping
      state = mode == MODE_WAV ? FLUSH : STOP;
    }
  }

  void WavPlayer::deinit() {
    stop_i2s();
    release_hardware();
  }

  bool WavPlayer::is_playing() const {
    return state != NONE && state != STOP;
  }

  bool WavPlayer::is_paused() const {
    return state == PAUSE;
  }

  std::optional<uint32_t> WavPlayer::position() const {
    if(mode != MODE_WAV || (wav_data == nullptr && !file_open) || (state != PLAY && state != PAUSE)) {
      return std::nullopt;
    }
    return wav_position;
  }

  void WavPlayer::set_up_hardware() {
    if(set_up) {
      return;
    }

    PIO pio = pio_index == 0 ? pio0 : pio1;
    pio_sm_claim(pio, sm);
    program_offset = pio_add_program(pio, &yukon_audio_i2s_program);
    pio_gpio_init(pio, sd_pin);
    pio_gpio_init(pio, sck_pin);
    pio_gpio_init(pio, ws_pin);

    // Two DMA channels take turns feeding the PIO, each starting the other as it finishes
    for(uint which = 0; which < 2; which++) {
      dma_channels[which] = dma_claim_unused_channel(true);
    }
    for(uint which = 0; which < 2; which++) {
      uint channel = dma_channels[which];
      dma_channel_config config = dma_channel_get_default_config(channel);
      channel_config_set_transfer_data_size(&config, DMA_SIZE_32);
      channel_config_set_read_increment(&config, true);
      channel_config_set_write_increment(&config, false);
      channel_config_set_dreq(&config, pio_get_dreq(pio, sm, true));
      channel_config_set_chain_to(&config, dma_channels[1 - which]);
      dma_channel_configure(channel, &config, &pio->txf[sm], buffers[which], BUFFER_WORDS, false);
      dma_irqn_set_channel_enabled(DMA_IRQ_INDEX, channel, true);
    }

    // Register this player with the shared interrupt handler, adding the handler for the first player
    bool first = true;
    for(WavPlayer* player : players) {
      first &= player == nullptr;
    }
    for(WavPlayer*& player : players) {
      if(player == nullptr) {
        player = this;
        break;
      }
    }
    if(first) {
      irq_add_shared_handler(DMA_IRQ, dma_irq_handler, PICO_SHARED_IRQ_HANDLER_DEFAULT_ORDER_PRIORITY);
      irq_set_enabled(DMA_IRQ, true);
    }

    set_up = true;
  }

  void WavPlayer::release_hardware() {
    if(!set_up) {
      return;
    }

    bool last = true;
    for(WavPlayer*& player : players) {
      if(player == this) {
        player = nullptr;
      }
      last &= player == nullptr;
    }
    if(last) {
      irq_remove_handler(DMA_IRQ, dma_irq_handler);
    }

    PIO pio = pio_index == 0 ? pio0 : pio1;
    for(int& channel : dma_channels) {
      dma_irqn_set_channel_enabled(DMA_IRQ_INDEX, channel, false);
      dma_channel_unclaim(channel);
      channel = -1;
    }
    pio_remove_program(pio, &yukon_audio_i2s_program, program_offset);
    pio_sm_unclaim(pio, sm);
    set_up = false;
  }

  void WavPlayer::start_i2s(uint bits, uint rate, State start_state, Mode start_mode) {
    set_up_hardware();

    PIO pio = pio_index == 0 ? pio0 : pio1;
    yukon_audio_i2s_program_init(pio, sm, program_offset, sd_pin, sck_pin, bits);

    // The PIO takes 2 clocks a bit, and a frame is 2 samples of bits each
    pio_sm_set_clkdiv(pio, sm, (float)clock_get_hz(clk_sys) / ((float)rate * bits * 4));

    state = start_state;
    mode = start_mode;
    flush_count = FLUSH_BUFFERS;
    tone_index = 0;

    // Fill both buffers before the first transfer, then let the channels chain from one to the other
    for(uint which = 0; which < 2; which++) {
      fill(buffers[which]);
      dma_channel_set_read_addr(dma_channels[which], buffers[which], false);
      dma_channel_set_trans_count(dma_channels[which], BUFFER_WORDS, false);
    }
    dma_channel_start(dma_channels[0]);
    pio_sm_set_enabled(pio, sm, true);
  }

  void WavPlayer::stop_i2s() {
    stop();                     // Stop any active playback
    while(is_playing()) {       // and wait for it to complete
      tight_loop_contents();
    }

    if(set_up) {
      // Stop each channel starting the other, then abort both
      PIO pio = pio_index == 0 ? pio0 : pio1;
      for(uint which = 0; which < 2; which++) {
        uint channel = dma_channels[which];
        dma_channel_hw_addr(channel)->al1_ctrl = (dma_channel_hw_addr(channel)->al1_ctrl & ~DMA_CH0_CTRL_TRIG_CHAIN_TO_BITS) |
                                                 (channel << DMA_CH0_CTRL_TRIG_CHAIN_TO_LSB);
      }
      for(int channel : dma_channels) {
        dma_channel_abort(channel);
        dma_irqn_acknowledge_channel(DMA_IRQ_INDEX, channel);
      }

      // Stop the state machine, and clear the pins to avoid a pop
      pio_sm_set_enabled(pio, sm, false);
      pio_sm_clear_fifos(pio, sm);
      pio_sm_set_pins_with_mask(pio, sm, 0, (1u << sd_pin) | (1u << sck_pin) | (1u << ws_pin));

      // Restore the chain, for the next start
      for(uint which = 0; which < 2; which++) {
        uint channel = dma_channels[which];
        dma_channel_hw_addr(channel)->al1_ctrl = (dma_channel_hw_addr(channel)->al1_ctrl & ~DMA_CH0_CTRL_TRIG_CHAIN_TO_BITS) |
                                                 (dma_channels[1 - which] << DMA_CH0_CTRL_TRIG_CHAIN_TO_LSB);
      }
    }

    state = NONE;               // Return to the none state
    close_file();
  }

  void WavPlayer::fill(uint32_t* buffer) {
    switch(state) {
    case PLAY:
      if(mode == MODE_WAV) {
        if(file_open) {
          fill_wav_stream(buffer);
        }
        else if(wav_data != nullptr) {
          fill_wav(buffer);
        }
        else {
          fill_silence(buffer, 0);
        }
      }
      else {
        fill_tone(buffer, true);
      }
      break;

    case FLUSH:
      // Flush lets the audio already queued play out, so the end of a WAV is not cut off
      if(flush_count > 0) {
        flush_count--;
      }
      else {
        state = STOP;           // Enter the stop state on the next refill
      }
      fill_silence(buffer, 0);
      break;

    default:
      // A tone finishes the waves it is part way through before its silence, as a jump to silence clicks
      if(mode == MODE_TONE) {
        fill_tone(buffer, false);
      }
      else {
        fill_silence(buffer, 0);
      }
      break;
    }
  }

  void WavPlayer::fill_wav(uint32_t* buffer) {
    uint words_per_frame = wav_bits == 16 ? 1 : 2;
    uint word = 0;
    uint32_t position = wav_position;
    while(word < BUFFER_WORDS) {
      // Check if the WAV has run out, so it either starts again or ends here
      if(position + wav_block_align > wav_size) {
        if(loop_wav && wav_size >= wav_block_align) {
          position = 0;
          loop_count++;
          continue;
        }
        fill_silence(buffer, word);
        state = FLUSH;          // Enter the flush state on the next refill
        break;
      }

      const uint8_t* frame = &wav_data[position];
      if(words_per_frame == 1) {
        int16_t left = (int16_t)read_u16(frame);
        int16_t right = wav_stereo ? (int16_t)read_u16(&frame[2]) : left;
        buffer[word++] = frame_word(left, right);
      }
      else {
        uint32_t left = read_u32(frame);
        buffer[word++] = left;
        buffer[word++] = wav_stereo ? read_u32(&frame[4]) : left;
      }
      position += wav_block_align;
    }
    wav_position = position;
  }

  void WavPlayer::fill_wav_stream(uint32_t* buffer) {
    uint words_per_frame = wav_bits == 16 ? 1 : 2;
    uint frame_bytes = words_per_frame * (wav_stereo ? 4 : 2);
    uint word = 0;
    uint32_t position = wav_position;
    uint32_t read = stream_read;
    uint32_t written = stream_written;
    __compiler_memory_barrier();    // Count the audio waiting before reading it

    while(word < BUFFER_WORDS) {
      // Check if the read-ahead has run out, so the WAV either ends here or waits for update()
      if(written - read < wav_block_align) {
        fill_silence(buffer, word);
        if(stream_ended) {
          state = FLUSH;        // Enter the flush state on the next refill
        }
        else {
          stream_starved = true;
        }
        break;
      }

      // Copy the frame's samples out of the stream, which a frame may wrap around the end of
      uint8_t frame[8];
      for(uint i = 0; i < frame_bytes; i++) {
        frame[i] = stream[(read + i) & (STREAM_BYTES - 1)];
      }

      if(words_per_frame == 1) {
        int16_t left = (int16_t)read_u16(frame);
        int16_t right = wav_stereo ? (int16_t)read_u16(&frame[2]) : left;
        buffer[word++] = frame_word(left, right);
      }
      else {
        uint32_t left = read_u32(frame);
        buffer[word++] = left;
        buffer[word++] = wav_stereo ? read_u32(&frame[4]) : left;
      }
      read += wav_block_align;

      // Follow update() back to the start of the audio when it loops
      position += wav_block_align;
      if(position >= wav_size && loop_wav) {
        position = 0;
        loop_count++;
      }
    }

    __compiler_memory_barrier();    // Finish reading the audio before freeing its space
    stream_read = read;
    wav_position = position;
  }

  void WavPlayer::fill_tone(uint32_t* buffer, bool playing) {
    uint word = 0;
    while(word < BUFFER_WORDS) {
      // Check if the tone is at the end of its waves, the only place it changes without a click
      if(tone_index == 0) {
        if(!playing) {
          break;                // A pause or stop starts its silence here
        }
        if(tone_queued) {
          active_tone = 1 - active_tone;    // Start the next tone from its beginning
          tone_queued = false;
        }
      }

      int16_t sample = tones[active_tone][tone_index];
      buffer[word++] = frame_word(sample, sample);
      if(++tone_index >= tone_lengths[active_tone]) {
        tone_index = 0;
      }
    }
    fill_silence(buffer, word);
  }

  void WavPlayer::fill_silence(uint32_t* buffer, uint from) {
    for(uint word = from; word < BUFFER_WORDS; word++) {
      buffer[word] = 0;
    }
  }

  void WavPlayer::dma_finished(uint which) {
    // Point the finished channel back at its buffer, for when the other channel starts it again, then
    // refill the buffer while the other channel plays
    dma_channel_set_read_addr(dma_channels[which], buffers[which], false);
    fill(buffers[which]);
  }

  void WavPlayer::dma_irq_handler() {
    for(WavPlayer* player : players) {
      if(player == nullptr) {
        continue;
      }
      for(uint which = 0; which < 2; which++) {
        uint channel = player->dma_channels[which];
        if(dma_irqn_get_channel_status(DMA_IRQ_INDEX, channel)) {
          dma_irqn_acknowledge_channel(DMA_IRQ_INDEX, channel);
          player->dma_finished(which);
        }
      }
    }
  }

}
