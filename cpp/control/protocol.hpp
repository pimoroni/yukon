// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// The text side of the Yukon Control protocol, which checks a line's checksum, splits it into
// commands and words, and reads the numbers, slots and names in them. It has no Pico SDK
// dependency, so it is tested on the build machine by tests/protocol_test.cpp. What the commands do
// is in session.cpp.

#pragma once

#include <cstddef>
#include <cstdint>

namespace yukon_control {

  constexpr size_t LINE_LIMIT = 256;      // The longest line, not counting its ending
  constexpr unsigned SLOT_COUNT = 6;

  // A part of a line, which is not null-terminated
  struct Word {
    const char* text = nullptr;
    size_t length = 0;

    // Check if the word is exactly the given text
    bool is(const char* other) const;
  };

  // The bitwise XOR of every byte of text, which a line can carry after a '*'
  uint8_t checksum(const char* text, size_t length);

  enum class Checksum { NONE, GOOD, BAD };

  // Check the checksum at the end of a null-terminated line, if it has one. body_length is set to
  // the length of the line before the '*', or the whole line without one.
  Checksum check_checksum(const char* line, size_t& body_length);

  // Split text into the commands between ';', each without its surrounding spaces. Returns the
  // number of commands, or -1 if there are more than max or one of them is empty.
  int split_commands(const char* text, size_t length, Word* commands, size_t max);

  // Split a command into its words, which one or more spaces separate. Returns the number of words,
  // or -1 if there are more than max.
  int split_words(const Word& command, Word* words, size_t max);

  // A decimal number with an optional sign and fraction, such as "-0.25"
  bool parse_number(const Word& word, float& value);

  // A whole number with an optional sign
  bool parse_int(const Word& word, int32_t& value);

  // "0" or "1"
  bool parse_bool(const Word& word, bool& value);

  // A slot from 1 to SLOT_COUNT
  bool parse_slot(const Word& word, unsigned& slot);

  // A slot with an optional channel, such as "3" or "3.2". channel is 0 when none is given, and
  // otherwise counts from 1.
  bool parse_channel(const Word& word, unsigned& slot, unsigned& channel);

  // An option such as "freq=25000", split either side of its '='
  bool split_option(const Word& word, Word& name, Word& value);

  // A reading's name, such as "vin", "2.enc" or "3.1.speed". slot and channel are 0 when not given.
  struct ReadingName {
    unsigned slot = 0;
    unsigned channel = 0;
    Word name;
  };

  bool parse_reading(const Word& word, ReadingName& reading);

}
