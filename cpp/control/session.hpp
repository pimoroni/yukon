// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// The protocol session, which runs on core 0 and is the only code that touches the Yukon. It
// carries out each line from the computer, and between lines it monitors the board, runs the
// failsafe and sends stream samples. docs/yukon_control.md describes the commands and states.

#pragma once

#include "yukon.hpp"
#include "handlers.hpp"
#include "link.hpp"

namespace yukon_control {

  constexpr const char* PROTOCOL_VERSION = "1.0";
  constexpr const char* FIRMWARE_VERSION = "0.1.0";

  class Session {
  public:
    enum class State { IDLE, READY, RUNNING };

    static constexpr uint32_t DEFAULT_FAILSAFE_MS = 500;
    static constexpr uint32_t MIN_FAILSAFE_MS = 50;
    static constexpr uint32_t MAX_FAILSAFE_MS = 10000;
    static constexpr unsigned MAX_STREAM_HZ = 200;
    static constexpr size_t MAX_STREAM_READINGS = 12;
    static constexpr size_t MAX_COMMANDS = 16;      // The most commands a batch can hold
    static constexpr size_t MAX_WORDS = 16;         // The most words a command can hold

  private:
    // A reading a stream samples, kept with a copy of its name, since a line's text is not kept
    struct StreamReading {
      unsigned slot;
      unsigned channel;
      char name[12];
    };

    pimoroni::Yukon& yukon;
    State state = State::IDLE;

    ModuleConfig configs[SLOT_COUNT];
    ModuleHandler* handlers[SLOT_COUNT] = {};

    uint32_t failsafe_ms = DEFAULT_FAILSAFE_MS;
    uint32_t last_line_us = 0;
    bool boot_was_pressed = false;

    Transport last_transport = Transport::USB;      // Where the latest line came from, which gets events and samples
    uint32_t pending_baud = 0;                      // A UART baud rate to change to once the reply is queued, or 0

    unsigned stream_hz = 0;                         // 0 when no stream is running
    uint32_t next_sample_us = 0;
    StreamReading stream_readings[MAX_STREAM_READINGS];
    size_t stream_count = 0;

  public:
    explicit Session(pimoroni::Yukon& yukon) : yukon(yukon) {}

    // Carry out a line from the computer and send its reply
    void handle(const Line& line);

    // Monitor the board, check the failsafe and the boot button, and send any stream sample due.
    // Call between lines, as often as possible.
    void poll();

  private:
    Status run(const Word* words, size_t count, bool apply, bool in_batch, char* values, size_t size);
    Status library_error(pimoroni::YukonError error);

    // Stop every module, turn the main output off and return to ready, telling the computer why
    void shut_down(const char* event);
    void delete_handlers();

    // Check the state allows a command, which allows the states from minimum upwards
    Status require(State minimum);
    Status read_value(const ReadingName& reading, Value& value);
    ModuleHandler* handler_for(unsigned slot);

    Status command_detect(const Word* words, size_t count, char* values, size_t size);
    Status command_reg(const Word* words, size_t count, bool apply);
    Status command_init(const Word* words, size_t count, bool apply);
    Status command_read(const Word* words, size_t count, char* values, size_t size);
    Status command_stream(const Word* words, size_t count, bool apply);
    void send_sample();
  };

}
