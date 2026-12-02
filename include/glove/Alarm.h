#pragma once
#include <cmath>
#include "Config.h"

namespace glove {
enum class OxygenState : uint8_t { Unknown, Normal, Low };

// Feed only new estimator outputs, never repeated loop iterations of one estimate.
class OxygenDetector {
 public:
  OxygenState state() const { return state_; }
  bool setThreshold(float value) {
    if (!std::isfinite(value) || value <= 0 || value > 100) return false;
    threshold_ = value;
    invalidate();
    return true;
  }
  float threshold() const { return threshold_; }
  void invalidate() { state_ = OxygenState::Unknown; below_ = above_ = 0; }
  OxygenState estimate(bool valid, float value) {
    if (!valid || !std::isfinite(value) || value <= 0 || value > 100) {
      invalidate();
      return state_;
    }
    if (value < threshold_) {
      above_ = 0;
      if (below_ < config::confirmEstimates) ++below_;
      if (below_ == config::confirmEstimates) state_ = OxygenState::Low;
    } else {
      below_ = 0;
      if (above_ < config::confirmEstimates) ++above_;
      if (above_ == config::confirmEstimates) state_ = OxygenState::Normal;
    }
    return state_;
  }
 private:
  float threshold_ = config::oxygenThreshold;
  OxygenState state_ = OxygenState::Unknown;
  uint8_t below_ = 0, above_ = 0;
};

// Keep existing diagnostic numbers; retired codes 3/5 no longer sound faults.
enum class Sound : uint8_t { Silent = 0, Sent = 1, Acknowledged = 2, WeakLink = 4,
                             LowOxygen = 6, ManualSos = 7 };

class Buzzer {
 public:
  void manual(uint32_t now, uint32_t event) {
    if (!event || event == manualEvent_) return;
    manualEvent_ = event;
    manualAt_ = now;
    manualActive_ = true;
  }
  void cancelManual(uint32_t event) {
    if (event == manualEvent_) manualActive_ = false;
  }
  void resetPeer() {
    manualEvent_ = lowEvent_ = 0;
    manualActive_ = lowActive_ = false;
  }
  void low(uint32_t now, bool freshLow, uint32_t event) {
    if (!freshLow || !event) { lowActive_ = false; return; }
    // Stale data silences output but must not turn the next fresh status/retry
    // for this event into a new six-second pulse. Preserve the cycle's phase.
    if (lowEvent_ != event) lowAt_ = now;
    lowEvent_ = event;
    lowActive_ = true;
  }
  void cue(uint32_t now, Sound sound) {
    if (sound == Sound::Sent || sound == Sound::Acknowledged) {
      cueAt_ = now;
      cue_ = sound;
    }
  }
  // Only calibrated weak-link observations can create a separation reminder.
  // Missing readings, lost links and failed delivery have no audible pattern.
  void separation(uint32_t now, bool weak) {
    Sound next = weak ? Sound::WeakLink : Sound::Silent;
    if (next != technical_) {
      technical_ = next;
      technicalAt_ = now;
    }
  }
  Sound sound(uint32_t now) const {
    if (manualActive_ && elapsed(now, manualAt_) < config::buzzMs)
      return Sound::ManualSos;
    if (lowActive_) return Sound::LowOxygen;
    if (cue_ != Sound::Silent && elapsed(now, cueAt_) < 350) return cue_;
    if (technical_ != Sound::Silent) return technical_;
    return Sound::Silent;
  }
  bool on(uint32_t now) const {
    Sound current = sound(now);
    if (current == Sound::ManualSos) return true;
    if (current == Sound::LowOxygen)
      return elapsed(now, lowAt_) % (config::buzzMs + config::lowRestMs) < config::buzzMs;
    if (current == Sound::WeakLink) {
      uint32_t phase = elapsed(now, technicalAt_) % config::reminderCooldownMs;
      return phase < 2400 && (phase % 800 < 100 ||
          (phase % 800 >= 200 && phase % 800 < 300)); // Two shorts, three times.
    }
    if (current == Sound::Sent) {
      uint32_t phase = elapsed(now, cueAt_);
      return phase < 50 || (phase >= 150 && phase < 200);
    }
    return current == Sound::Acknowledged && elapsed(now, cueAt_) < 150;
  }
 private:
  uint32_t manualEvent_ = 0, lowEvent_ = 0;
  uint32_t manualAt_ = 0, lowAt_ = 0, technicalAt_ = 0, cueAt_ = 0;
  bool manualActive_ = false, lowActive_ = false;
  Sound technical_ = Sound::Silent, cue_ = Sound::Silent;
};
} // namespace glove
