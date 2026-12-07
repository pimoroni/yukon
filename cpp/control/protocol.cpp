// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include "protocol.hpp"

#include <cstdlib>
#include <cstring>

namespace yukon_control {

  static bool is_digit(char c) {
    return c >= '0' && c <= '9';
  }

  // Trim spaces from both ends of a word
  static Word trimmed(const char* text, size_t length) {
    while(length > 0 && *text == ' ') {
      text++;
      length--;
    }
    while(length > 0 && text[length - 1] == ' ') {
      length--;
    }
    return Word{text, length};
  }

  bool Word::is(const char* other) const {
    return strlen(other) == length && strncmp(text, other, length) == 0;
  }

  uint8_t checksum(const char* text, size_t length) {
    uint8_t result = 0;
    for(size_t i = 0; i < length; i++) {
      result ^= (uint8_t)text[i];
    }
    return result;
  }

  Checksum check_checksum(const char* line, size_t& body_length) {
    size_t length = strlen(line);
    const char* star = strrchr(line, '*');
    if(star == nullptr) {
      body_length = length;
      return Checksum::NONE;
    }

    body_length = star - line;
    Word given = {star + 1, length - body_length - 1};
    int32_t value;
    if(!parse_int(given, value) || given.text[0] == '-' || given.text[0] == '+' || value > 255) {
      return Checksum::BAD;
    }
    return (checksum(line, body_length) == value) ? Checksum::GOOD : Checksum::BAD;
  }

  int split_commands(const char* text, size_t length, Word* commands, size_t max) {
    Word whole = trimmed(text, length);
    if(whole.length == 0) {
      return 0;
    }

    size_t count = 0;
    size_t start = 0;
    for(size_t i = 0; i <= whole.length; i++) {
      if(i == whole.length || whole.text[i] == ';') {
        Word command = trimmed(whole.text + start, i - start);
        if(command.length == 0 || count == max) {
          return -1;
        }
        commands[count++] = command;
        start = i + 1;
      }
    }
    return (int)count;
  }

  int split_words(const Word& command, Word* words, size_t max) {
    size_t count = 0;
    size_t i = 0;
    while(i < command.length) {
      // Skip the spaces before the next word
      while(i < command.length && command.text[i] == ' ') {
        i++;
      }
      if(i == command.length) {
        break;
      }

      size_t start = i;
      while(i < command.length && command.text[i] != ' ') {
        i++;
      }
      if(count == max) {
        return -1;
      }
      words[count++] = Word{command.text + start, i - start};
    }
    return (int)count;
  }

  bool parse_number(const Word& word, float& value) {
    // Check the form is [sign] digits [. digits], with at least one digit in all
    size_t i = 0;
    if(i < word.length && (word.text[i] == '-' || word.text[i] == '+')) {
      i++;
    }
    size_t digits = 0;
    while(i < word.length && is_digit(word.text[i])) {
      i++;
      digits++;
    }
    if(i < word.length && word.text[i] == '.') {
      i++;
      while(i < word.length && is_digit(word.text[i])) {
        i++;
        digits++;
      }
    }
    if(digits == 0 || i != word.length || word.length > 31) {
      return false;
    }

    char buffer[32];
    memcpy(buffer, word.text, word.length);
    buffer[word.length] = '\0';
    value = strtof(buffer, nullptr);
    return true;
  }

  bool parse_int(const Word& word, int32_t& value) {
    size_t i = 0;
    bool negative = false;
    if(i < word.length && (word.text[i] == '-' || word.text[i] == '+')) {
      negative = (word.text[i] == '-');
      i++;
    }
    if(i == word.length || word.length - i > 9) {
      return false;
    }

    int32_t result = 0;
    for(; i < word.length; i++) {
      if(!is_digit(word.text[i])) {
        return false;
      }
      result = result * 10 + (word.text[i] - '0');
    }
    value = negative ? -result : result;
    return true;
  }

  bool parse_bool(const Word& word, bool& value) {
    if(word.is("0") || word.is("1")) {
      value = (word.text[0] == '1');
      return true;
    }
    return false;
  }

  bool parse_slot(const Word& word, unsigned& slot) {
    if(word.length == 1 && word.text[0] >= '1' && word.text[0] < (char)('1' + SLOT_COUNT)) {
      slot = word.text[0] - '0';
      return true;
    }
    return false;
  }

  bool parse_channel(const Word& word, unsigned& slot, unsigned& channel) {
    const char* dot = (const char*)memchr(word.text, '.', word.length);
    if(dot == nullptr) {
      channel = 0;
      return parse_slot(word, slot);
    }

    Word slot_word = {word.text, (size_t)(dot - word.text)};
    Word channel_word = {dot + 1, word.length - slot_word.length - 1};
    int32_t value;
    if(!parse_slot(slot_word, slot) || !parse_int(channel_word, value) || !is_digit(channel_word.text[0]) || value < 1) {
      return false;
    }
    channel = (unsigned)value;
    return true;
  }

  bool split_option(const Word& word, Word& name, Word& value) {
    const char* equals = (const char*)memchr(word.text, '=', word.length);
    if(equals == nullptr || equals == word.text || equals == word.text + word.length - 1) {
      return false;
    }
    name = Word{word.text, (size_t)(equals - word.text)};
    value = Word{equals + 1, word.length - name.length - 1};
    return true;
  }

  bool parse_reading(const Word& word, ReadingName& reading) {
    if(word.length == 0) {
      return false;
    }

    // Check if the name starts with a slot, as "2.enc" or "3.1.speed" do
    reading.slot = 0;
    reading.channel = 0;
    if(!is_digit(word.text[0])) {
      reading.name = word;
      return true;
    }

    const char* last_dot = nullptr;
    for(size_t i = 0; i < word.length; i++) {
      if(word.text[i] == '.') {
        last_dot = word.text + i;
      }
    }
    if(last_dot == nullptr || last_dot == word.text + word.length - 1) {
      return false;
    }

    Word address = {word.text, (size_t)(last_dot - word.text)};
    reading.name = Word{last_dot + 1, word.length - address.length - 1};
    return parse_channel(address, reading.slot, reading.channel) && !is_digit(reading.name.text[0]);
  }

}
