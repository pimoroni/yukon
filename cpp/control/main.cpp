// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// The Yukon Control firmware, which turns Yukon into a peripheral that a Raspberry Pi or a computer
// drives with text commands over USB. Core 1 runs the link to the computer, and core 0 runs the
// session, which owns the Yukon and keeps its monitoring running between commands.

#include "pico/stdlib.h"
#include "yukon.hpp"
#include "link.hpp"
#include "session.hpp"

using namespace pimoroni;
using namespace yukon_control;

Yukon yukon;
Session session(yukon);

int main() {
  start_link();
  yukon.init();

  Line line;
  while(true) {
    while(next_line(line)) {
      session.handle(line);
    }
    session.poll();
  }
}
