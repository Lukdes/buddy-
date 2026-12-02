#pragma once
#include "Wire.h"
#define I2C_SPEED_STANDARD 100000
class MAX30105 {
 public:
  bool begin(FakeWire &, int) { return true; }
  void shutDown() { paused_ = true; }
  void wakeUp() { paused_ = false; }
  void setup(int amplitude, int averaging, int mode, int rate, int width, int range) {
    configuredCorrectly = amplitude == 60 && averaging == 4 && mode == 2 &&
        rate == 100 && width == 411 && range == 4096;
    Wire.registers[9] = 3; Wire.registers[12] = Wire.registers[13] = uint8_t(amplitude);
  }
  void clearFIFO() {
    Wire.fifo.clear(); Wire.registers[4] = Wire.registers[5] = Wire.registers[6] = 0;
    // Reproduce the bench failure if pointer writes race ongoing conversion.
    if (!paused_) Wire.registers[5] = 1;
  }
  static bool configuredCorrectly;
 private:
  bool paused_ = false;
};
