#pragma once
#include "Arduino.h"
#define MSBFIRST 1
#define SPI_MODE0 0
extern uint8_t fakeRegisters[128];
struct SPISettings { SPISettings(int, int, int) {} };
class FakeSpi {
 public:
  void begin(int, int, int, int) {}
  void beginTransaction(SPISettings) { address_ = -1; }
  void endTransaction() {}
  uint8_t transfer(uint8_t value) {
    if (address_ < 0) { address_ = value; return 0; }
    uint8_t reg = uint8_t(address_) & 0x7f;
    if (address_ & 0x80) {
      if (reg == 0x12) fakeRegisters[reg] &= ~value;
      else fakeRegisters[reg] = value;
      return 0;
    }
    return fakeRegisters[reg];
  }
 private:
  int address_ = -1;
};
extern FakeSpi SPI;
