# SPDX-FileCopyrightText: 2024 Christopher Parrott for Pimoroni Ltd
#
# SPDX-License-Identifier: MIT

import math
import struct
from machine import I2S, Pin

"""
A class for playing Wav files out of an I2S audio amp. It can also play pure tones.
This code is based heavily on the work of Mike Teachman, at:
https://github.com/miketeachman/micropython-i2s-examples/blob/master/examples/wavplayer.py
"""


class WavReader:
    # The longest format chunk, which WAVE_FORMAT_EXTENSIBLE writes
    FORMAT_LENGTH = 40

    def __init__(self, file):
        self.wav_file = open(file, "rb")
        try:
            self._parse(self.wav_file)
        except ValueError:
            self.wav_file.close()
            raise

    def _parse(self, wav_file):
        if wav_file.read(4) != b"RIFF":
            raise ValueError("not a WAV file")
        _ = wav_file.read(4)                            # riff_size
        if wav_file.read(4) != b"WAVE":
            raise ValueError("not a WAV file")

        # Each chunk starts with an ID and a size, and its body is padded to an even length.
        # Only the format and the samples are read. Anything else is stepped over, such as
        # the LIST chunk an audio editor keeps its tags in
        has_format = False
        while True:
            header = wav_file.read(8)
            if len(header) < 8:
                raise ValueError("no audio data found" if has_format else "not a WAV file")
            chunk_id = header[:4]
            chunk_size = struct.unpack("<I", header[4:])[0]
            chunk_start = wav_file.tell()

            if chunk_id == b"fmt ":
                self.__read_format(wav_file.read(min(chunk_size, self.FORMAT_LENGTH)))
                has_format = True
            elif chunk_id == b"data":
                if not has_format:
                    raise ValueError("not a WAV file")
                self.offset = chunk_start
                self.size = chunk_size
                break

            wav_file.seek(chunk_start + chunk_size + (chunk_size & 1))

        wav_file.seek(self.offset)

    def __read_format(self, fields):
        if len(fields) < 16:
            raise ValueError("not a WAV file")
        audio_format, num_channels, self.sample_rate, _, self.block_align, self.bits_per_sample = \
            struct.unpack_from("<HHIIHH", fields)     # byte_rate unused

        # WAVE_FORMAT_EXTENSIBLE carries the real format code at the start of its sub-format
        if audio_format == 0xFFFE and len(fields) >= 26:
            audio_format = struct.unpack_from("<H", fields, 24)[0]

        # Check if the audio is PCM at a sample size machine.I2S takes, 16 or 32 bits
        if audio_format != 1 or self.bits_per_sample not in (16, 32):
            raise ValueError("only 16-bit or 32-bit PCM audio is supported")
        if num_channels not in (1, 2):
            raise ValueError("only mono or stereo audio is supported")

        self.format = I2S.MONO if num_channels == 1 else I2S.STEREO

        # if self.sample_rate != 44_100 and self.sample_rate != 48_000:
        #    raise ValueError(f"WAV sample rate of {self.sample_rate} invalid. Only 44.1KHz or 48KHz audio are supported")

    def seek(self, pos):
        return self.wav_file.seek(pos + self.offset)

    def tell(self):
        return self.wav_file.tell() - self.offset

    def readinto(self, buf):
        max_bytes = self.size - self.tell()
        max_bytes = max(0, min(len(buf), max_bytes))
        return self.wav_file.readinto(buf[:max_bytes])

    def close(self):
        self.wav_file.close()


class WavPlayer:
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
    INTERNAL_BUFFER_LENGTH = WAV_BUFFER_LENGTH * 2

    TONE_SAMPLE_RATE = 44_100
    TONE_BITS_PER_SAMPLE = 16
    TONE_FULL_WAVES = 2

    # ibuf_ms grows the I2S ring to hold at least that many milliseconds of whatever plays, for a
    # program whose refills can be held up. The ring is sized from the sound's byte rate as it starts
    def __init__(self, id, sck_pin, ws_pin, sd_pin, amp_enable=None, ibuf_len=INTERNAL_BUFFER_LENGTH, root="/", ibuf_ms=None):
        self.__id = id
        self.__sck_pin = sck_pin
        self.__ws_pin = ws_pin
        self.__sd_pin = sd_pin
        self.__ibuf_len = ibuf_len
        self.__ibuf_ms = ibuf_ms
        self.__enable = None

        # Manually tweak the tone amplitude for equal loudness of sine/square/triangle
        self.__amplitude_scale = [1.0, 0.2, 0.5]

        if amp_enable is not None:
            self.__enable = Pin(amp_enable, Pin.OUT)

        # Set the directory to search for files in
        self.set_root(root)

        self.__state = WavPlayer.NONE
        self.__mode = WavPlayer.MODE_WAV
        self.__wav_file = None
        self.__loop_wav = False
        self.__flush_count = 0
        self.__audio_out = None

        # Allocate a small array of blank audio samples used for silence
        self.__silence_samples = bytearray(self.SILENCE_BUFFER_LENGTH)

        # Allocate a larger array for WAV audio samples, using a memoryview for more efficient access
        self.__wav_samples_mv = memoryview(bytearray(self.WAV_BUFFER_LENGTH))

        # Reserve a variable for audio samples used for tones
        self.__tone_samples = None
        self.__queued_samples = None

    def set_root(self, root):
        self.__root = root.rstrip("/") + "/"

    def play_wav(self, wav_file, loop=False, position=0):
        self.__stop_i2s()                                       # Stop any active playback and terminate the I2S instance

        # Open and parse the WAV file, returning the necessary parameters to initialise I2S communication
        try:
            self.__wav_file = WavReader(self.__root + wav_file)
        except OSError:
            raise ValueError(f"'{wav_file}' not found") from None
        self.__loop_wav = loop                                  # Record if the user wants the file to loop
        self.__loop_count = 0                                   # Count loops for debugging purposes

        # Is there a position() a caller kept to pick up from? Sought here before the I2S
        # callback starts reading, so nothing races the seek
        if position:
            self.__wav_file.seek(position)

        self.__start_i2s(bits=self.__wav_file.bits_per_sample,
                         format=self.__wav_file.format,
                         rate=self.__wav_file.sample_rate,
                         state=WavPlayer.PLAY,
                         mode=WavPlayer.MODE_WAV)

    def play_tone(self, frequency, amplitude, shape=TONE_SINE):
        if frequency < 20.0 or frequency > 20_000:
            raise ValueError("frequency out of range. Expected between 20Hz and 20KHz")

        if amplitude < 0.0 or amplitude > 1.0:
            raise ValueError("amplitude out of range. Expected 0.0 to 1.0")

        if not isinstance(shape, (list, tuple)):
            shape = (shape, )

        # Create a buffer containing the pure tone samples
        samples_per_cycle = int(self.TONE_SAMPLE_RATE // frequency)  # A float frequency gives a float result
        sample_size_in_bytes = self.TONE_BITS_PER_SAMPLE // 8
        samples = bytearray(self.TONE_FULL_WAVES * samples_per_cycle * sample_size_in_bytes)
        maximum = (pow(2, self.TONE_BITS_PER_SAMPLE) // 2 - 1) * amplitude

        format = "<h" if self.TONE_BITS_PER_SAMPLE == 16 else "<l"

        # Populate the buffer with multiple cycles to avoid it completing too quickly and causing drop outs
        for i in range(samples_per_cycle * self.TONE_FULL_WAVES):
            sample = 0
            if self.TONE_TRIANGLE in shape:
                triangle = (i % samples_per_cycle) - (samples_per_cycle // 2)
                triangle /= samples_per_cycle
                triangle *= self.__amplitude_scale[self.TONE_TRIANGLE]
                sample += triangle
            if self.TONE_SINE in shape:
                sine = math.sin(2 * math.pi * i / samples_per_cycle)
                sine *= self.__amplitude_scale[self.TONE_SINE]
                sample += sine
            if self.TONE_SQUARE in shape:
                square = 1 if (i % samples_per_cycle) < (samples_per_cycle // 2) else -1
                square *= self.__amplitude_scale[self.TONE_SQUARE]
                sample += square
            sample = max(-1, min(1, sample))
            struct.pack_into(format, samples, i * sample_size_in_bytes, int(sample * maximum))

        # Are we not already playing tones?
        if not (self.__mode == WavPlayer.MODE_TONE and (self.__state == WavPlayer.PLAY or self.__state == WavPlayer.PAUSE)):
            self.__stop_i2s()                                       # Stop any active playback and terminate the I2S instance
            self.__tone_samples = samples
            self.__start_i2s(bits=self.TONE_BITS_PER_SAMPLE,
                             format=I2S.MONO,
                             rate=self.TONE_SAMPLE_RATE,
                             state=WavPlayer.PLAY,
                             mode=WavPlayer.MODE_TONE)
        else:
            self.__queued_samples = samples
            self.__state = WavPlayer.PLAY

    def pause(self):
        if self.__state == WavPlayer.PLAY:
            self.__state = WavPlayer.PAUSE          # Enter the pause state on the next callback

    def resume(self):
        if self.__state == WavPlayer.PAUSE:
            self.__state = WavPlayer.PLAY           # Enter the play state on the next callback

    def stop(self):
        if self.__state == WavPlayer.PLAY or self.__state == WavPlayer.PAUSE:
            if self.__mode == WavPlayer.MODE_WAV:
                # Enter the flush state on the next callback and close the file
                # It is done in this order to prevent the callback entering the play
                # state after we close the file but before we change the state)
                self.__state = WavPlayer.FLUSH
                self.__wav_file.close()
            else:
                self.__state = WavPlayer.STOP

    def deinit(self):
        self.__stop_i2s()

    def is_playing(self):
        return self.__state != WavPlayer.NONE and self.__state != WavPlayer.STOP

    # How far into the current WAV's data playback has reached, in bytes, for play_wav() to
    # pick up from later. None where no WAV is playing or paused
    def position(self):
        if self.__mode != WavPlayer.MODE_WAV or self.__wav_file is None:
            return None
        if self.__state != WavPlayer.PLAY and self.__state != WavPlayer.PAUSE:
            return None
        return self.__wav_file.tell()

    def is_paused(self):
        return self.__state == WavPlayer.PAUSE

    def __start_i2s(self, bits=16, format=I2S.MONO, rate=44_100, state=STOP, mode=MODE_WAV):
        import gc
        gc.collect()
        ibuf = self.__ibuf_len
        if self.__ibuf_ms is not None:
            # Rounded up to whole refills, and never below the fixed length
            byte_rate = rate * bits // 8 * (1 if format == I2S.MONO else 2)
            wanted = byte_rate * self.__ibuf_ms // 1000
            ibuf = max(ibuf, -(-wanted // self.WAV_BUFFER_LENGTH) * self.WAV_BUFFER_LENGTH)
        self.__audio_out = I2S(
            self.__id,
            sck=self.__sck_pin,
            ws=self.__ws_pin,
            sd=self.__sd_pin,
            mode=I2S.TX,
            bits=bits,
            format=format,
            rate=rate,
            ibuf=ibuf,
        )

        self.__state = state
        self.__mode = mode
        self.__flush_count = ibuf // self.SILENCE_BUFFER_LENGTH + 1
        self.__audio_out.irq(self.__i2s_callback)
        self.__audio_out.write(self.__silence_samples)

        if self.__enable is not None:
            self.__enable.on()

    def __stop_i2s(self):
        self.stop()                     # Stop any active playback
        while self.is_playing():        # and wait for it to complete
            pass

        if self.__enable is not None:
            self.__enable.off()

        if self.__audio_out is not None:
            self.__audio_out.deinit()   # Deinit any active I2S comms

        self.__state = WavPlayer.NONE   # Return to the none state

    def __i2s_callback(self, arg):
        # PLAY
        if self.__state == WavPlayer.PLAY:
            if self.__mode == WavPlayer.MODE_WAV:
                if self.__loop_wav:  # Looped playback
                    loop_read = 0
                    while loop_read < self.WAV_BUFFER_LENGTH:
                        num_read = self.__wav_file.readinto(self.__wav_samples_mv[loop_read:])      # Read the next section of the WAV file
                        loop_read += num_read
                        if num_read == 0:
                            _ = self.__wav_file.seek(0)    # Play again, so advance to first byte of sample data
                            self.__loop_count += 1
                    self.__audio_out.write(self.__wav_samples_mv)

                else:  # Single shot playback
                    num_read = self.__wav_file.readinto(self.__wav_samples_mv)

                    if num_read:
                        self.__audio_out.write(self.__wav_samples_mv[: num_read])   # We are within the file, so write out the next audio samples
                    else:
                        self.__audio_out.write(self.__silence_samples)              # Play silence to end this callback

                    # Have we reached the end of the file? (num_read is either 0 or a short read)
                    if num_read < self.WAV_BUFFER_LENGTH:
                        # Do we want to loop the WAV playback?
                        self.__wav_file.close()                                 # Stop playing, so close the file
                        self.__state = WavPlayer.FLUSH                          # and enter the flush state on the next callback

            else:
                if self.__queued_samples is not None:
                    self.__tone_samples = self.__queued_samples
                    self.__queued_samples = None
                self.__audio_out.write(self.__tone_samples)

        # PAUSE or STOP
        elif self.__state == WavPlayer.PAUSE or self.__state == WavPlayer.STOP:
            self.__audio_out.write(self.__silence_samples)                  # Play silence

        # FLUSH
        elif self.__state == WavPlayer.FLUSH:
            # Flush is used to allow the residual audio samples in the internal buffer to be written
            # to the I2S peripheral. This step avoids part of the sound file from being cut off
            if self.__flush_count > 0:
                self.__flush_count -= 1
            else:
                self.__state = WavPlayer.STOP                               # Enter the stop state on the next callback
            self.__audio_out.write(self.__silence_samples)                  # Play silence

        # NONE
        elif self.__state == WavPlayer.NONE:
            pass
