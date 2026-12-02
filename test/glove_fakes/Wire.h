#pragma once
#include "Arduino.h"
#include <vector>
class FakeWire {
 public:
  void begin(int, int) {}
  void setTimeOut(int) {}
  void beginTransmission(uint8_t) {}
  void write(uint8_t value) { reg = value; }
  int endTransmission(bool = true) { return fail ? 4 : 0; }
  size_t requestFrom(uint8_t, uint8_t size) {
    response.clear();
    if (fail) return 0;
    if (reg == 7) {
      size_t actual = shortRead ? size - 1 : size;
      for (size_t i = 0; i < actual && !fifo.empty(); ++i) {
        response.push_back(fifo.front()); fifo.pop_front();
      }
      registers[6] = uint8_t((registers[6] + size / 6) & 31);
    } else {
      for (uint8_t i = 0; i < size; ++i) response.push_back(registers[uint8_t(reg + i)]);
    }
    return response.size();
  }
  int available() { return int(response.size()); }
  int read() { int value = response.front(); response.pop_front(); return value; }
  void sample(uint32_t red, uint32_t ir) {
    for (uint32_t value : {red, ir}) {
      fifo.push_back(uint8_t(value >> 16)); fifo.push_back(uint8_t(value >> 8));
      fifo.push_back(uint8_t(value));
    }
    registers[4] = (registers[4] + 1) & 31;
  }
  bool fail = false, shortRead = false;
  uint8_t reg = 0, registers[256] = {};
  std::deque<uint8_t> fifo, response;
};
extern FakeWire Wire;
