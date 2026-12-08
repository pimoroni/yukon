// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include <cmath>
#include <cstdint>
#include <cstring>
#include "float_repr.hpp"

namespace pimoroni {

  namespace {
    // A float needs at most 9 significant digits to read back exactly
    constexpr int MAX_DIGITS = 9;

    // Positional layout covers decimal exponents from -4 up to this, exclusive
    constexpr int POSITIONAL_EXPONENT_LIMIT = 16;

    // Powers of ten that a double holds exactly, so scaling by one is a single rounding
    constexpr double POW10[] = {
      1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11,
      1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22
    };
    constexpr int MAX_EXACT_POW10 = 22;

    // Multiply value by ten to the power of exponent
    double scale(double value, int exponent) {
      while(exponent > MAX_EXACT_POW10) {
        value *= POW10[MAX_EXACT_POW10];
        exponent -= MAX_EXACT_POW10;
      }
      while(exponent < -MAX_EXACT_POW10) {
        value /= POW10[MAX_EXACT_POW10];
        exponent += MAX_EXACT_POW10;
      }
      return exponent >= 0 ? value * POW10[exponent] : value / POW10[-exponent];
    }
  }

  FloatRepr::FloatRepr(float value) {
    if(std::isnan(value)) {
      strcpy(text, "nan");
      return;
    }
    if(std::isinf(value)) {
      strcpy(text, value < 0.0f ? "-inf" : "inf");
      return;
    }
    if(value == 0.0f) {
      strcpy(text, std::signbit(value) ? "-0.0" : "0.0");
      return;
    }

    bool negative = value < 0.0f;
    double magnitude = fabs((double)value);

    // Calculate the decimal exponent, so magnitude is at least 10^exponent and below 10^(exponent + 1)
    int exponent = (int)floor(log10(magnitude));
    if(scale(magnitude, -exponent) >= 10.0) {
      exponent++;
    }
    else if(scale(magnitude, -exponent) < 1.0) {
      exponent--;
    }

    // Find the fewest significant digits that read back as the same float
    uint32_t digits_value = 0;
    int digits = 1;
    int digits_exponent = exponent;
    for(; digits <= MAX_DIGITS; digits++) {
      digits_exponent = exponent;
      // Round half to even, as Python does for an exact tie
      digits_value = (uint32_t)nearbyint(scale(magnitude, digits - 1 - digits_exponent));

      // Rounding can carry into an extra digit, such as 9.99 to 10.0
      if(digits_value >= (uint32_t)POW10[digits]) {
        digits_value /= 10;
        digits_exponent++;
      }

      if((float)scale((double)digits_value, digits_exponent - (digits - 1)) == fabsf(value)) {
        break;
      }
    }
    if(digits > MAX_DIGITS) {
      digits = MAX_DIGITS;
    }
    exponent = digits_exponent;

    // Write the digits out, then drop trailing zeros, keeping at least one digit
    char mantissa[MAX_DIGITS + 1];
    for(int i = digits - 1; i >= 0; i--) {
      mantissa[i] = (char)('0' + digits_value % 10);
      digits_value /= 10;
    }
    int count = digits;
    while(count > 1 && mantissa[count - 1] == '0') {
      count--;
    }

    char* write = text;
    if(negative) {
      *write++ = '-';
    }

    if(exponent < -4 || exponent >= POSITIONAL_EXPONENT_LIMIT) {
      // Exponent form, such as "1e-05" or "1.5e+20"
      *write++ = mantissa[0];
      if(count > 1) {
        *write++ = '.';
        memcpy(write, mantissa + 1, count - 1);
        write += count - 1;
      }
      *write++ = 'e';
      *write++ = exponent < 0 ? '-' : '+';
      int size = abs(exponent);
      if(size >= 100) {
        *write++ = (char)('0' + size / 100);
      }
      *write++ = (char)('0' + (size / 10) % 10);
      *write++ = (char)('0' + size % 10);
    }
    else if(exponent < 0) {
      // A fraction below one, such as "0.00123"
      *write++ = '0';
      *write++ = '.';
      for(int zero = 0; zero < -exponent - 1; zero++) {
        *write++ = '0';
      }
      memcpy(write, mantissa, count);
      write += count;
    }
    else {
      // The whole part, padded with zeros where the digits run out, then the fraction or ".0"
      int whole = exponent + 1;
      for(int i = 0; i < whole; i++) {
        *write++ = i < count ? mantissa[i] : '0';
      }
      *write++ = '.';
      if(count > whole) {
        memcpy(write, mantissa + whole, count - whole);
        write += count - whole;
      }
      else {
        *write++ = '0';
      }
    }
    *write = '\0';
  }

}
