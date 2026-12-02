#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <deque>
#include <string>
#define IRAM_ATTR
#define LOW 0
#define HIGH 1
#define OUTPUT 1
#define INPUT 0
#define INPUT_PULLUP 2
#define RISING 3
extern uint32_t fakeNow;
extern int fakePins[40];
extern void (*fakeInterrupt)();
inline uint32_t millis() { return fakeNow; }
inline void delay(uint32_t ms) { fakeNow += ms; }
inline void digitalWrite(uint8_t pin, int value) { fakePins[pin] = value; }
inline int digitalRead(uint8_t pin) { return fakePins[pin]; }
inline void pinMode(uint8_t pin, int mode) { if (mode == INPUT_PULLUP) fakePins[pin] = HIGH; }
inline int digitalPinToInterrupt(int pin) { return pin; }
inline void detachInterrupt(int) { fakeInterrupt = nullptr; }
inline void attachInterrupt(int, void (*callback)(), int) { fakeInterrupt = callback; }
inline void noInterrupts() {}
inline void interrupts() {}
class FakeSerial {
 public:
  void begin(int) {}
  size_t available() { return input.size(); }
  int read() { int c = input.front(); input.pop_front(); return c; }
  void print(const char *text) { output += text; }
  void println(const char *text) { output += text; output += '\n'; }
  template<typename... T> void printf(const char *format, T... values) {
    char line[1024]; snprintf(line, sizeof(line), format, values...); output += line;
  }
  void command(const std::string &text) { for (char c : text + "\n") input.push_back(c); }
  std::deque<char> input;
  std::string output;
};
extern FakeSerial Serial;
