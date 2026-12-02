#include "glove/Sensor.h"
#include "glove/Console.h"
#include "glove/HeartQuality.h"
#if defined(BUDDY_GLOVE_ORIGINAL_HR) && defined(BUDDY_GLOVE_HR_QUALITY_GATE)
#error Select either original BPM or the optional HR quality gate, not both.
#endif
#include <Wire.h>
#include <spo2_algorithm.h>

namespace glove {
namespace {
constexpr uint8_t address = 0x57;
constexpr uint32_t retryMs = 3000;
}

void Sensor::begin(uint8_t sda, uint8_t scl) {
  Wire.begin(sda, scl);
  Wire.setTimeOut(10);
  nextInit_ = millis();
}

bool Sensor::readRegisters(uint8_t reg, uint8_t *data, size_t size) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(address, uint8_t(size)) != size) {
    while (Wire.available()) Wire.read();
    return false;
  }
  for (size_t i = 0; i < size; ++i) data[i] = Wire.read();
  return true;
}

void Sensor::invalidate() {
  count_ = 0;
  reading_.oxygenValid = reading_.heartValid = false;
  newEstimate_ = false;
}

void Sensor::disconnected(uint32_t now, const char *error) {
  diagnostics().error("SENSOR_UNAVAILABLE %s\n", error);
  reading_.online = reading_.contact = false;
  invalidate();
  press_.reset();
  nextInit_ = now + retryMs;
}

bool Sensor::initialize(uint32_t now) {
  uint8_t id = 0;
  if (!readRegisters(0xff, &id, 1) || id != 0x15 ||
      !sensor_.begin(Wire, I2C_SPEED_STANDARD)) {
    nextInit_ = now + retryMs;
    diagnostics().error("SENSOR_UNAVAILABLE initialization; radio and SOS remain active");
    return false;
  }
  // Same settings as sender.cpp: 100 / 4 = 25 matched red/IR pairs per second.
  sensor_.setup(60, 4, 2, 100, 411, 4096);
  uint8_t mode = 0, amplitudes[2] = {};
  if (!readRegisters(0x09, &mode, 1) || (mode & 7) != 3 ||
      !readRegisters(0x0c, amplitudes, 2) || amplitudes[0] != 60 || amplitudes[1] != 60) {
    disconnected(now, "configuration readback failed");
    return false;
  }
  // Stop conversions while resetting all three pointers so the reset cannot
  // race a sample arriving between the individual I2C register writes.
  sensor_.shutDown();
  sensor_.clearFIFO();
  sensor_.wakeUp();
  invalidate(); press_.reset();
  reading_.online = true;
  reading_.sampleAt = lastHealth_ = now;
  diagnostics().println("SENSOR_ONLINE 25 pairs/s; estimates experimental");
  return true;
}

void Sensor::sample(uint32_t now, uint32_t sampleTime, uint32_t red, uint32_t ir) {
  reading_.red = red; reading_.infrared = ir; reading_.sampleAt = now;
  reading_.contact = ir >= 50000 && ir < 260000;
  if (rawOutput)
    Serial.printf("RAW fetched_ms=%lu approximate_sample_ms=%lu red=%lu ir=%lu\n",
        (unsigned long)now, (unsigned long)sampleTime, (unsigned long)red, (unsigned long)ir);
  PressResult press = press_.sample(sampleTime, ir, reading_.contact);
  if (press.event != PressEvent::None &&
      (rawOutput || diagnostics().enabled || press.event != PressEvent::ContactLost))
    Serial.printf("PRESS event=%s confirm_samples=%u required_samples=%u onset_elapsed_ms=%lu excursion=%.0f threshold=%.0f baseline=%.0f level=%.0f baseline_state=%s rest_range=%.0f rest_span=%.0f rest_drift=%.0f approximate_sample_ms=%lu\n",
        pressEventName(press.event), unsigned(press.confirmedSamples), unsigned(config::pressOnsetConfirmSamples),
        (unsigned long)press.onsetElapsedMs, press.excursion, press.threshold, press.baseline, press.level,
        press.baselineState, press.restRange, press.restSpan, press.restDrift, (unsigned long)sampleTime);
  if (press.sos) gestureSos_ = true;
  if (press.artifact) { suppress_ = true; suppressedAt_ = now; invalidate(); }
  if (suppress_ && elapsed(now, suppressedAt_) >= 1200) suppress_ = false;
  if (!reading_.contact || suppress_ || red == 0 || red >= 260000) {
    invalidate();
    return;
  }
  ir_[count_] = ir; red_[count_] = red; ++count_;
  if (count_ != 100) return;
  int32_t oxygen = 0, bpm = 0;
  int8_t oxygenValid = 0, heartValid = 0;
  maxim_heart_rate_and_oxygen_saturation(ir_, 100, red_, &oxygen, &oxygenValid, &bpm, &heartValid);
  reading_.oxygen = oxygen;
  reading_.bpm = bpm;
  reading_.oxygenValid = oxygenValid && oxygen > 0 && oxygen <= 100;
  bool candidateValid = heartValid && bpm >= 30 && bpm <= 220;
  HeartQuality quality = candidateValid ? heartQuality(ir_, 100, float(bpm)) : HeartQuality{};
  reading_.heartValid = candidateValid && (!config::heartQualityGate || quality.valid);
  const char *decision = !candidateValid ? "library_invalid" :
      (config::heartQualityGate ? heartDecisionName(quality.decision) : "original_hr_bypass");
  if (rawOutput || diagnostics().enabled)
    Serial.printf("HR_QUALITY candidate_bpm=%ld library_valid=%u accepted=%u correlation=%.3f period_samples=%.2f rms=%.1f reason=%s\n",
        (long)bpm, unsigned(candidateValid), unsigned(reading_.heartValid),
        quality.correlation, quality.period, quality.rms,
        decision);
  reading_.estimateAt = sampleTime; // Approximate FIFO time, not the later fetch time.
  newEstimate_ = true;
  memmove(ir_, ir_ + 25, 75 * sizeof(uint32_t));
  memmove(red_, red_ + 25, 75 * sizeof(uint32_t));
  count_ = 75;
}

void Sensor::tick(uint32_t now) {
  if (!reading_.online) {
    if (due(now, nextInit_)) initialize(now);
    return;
  }
  if (elapsed(now, reading_.sampleAt) > 500) {
    disconnected(now, "no FIFO samples for 500 ms");
    return;
  }
  if (elapsed(now, lastCheck_) < 10) return;
  lastCheck_ = now;
  if (elapsed(now, lastHealth_) >= 1000) {
    uint8_t id = 0;
    if (!readRegisters(0xff, &id, 1) || id != 0x15) {
      disconnected(now, "I2C health check failed"); return;
    }
    lastHealth_ = now;
  }
  uint8_t pointers[3]; // Write pointer, overflow counter, read pointer.
  if (!readRegisters(0x04, pointers, 3)) {
    disconnected(now, "I2C FIFO pointer read failed"); return;
  }
  if (pointers[1]) {
    diagnostics().printf("SENSOR_FIFO_DIAGNOSTIC write=%u overflow=%u read=%u\n",
        unsigned(pointers[0]), unsigned(pointers[1]), unsigned(pointers[2]));
    disconnected(now, "FIFO overflow; window discarded"); return;
  }
  uint8_t available = (pointers[0] - pointers[2]) & 31;
  if (available > 12) {
    disconnected(now, "FIFO backlog over 480 ms; window discarded"); return;
  }
  // Bounded transactions let radio IRQ handling and buzzer deadlines run often.
  uint8_t pairs = available > 8 ? 8 : available;
  uint8_t bytes[48];
  if (pairs && !readRegisters(0x07, bytes, pairs * 6)) {
    disconnected(now, "I2C FIFO data read failed; partial window discarded"); return;
  }
  for (uint8_t i = 0; i < pairs; ++i) {
    const uint8_t *p = bytes + i * 6;
    uint32_t red = ((uint32_t(p[0]) << 16) | (uint32_t(p[1]) << 8) | p[2]) & 0x3ffff;
    uint32_t ir = ((uint32_t(p[3]) << 16) | (uint32_t(p[4]) << 8) | p[5]) & 0x3ffff;
    sample(now, now - uint32_t(available - i - 1) * 40, red, ir);
  }
}
} // namespace glove
