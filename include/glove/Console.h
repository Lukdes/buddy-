#pragma once
#include <Arduino.h>
#include <stdarg.h>
#include <stdio.h>

namespace glove {
// Detailed output is opt-in. Retain the latest fault for a later debug request.
class Diagnostics {
 public:
  bool enabled = false;
  char lastError[160] = {};
  template<typename... Args> void printf(const char *format, Args... args) {
    if (enabled) Serial.printf(format, args...);
  }
  void println(const char *text) { if (enabled) Serial.println(text); }
  void print(const char *text) { if (enabled) Serial.print(text); }
  void error(const char *format, ...) {
    va_list args; va_start(args, format);
    vsnprintf(lastError, sizeof(lastError), format, args); va_end(args);
    if (enabled) Serial.println(lastError);
  }
};
inline Diagnostics &diagnostics() { static Diagnostics value; return value; }
} // namespace glove
