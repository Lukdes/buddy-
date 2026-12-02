#pragma once
#include <algorithm>
#include "Config.h"

namespace glove {
class LinkQuality {
 public:
  enum class Calibration : uint8_t { None, Near, Limit };
  void calibrate(uint32_t now, Calibration kind) {
    collecting_ = kind; calibrationAt_ = now; count_ = 0;
    failed_ = limitRejected_ = false;
    weak_ = false; bad_ = good_ = 0;
    if (kind == Calibration::Near) { calibrated_ = false; filtered_ = false; }
  }
  void packet(uint32_t now, int rssi, float snr) {
    if (!filtered_) { filteredRssi_ = float(rssi); filteredSnr_ = snr; filtered_ = true; }
    else {
      filteredRssi_ += 0.2f * (rssi - filteredRssi_);
      filteredSnr_ += 0.2f * (snr - filteredSnr_);
    }
    if (collecting_ != Calibration::None && count_ < 64) samples_[count_++] = rssi;
    tick(now);
    if (!calibrated_ || collecting_ != Calibration::None) return;
    if (filteredRssi_ < limit_ || filteredSnr_ < 0) {
      good_ = 0;
      if (bad_ < config::weakConfirmPackets) ++bad_;
      if (bad_ == config::weakConfirmPackets) weak_ = true;
    } else if (filteredRssi_ >= limit_ + config::weakHysteresisDb && filteredSnr_ >= 2) {
      bad_ = 0;
      if (good_ < config::weakConfirmPackets) ++good_;
      if (good_ == config::weakConfirmPackets) weak_ = false;
    } else bad_ = good_ = 0;
  }
  void tick(uint32_t now) {
    if (collecting_ == Calibration::None || elapsed(now, calibrationAt_) < config::calibrationMs)
      return;
    if (count_ >= config::calibrationMinPackets) {
      std::sort(samples_, samples_ + count_);
      float median = float(samples_[count_ / 2]);
      if (collecting_ == Calibration::Near) {
        baseline_ = median; limit_ = baseline_ - config::weakDropDb; calibrated_ = true;
      } else if (calibrated_) {
        // An observed limit stronger than the nearby baseline is inconclusive.
        if (median < baseline_ - config::weakHysteresisDb) limit_ = median;
        else limitRejected_ = true;
      }
    } else failed_ = true;
    collecting_ = Calibration::None;
  }
  bool weak() const { return calibrated_ && weak_; }
  bool calibrated() const { return calibrated_; }
  bool failed() const { return failed_; }
  bool limitRejected() const { return limitRejected_; }
  Calibration collecting() const { return collecting_; }
  float baseline() const { return baseline_; }
  float limit() const { return limit_; }
  float rssi() const { return filteredRssi_; }
  float snr() const { return filteredSnr_; }
 private:
  bool calibrated_ = false, filtered_ = false, weak_ = false;
  bool failed_ = false, limitRejected_ = false;
  Calibration collecting_ = Calibration::None;
  uint32_t calibrationAt_ = 0;
  int samples_[64] = {};
  uint8_t count_ = 0, bad_ = 0, good_ = 0;
  float baseline_ = 0, limit_ = 0, filteredRssi_ = 0, filteredSnr_ = 0;
};
} // namespace glove
