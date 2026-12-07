// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// Tests for the Yukon Control protocol's text handling, run on the build machine rather than Yukon.
//
//     g++ -std=c++17 -Wall -Wextra -I cpp/control cpp/control/protocol.cpp cpp/control/tests/protocol_test.cpp -o protocol_test
//     ./protocol_test

#include <cmath>
#include <cstdio>
#include <cstring>
#include "protocol.hpp"

using namespace yukon_control;

static int failures = 0;

static void check(bool condition, const char* description) {
  if(!condition) {
    printf("FAIL: %s\n", description);
    failures++;
  }
}

static Word word(const char* text) {
  return Word{text, strlen(text)};
}

static void test_checksum() {
  size_t length;
  check(check_checksum("ping", length) == Checksum::NONE && length == 4, "a line without a checksum");

  char line[32];
  snprintf(line, sizeof(line), "ping*%u", checksum("ping", 4));
  check(check_checksum(line, length) == Checksum::GOOD && length == 4, "a matching checksum");

  snprintf(line, sizeof(line), "ping*%u", (checksum("ping", 4) + 1) % 256);
  check(check_checksum(line, length) == Checksum::BAD, "a wrong checksum");
  check(check_checksum("ping*", length) == Checksum::BAD, "an empty checksum");
  check(check_checksum("ping*256", length) == Checksum::BAD, "a checksum over 255");
  check(check_checksum("ping*-1", length) == Checksum::BAD, "a negative checksum");
}

static void test_split_commands() {
  Word commands[4];
  const char* text = "m 2 0.5; m 3 -0.5";
  check(split_commands(text, strlen(text), commands, 4) == 2, "two commands");
  check(commands[0].is("m 2 0.5") && commands[1].is("m 3 -0.5"), "commands trimmed of spaces");

  check(split_commands("  ", 2, commands, 4) == 0, "a blank line holds no commands");
  check(split_commands("ping;", 5, commands, 4) == -1, "an empty command after ';'");
  check(split_commands("a;b;c;d;e", 9, commands, 4) == -1, "more commands than allowed");
}

static void test_split_words() {
  Word words[4];
  check(split_words(word("m  2 0.5"), words, 4) == 3, "words split on runs of spaces");
  check(words[0].is("m") && words[1].is("2") && words[2].is("0.5"), "each word's text");
  check(split_words(word("a b c d e"), words, 4) == -1, "more words than allowed");
}

static void test_numbers() {
  float value;
  check(parse_number(word("-0.25"), value) && value == -0.25f, "a negative fraction");
  check(parse_number(word("12"), value) && value == 12.0f, "a whole number");
  check(parse_number(word("+.5"), value) && value == 0.5f, "a fraction with no whole part");
  check(!parse_number(word("1e3"), value), "no exponents");
  check(!parse_number(word("-"), value), "a sign alone");
  check(!parse_number(word("1.2.3"), value), "two points");
  check(!parse_number(word("nan"), value), "no nan");

  int32_t whole;
  check(parse_int(word("-42"), whole) && whole == -42, "a negative whole number");
  check(!parse_int(word("4.2"), whole), "a fraction is not a whole number");

  bool flag;
  check(parse_bool(word("1"), flag) && flag, "1 is true");
  check(parse_bool(word("0"), flag) && !flag, "0 is false");
  check(!parse_bool(word("2"), flag), "2 is not a boolean");
}

static void test_addresses() {
  unsigned slot, channel;
  check(parse_slot(word("6"), slot) && slot == 6, "slot 6");
  check(!parse_slot(word("7"), slot) && !parse_slot(word("0"), slot), "slots outside 1 to 6");
  check(parse_channel(word("3"), slot, channel) && slot == 3 && channel == 0, "a slot alone");
  check(parse_channel(word("3.2"), slot, channel) && slot == 3 && channel == 2, "a slot and channel");
  check(!parse_channel(word("3.0"), slot, channel), "channels count from 1");
  check(!parse_channel(word("3."), slot, channel), "a missing channel");
  check(!parse_channel(word("3.-1"), slot, channel), "a negative channel");

  Word name, value;
  check(split_option(word("cpr=360"), name, value) && name.is("cpr") && value.is("360"), "an option");
  check(!split_option(word("cpr="), name, value) && !split_option(word("=1"), name, value), "an incomplete option");
}

static void test_readings() {
  ReadingName reading;
  check(parse_reading(word("vin"), reading) && reading.slot == 0 && reading.name.is("vin"), "a board reading");
  check(parse_reading(word("2.enc"), reading) && reading.slot == 2 && reading.channel == 0 && reading.name.is("enc"),
        "a slot reading");
  check(parse_reading(word("3.1.speed"), reading) && reading.slot == 3 && reading.channel == 1 && reading.name.is("speed"),
        "a channel reading");
  check(!parse_reading(word("2."), reading), "a slot without a name");
  check(!parse_reading(word("9.enc"), reading), "a reading from a slot that does not exist");
  check(!parse_reading(word("2.1"), reading), "a number where the name should be");
}

int main() {
  test_checksum();
  test_split_commands();
  test_split_words();
  test_numbers();
  test_addresses();
  test_readings();

  if(failures == 0) {
    printf("All protocol tests passed\n");
    return 0;
  }
  printf("%d protocol tests failed\n", failures);
  return 1;
}
