// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

// Floats as text the way MicroPython prints them, so the C++ library's messages and readings show
// the same numbers as the Python library's. Pass c_str() to a printf %s, such as
// printf("Vin = %s V", FloatRepr(voltage).c_str()).

#pragma once

namespace pimoroni {

  class FloatRepr {
  private:
    char text[24];

  public:
    // Construct the text of value. It is the shortest that reads back as the same float, such as
    // "4.8" or "20.0", in exponent form only below 0.0001 or from 1e16 up.
    explicit FloatRepr(float value);

    const char* c_str() const { return text; }
  };

}
