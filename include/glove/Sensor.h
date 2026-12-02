#pragma once
#include <Arduino.h>
#include <MAX30105.h>
#include "Input.h"

namespace glove {
struct Reading {
  bool online = false, contact = false, oxygenValid = false, heartValid = false;
  float oxygen = 0, bpm = 0;
  uint32_t infrared = 0, red = 0, sampleAt = 0, estimateAt = 0;
};

class Sensor {
 public:
  void begin(uint8_t sda, uint8_t scl);
  void tick(uint32_t now);
  const Reading &reading() const { return reading_; }
  bool takeEstimate() { bool value = newEstimate_; newEstimate_ = false; return value; }
  bool takeManualGesture() { bool value = gestureSos_; gestureSos_ = false; return value; }
  void resetGesture() { press_.reset(); gestureSos_ = false; }
  bool rawOutput = false;
 private:
  bool readRegisters(uint8_t reg, uint8_t *data, size_t size);
  void invalidate();
  void disconnected(uint32_t now, const char *error);
  bool initialize(uint32_t now);
  void sample(uint32_t now, uint32_t sampleTime, uint32_t red, uint32_t ir);
  MAX30105 sensor_;
  Reading reading_;
  PressOnset press_;
  uint32_t ir_[100] = {}, red_[100] = {};
  uint16_t count_ = 0;
  bool newEstimate_ = false, gestureSos_ = false, suppress_ = false;
  uint32_t nextInit_ = 0, suppressedAt_ = 0, lastCheck_ = 0, lastHealth_ = 0;
};
} // namespace glove
