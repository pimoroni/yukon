// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include "session.hpp"

#include <cstdio>
#include <cstring>
#include "pico/stdlib.h"

using namespace pimoroni;

namespace yukon_control {

  static const char* state_name(Session::State state) {
    switch(state) {
      case Session::State::IDLE: return "idle";
      case Session::State::READY: return "ready";
      default: return "running";
    }
  }

  // Check a command has the number of words given, its own name included
  static Status expect_words(size_t count, size_t minimum, size_t maximum) {
    if(count < minimum || count > maximum) {
      return bad_argument("wrong number of arguments");
    }
    return Status{};
  }

  // Append text to a list of values, with a space before all but the first
  static void append_value(char* values, size_t size, const char* text) {
    size_t used = strlen(values);
    snprintf(values + used, size - used, used ? " %s" : "%s", text);
  }

  void Session::handle(const Line& line) {
    // Check if the computer on USB closed its port while in charge, rather than one on the UART
    if(line.kind == Line::DISCONNECTED) {
      if(state == State::RUNNING && last_transport == Transport::USB) {
        shut_down("ev disconnect");
      }
      return;
    }

    last_line_us = time_us_32();
    last_transport = line.transport;

    if(line.kind == Line::TOO_LONG) {
      send_line("err TooLong line is over 256 characters", line.transport);
      return;
    }

    size_t body_length;
    Checksum checksum_state = check_checksum(line.text, body_length);

    Status status;
    char values[OUTPUT_LIMIT - 16] = "";
    if(checksum_state == Checksum::BAD) {
      status = Status{"Checksum", "checksum does not match"};
    }
    else {
      Word commands[MAX_COMMANDS];
      int command_count = split_commands(line.text, body_length, commands, MAX_COMMANDS);
      if(command_count == 0) {
        return;                           // A blank line, which gets no reply
      }

      // Static, as the table is too large for core 0's stack, and only core 0 calls handle()
      static Word words[MAX_COMMANDS][MAX_WORDS];
      int word_counts[MAX_COMMANDS];
      if(command_count < 0) {
        status = bad_argument("a command is empty, or the line holds too many");
      }
      for(int i = 0; i < command_count && status.ok(); i++) {
        word_counts[i] = split_words(commands[i], words[i], MAX_WORDS);
        if(word_counts[i] < 0) {
          status = bad_argument("a command has too many words");
        }
      }

      if(status.ok()) {
        if(command_count == 1) {
          status = run(words[0], word_counts[0], true, false, values, sizeof(values));
        }
        else {
          // Check every command of a batch before carrying out any of them
          for(int i = 0; i < command_count && status.ok(); i++) {
            status = run(words[i], word_counts[i], false, true, values, sizeof(values));
          }
          for(int i = 0; i < command_count && status.ok(); i++) {
            status = run(words[i], word_counts[i], true, true, values, sizeof(values));
          }
        }
      }
    }

    char reply[OUTPUT_LIMIT];
    if(status.ok()) {
      snprintf(reply, sizeof(reply), values[0] ? "ok %s" : "ok", values);
    }
    else {
      snprintf(reply, sizeof(reply), status.text[0] ? "err %s %s" : "err %s", status.name, status.text);
    }

    // Give the reply a checksum of its own when the line carried one
    if(checksum_state != Checksum::NONE) {
      size_t length = strlen(reply);
      snprintf(reply + length, sizeof(reply) - length, "*%u", checksum(reply, length));
    }
    send_line(reply, line.transport);

    // Change the baud rate after the reply, so a computer on the UART reads it at the old rate
    if(pending_baud != 0) {
      set_uart_baud(pending_baud);
      pending_baud = 0;
    }
  }

  void Session::poll() {
    if(state == State::RUNNING) {
      YukonError error = yukon.monitor_once();
      if(error != YukonError::NONE) {
        char event[OUTPUT_LIMIT];
        snprintf(event, sizeof(event), "ev fault %s %.200s", error_name(error), yukon.last_error_message());
        shut_down(event);
      }
      else {
        bool boot_pressed = yukon.is_boot_pressed();
        if(boot_pressed && !boot_was_pressed) {
          shut_down("ev boot");
        }
        boot_was_pressed = boot_pressed;
      }

      if(state == State::RUNNING && failsafe_ms > 0 && time_us_32() - last_line_us > failsafe_ms * 1000) {
        shut_down("ev failsafe");
      }
    }

    // Check if a stream sample is due
    if(stream_hz > 0 && (int32_t)(time_us_32() - next_sample_us) >= 0) {
      send_sample();
      next_sample_us += 1000000 / stream_hz;
      if((int32_t)(time_us_32() - next_sample_us) > 0) {
        next_sample_us = time_us_32();    // Fallen behind, so skip the missed samples
      }
    }
  }

  Status Session::run(const Word* words, size_t count, bool apply, bool in_batch, char* values, size_t size) {
    const Word& command = words[0];

    // Check if the command replies with values, which a batch cannot hold
    bool has_values = command.is("?") || command.is("state") || command.is("detect") || command.is("r") ||
                      command.is("get") || command.is("stream");
    if(has_values && in_batch) {
      return bad_argument("command cannot be in a batch");
    }

    if(command.is("?")) {
      Status status = expect_words(count, 1, 1);
      if(status.ok()) snprintf(values, size, "yukon-control %s %s", PROTOCOL_VERSION, FIRMWARE_VERSION);
      return status;
    }
    if(command.is("ping")) {
      return expect_words(count, 1, 1);
    }
    if(command.is("state")) {
      Status status = expect_words(count, 1, 1);
      if(status.ok()) snprintf(values, size, "%s", state_name(state));
      return status;
    }
    if(command.is("reset")) {
      Status status = expect_words(count, 1, 1);
      if(status.ok() && apply) {
        stream_hz = 0;
        yukon.reset();
        delete_handlers();
        for(ModuleConfig& config : configs) {
          config = ModuleConfig{};
        }
        state = State::IDLE;
      }
      return status;
    }
    if(command.is("detect")) {
      return command_detect(words, count, values, size);
    }
    if(command.is("reg")) {
      return command_reg(words, count, apply);
    }
    if(command.is("unreg")) {
      Status status = expect_words(count, 2, 2);
      unsigned slot = 0;
      if(status.ok() && state != State::IDLE) status = Status{"NotReady", "modules are registered only before init"};
      if(status.ok() && !parse_slot(words[1], slot)) status = bad_slot("slots are 1 to 6");
      if(status.ok() && apply) configs[slot - 1] = ModuleConfig{};
      return status;
    }
    if(command.is("init")) {
      return command_init(words, count, apply);
    }
    if(command.is("on")) {
      Status status = expect_words(count, 1, 1);
      if(status.ok()) status = require(State::READY);
      if(status.ok() && apply && state == State::READY) {
        YukonError error = yukon.enable_main_output();
        if(error != YukonError::NONE) {
          return library_error(error);
        }
        state = State::RUNNING;
        boot_was_pressed = yukon.is_boot_pressed();
      }
      return status;
    }
    if(command.is("off")) {
      Status status = expect_words(count, 1, 1);
      if(status.ok()) status = require(State::READY);
      if(status.ok() && apply && state == State::RUNNING) {
        shut_down(nullptr);
      }
      return status;
    }
    if(command.is("en")) {
      Status status = expect_words(count, 3, 3);
      unsigned slot = 0;
      bool on = false;
      if(status.ok()) status = require(State::RUNNING);
      if(status.ok() && !parse_slot(words[1], slot)) status = bad_slot("slots are 1 to 6");
      if(status.ok() && !parse_bool(words[2], on)) status = bad_argument("give 0 or 1");
      ModuleHandler* handler = status.ok() ? handler_for(slot) : nullptr;
      if(status.ok() && handler == nullptr) status = bad_slot("no module is registered in that slot");
      if(status.ok()) status = handler->enable(on, apply);
      return status;
    }
    if(command.is("m") || command.is("s") || command.is("o")) {
      Status status = expect_words(count, 3, 3);
      unsigned slot = 0, channel = 0;
      if(status.ok()) status = require(State::RUNNING);
      if(status.ok() && !parse_channel(words[1], slot, channel)) status = bad_slot("give a slot, or a slot and channel such as 3.2");
      ModuleHandler* handler = status.ok() ? handler_for(slot) : nullptr;
      if(status.ok() && handler == nullptr) status = bad_slot("no module is registered in that slot");
      if(!status.ok()) {
        return status;
      }

      const Word& setting = words[2];
      float number = 0.0f;
      if(command.is("m")) {
        if(setting.is("stop")) return handler->motor(channel, MotorAction::STOP, 0.0f, apply);
        if(setting.is("coast")) return handler->motor(channel, MotorAction::COAST, 0.0f, apply);
        if(setting.is("brake")) return handler->motor(channel, MotorAction::BRAKE, 0.0f, apply);
        if(!parse_number(setting, number)) return bad_argument("give a speed, stop, coast or brake");
        return handler->motor(channel, MotorAction::SPEED, number, apply);
      }
      if(command.is("s")) {
        if(setting.is("off")) return handler->servo(channel, true, 0.0f, apply);
        if(!parse_number(setting, number)) return bad_argument("give a value in degrees, or off");
        return handler->servo(channel, false, number, apply);
      }
      bool on = false;
      if(!parse_bool(setting, on)) return bad_argument("give 0 or 1");
      return handler->output(channel, on, apply);
    }
    if(command.is("v")) {
      Status status = expect_words(count, 3, 3);
      unsigned slot = 0;
      float volts = 0.0f;
      if(status.ok()) status = require(State::RUNNING);
      if(status.ok() && !parse_slot(words[1], slot)) status = bad_slot("slots are 1 to 6");
      if(status.ok() && !parse_number(words[2], volts)) status = bad_argument("give a voltage");
      ModuleHandler* handler = status.ok() ? handler_for(slot) : nullptr;
      if(status.ok() && handler == nullptr) status = bad_slot("no module is registered in that slot");
      if(status.ok()) status = handler->voltage(volts, apply);
      return status;
    }
    if(command.is("led")) {
      Status status = expect_words(count, 3, 3);
      bool on = false;
      if(status.ok() && !words[1].is("a") && !words[1].is("b")) status = bad_argument("the LEDs are a and b");
      if(status.ok() && !parse_bool(words[2], on)) status = bad_argument("give 0 or 1");
      if(status.ok() && apply) yukon.set_led(words[1].is("a") ? Yukon::SWITCH_A : Yukon::SWITCH_B, on);
      return status;
    }
    if(command.is("r")) {
      return command_read(words, count, values, size);
    }
    if(command.is("stream")) {
      return command_stream(words, count, apply);
    }
    if(command.is("get") || command.is("set")) {
      bool is_get = command.is("get");
      Status status = is_get ? expect_words(count, 3, 3) : expect_words(count, 4, 4);
      unsigned slot = 0;
      float number = 0.0f;
      if(status.ok()) status = require(State::READY);
      if(status.ok() && !parse_slot(words[1], slot)) status = bad_slot("slots are 1 to 6");
      if(status.ok() && !is_get && !parse_number(words[3], number)) status = bad_argument("give a number");
      ModuleHandler* handler = status.ok() ? handler_for(slot) : nullptr;
      if(status.ok() && handler == nullptr) status = bad_slot("no module is registered in that slot");
      if(!status.ok()) {
        return status;
      }
      if(is_get) {
        Value value;
        status = handler->get_setting(words[2], value);
        if(status.ok()) value.write(values, size);
        return status;
      }
      return handler->set_setting(words[2], number, apply);
    }
    if(command.is("fs")) {
      Status status = expect_words(count, 2, 2);
      int32_t ms = 0;
      if(status.ok() && (!parse_int(words[1], ms) ||
                         (ms != 0 && (ms < (int32_t)MIN_FAILSAFE_MS || ms > (int32_t)MAX_FAILSAFE_MS)))) {
        status = bad_argument("give 0, or 50 to 10000 ms");
      }
      if(status.ok() && apply) failsafe_ms = (uint32_t)ms;
      return status;
    }
    if(command.is("baud")) {
      Status status = expect_words(count, 2, 2);
      int32_t baud = 0;
      if(status.ok() && (!parse_int(words[1], baud) || baud < (int32_t)MIN_BAUD || baud > (int32_t)MAX_BAUD)) {
        status = bad_argument("give a rate from 9600 to 1000000");
      }
      if(status.ok() && apply) pending_baud = (uint32_t)baud;
      return status;
    }

    return Status{"UnknownCommand", ""};
  }

  Status Session::library_error(YukonError error) {
    return Status{error_name(error), yukon.last_error_message()};
  }

  void Session::shut_down(const char* event) {
    for(ModuleHandler* handler : handlers) {
      if(handler != nullptr) {
        handler->stop();
      }
    }
    yukon.disable_main_output();
    state = State::READY;
    if(event != nullptr) {
      send_line(event, last_transport);
    }
  }

  void Session::delete_handlers() {
    for(unsigned i = 0; i < SLOT_COUNT; i++) {
      if(handlers[i] != nullptr) {
        yukon.deregister_slot(i + 1);
        delete handlers[i];
        handlers[i] = nullptr;
      }
    }
  }

  Status Session::require(State minimum) {
    if(state >= minimum) {
      return Status{};
    }
    return Status{"NotReady", (minimum == State::READY) ? "send init first" : "send on first"};
  }

  ModuleHandler* Session::handler_for(unsigned slot) {
    return handlers[slot - 1];
  }

  Status Session::read_value(const ReadingName& reading, Value& value) {
    if(reading.slot != 0) {
      Status status = require(State::READY);
      ModuleHandler* handler = status.ok() ? handler_for(reading.slot) : nullptr;
      if(status.ok() && handler == nullptr) status = bad_slot("no module is registered in that slot");
      if(status.ok()) status = handler->read(reading.name, reading.channel, value);
      return status;
    }

    const Word& name = reading.name;
    if(name.is("vin")) value = Value::of_float(yukon.read_input_voltage());
    else if(name.is("vout")) value = Value::of_float(yukon.read_output_voltage());
    else if(name.is("cur")) value = Value::of_float(yukon.read_current());
    else if(name.is("temp")) value = Value::of_float(yukon.read_temperature());
    else if(name.is("out")) value = Value::of_bool(yukon.is_main_output_enabled());
    else if(name.is("a")) value = Value::of_bool(yukon.is_pressed(Yukon::SWITCH_A));
    else if(name.is("b")) value = Value::of_bool(yukon.is_pressed(Yukon::SWITCH_B));
    else if(name.is("boot")) value = Value::of_bool(yukon.is_boot_pressed());
    else {
      return bad_argument("no such reading");
    }
    return Status{};
  }

  Status Session::command_detect(const Word* words, size_t count, char* values, size_t size) {
    Status status = expect_words(count, 1, 2);
    unsigned only_slot = 0;
    if(status.ok() && state == State::RUNNING) status = Status{"NotReady", "send off first"};
    if(status.ok() && count == 2 && !parse_slot(words[1], only_slot)) status = bad_slot("slots are 1 to 6");
    if(!status.ok()) {
      return status;
    }

    for(unsigned slot = 1; slot <= SLOT_COUNT; slot++) {
      if(only_slot != 0 && slot != only_slot) {
        continue;
      }
      const ModuleType* detected = nullptr;
      YukonError error = yukon.detect_in_slot(slot, detected);
      if(error != YukonError::NONE) {
        values[0] = '\0';
        return library_error(error);
      }
      char entry[32];
      snprintf(entry, sizeof(entry), "%u %s", slot, type_name(detected));
      append_value(values, size, entry);
    }
    return Status{};
  }

  Status Session::command_reg(const Word* words, size_t count, bool apply) {
    Status status = expect_words(count, 3, MAX_WORDS);
    unsigned slot = 0;
    if(status.ok() && state != State::IDLE) status = Status{"NotReady", "modules are registered only before init"};
    if(status.ok() && !parse_slot(words[1], slot)) status = bad_slot("slots are 1 to 6");
    if(status.ok() && configs[slot - 1].type != ModuleConfig::NONE) status = bad_slot("slot is already registered");

    ModuleConfig config;
    if(status.ok()) status = parse_config(words[2], words + 3, count - 3, config);
    if(status.ok() && apply) configs[slot - 1] = config;
    return status;
  }

  Status Session::command_init(const Word* words, size_t count, bool apply) {
    Status status = expect_words(count, 1, 2);
    if(status.ok() && state != State::IDLE) status = Status{"NotReady", "send reset first"};

    // Read the allow= flags, which are separated by commas
    bool allow_unregistered = false, allow_undetected = false, allow_discrepancies = false, allow_none = false;
    if(status.ok() && count == 2) {
      Word name, flags;
      if(!split_option(words[1], name, flags) || !name.is("allow")) {
        return bad_argument("the only option is allow=");
      }
      size_t start = 0;
      for(size_t i = 0; i <= flags.length; i++) {
        if(i == flags.length || flags.text[i] == ',') {
          Word flag = {flags.text + start, i - start};
          if(flag.is("unregistered")) allow_unregistered = true;
          else if(flag.is("undetected")) allow_undetected = true;
          else if(flag.is("discrepancies")) allow_discrepancies = true;
          else if(flag.is("none")) allow_none = true;
          else return bad_argument("allow= takes unregistered, undetected, discrepancies and none");
          start = i + 1;
        }
      }
    }
    if(!status.ok() || !apply) {
      return status;
    }

    // Create each registered module, giving each Big Motor's encoder a state machine of its own
    unsigned encoder_index = 0;
    for(unsigned i = 0; i < SLOT_COUNT; i++) {
      if(configs[i].type != ModuleConfig::NONE) {
        handlers[i] = create_handler(configs[i], encoder_index);
        if(configs[i].type == ModuleConfig::BIG_MOTOR) {
          encoder_index++;
        }
        yukon.register_with_slot(handlers[i]->module(), i + 1);
      }
    }

    YukonError error = yukon.verify_and_initialise(SlotList(allow_unregistered), SlotList(allow_undetected),
                                                   SlotList(allow_discrepancies), allow_none);
    if(error != YukonError::NONE) {
      delete_handlers();
      return library_error(error);
    }

    for(ModuleHandler* handler : handlers) {
      if(handler != nullptr) {
        handler->initialised();
      }
    }
    state = State::READY;
    return Status{};
  }

  Status Session::command_read(const Word* words, size_t count, char* values, size_t size) {
    Status status = expect_words(count, 2, MAX_WORDS);
    for(size_t i = 1; i < count && status.ok(); i++) {
      ReadingName reading;
      Value value;
      if(!parse_reading(words[i], reading)) {
        status = bad_argument("no such reading");
      }
      if(status.ok()) status = read_value(reading, value);
      if(status.ok()) {
        char text[24];
        value.write(text, sizeof(text));
        append_value(values, size, text);
      }
    }
    if(!status.ok()) {
      values[0] = '\0';
    }
    return status;
  }

  Status Session::command_stream(const Word* words, size_t count, bool apply) {
    Status status = expect_words(count, 2, 2 + MAX_STREAM_READINGS);
    int32_t hz = 0;
    if(status.ok() && (!parse_int(words[1], hz) || hz < 0 || hz > (int32_t)MAX_STREAM_HZ)) {
      status = bad_argument("give a rate from 1 to 200 Hz, or 0 to stop");
    }
    if(status.ok() && (hz == 0) != (count == 2)) {
      status = bad_argument("give readings to stream, or 0 alone to stop");
    }
    if(!status.ok()) {
      return status;
    }

    // Check each reading by taking it once, and keep a copy of its name
    StreamReading readings[MAX_STREAM_READINGS];
    for(size_t i = 2; i < count; i++) {
      ReadingName reading;
      Value value;
      if(!parse_reading(words[i], reading) || reading.name.length >= sizeof(readings[0].name)) {
        return bad_argument("no such reading");
      }
      status = read_value(reading, value);
      if(!status.ok()) {
        return status;
      }
      StreamReading& kept = readings[i - 2];
      kept.slot = reading.slot;
      kept.channel = reading.channel;
      memcpy(kept.name, reading.name.text, reading.name.length);
      kept.name[reading.name.length] = '\0';
    }

    if(apply) {
      memcpy(stream_readings, readings, sizeof(readings));
      stream_count = count - 2;
      stream_hz = (unsigned)hz;
      next_sample_us = time_us_32();
    }
    return Status{};
  }

  void Session::send_sample() {
    char sample[OUTPUT_LIMIT];
    snprintf(sample, sizeof(sample), "st %lu", (unsigned long)to_ms_since_boot(get_absolute_time()));

    for(size_t i = 0; i < stream_count; i++) {
      const StreamReading& kept = stream_readings[i];
      ReadingName reading;
      reading.slot = kept.slot;
      reading.channel = kept.channel;
      reading.name = Word{kept.name, strlen(kept.name)};

      Value value;
      if(!read_value(reading, value).ok()) {
        stream_hz = 0;                    // The reading has gone, such as after a reset, so the stream stops
        return;
      }
      char text[24];
      value.write(text, sizeof(text));
      append_value(sample, sizeof(sample), text);
    }
    send_sample_line(sample, last_transport);
  }

}
