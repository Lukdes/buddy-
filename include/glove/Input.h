#pragma once
#include "Config.h"

namespace glove {
enum class PressEvent : uint8_t { None, Learning, Ready, Candidate, Canceled, Released, Sos, ContactLost };
inline const char *pressEventName(PressEvent event) {
  switch (event) {
    case PressEvent::Learning: return "learning";
    case PressEvent::Ready: return "ready";
    case PressEvent::Candidate: return "candidate";
    case PressEvent::Canceled: return "canceled";
    case PressEvent::Released: return "released";
    case PressEvent::Sos: return "sos";
    case PressEvent::ContactLost: return "contact_lost";
    default: return "none";
  }
}
struct PressResult {
  bool artifact = false, sos = false;
  PressEvent event = PressEvent::None;
  uint8_t confirmedSamples = 0;
  uint32_t onsetElapsedMs = 0;
  float excursion = 0, threshold = 0, baseline = 0, level = 0;
  float restRange = 0, restSpan = 0, restDrift = 0;
  const char *baselineState = "retained";
};

// Causal onset detection only. Startup quality learning is separate from the
// short noise confirmation; there is no hold timer or plateau requirement.
class PressOnset {
 public:
  void reset() {
    initialized_ = ready_ = releaseTiming_ = qualityPending_ = false;
    quietCount_ = quietIndex_ = recentCount_ = recentIndex_ = confirmed_ = 0;
    state_ = needsRelease_ ? State::Release : State::Rest;
    // Release is still required after firing, even across reset/contact loss.
  }
  PressResult sample(uint32_t now, uint32_t ir, bool contact) {
    PressResult r;
    if (!contact || ir >= 260000) {
      if (initialized_) r.event = PressEvent::ContactLost;
      reset(); return r;
    }
    if (!initialized_) { initialized_ = true; lastAt_ = learningReportAt_ = now; }
    uint32_t dt = elapsed(now, lastAt_); lastAt_ = now;
    if (dt > config::pressMaxGapMs) {
      recentCount_ = recentIndex_ = 0; releaseTiming_ = false;
      if (state_ == State::Candidate) {
        state_ = needsRelease_ ? State::Release : State::Rest; confirmed_ = 0;
        r.event = PressEvent::Canceled; return r;
      }
      if (!ready_) { quietCount_ = quietIndex_ = 0; qualityPending_ = false; }
    }
    recent_[recentIndex_] = ir; recentIndex_ = (recentIndex_ + 1) % recentSamples;
    if (recentCount_ < recentSamples) ++recentCount_;
    float ordered[recentSamples];
    for (uint8_t i = 0; i < recentCount_; ++i) {
      float value = recent_[i]; uint8_t j = i;
      while (j && ordered[j - 1] > value) { ordered[j] = ordered[j - 1]; --j; }
      ordered[j] = value;
    }
    float level = ordered[recentCount_ / 2];
    if (!(recentCount_ % 2)) level = (level + ordered[recentCount_ / 2 - 1]) * .5f;
    r.level = level; r.baseline = baseline_; r.threshold = threshold_;
    r.excursion = ready_ || needsRelease_ ? level - baseline_ : 0;
    if (recentCount_ < recentSamples) return r;
    float deviation = absolute(r.excursion);
    if (state_ == State::Release) {
      float band = absolute(firedExcursion_) * .4f;
      if (band < threshold_ * .4f) band = threshold_ * .4f;
      float projected = firedExcursion_ < 0 ? -r.excursion : r.excursion;
      if (projected <= band) {
        if (!releaseTiming_) { releaseTiming_ = true; releaseAt_ = now; }
        if (elapsed(now, releaseAt_) >= config::pressRearmMs) {
          needsRelease_ = false; reset(); r.event = PressEvent::Released;
        }
      } else releaseTiming_ = false;
      return r;
    }
    if (!ready_) {
      r.baselineState = "collecting";
      // Reject a drifting/nonstationary startup window instead of freezing it
      // as "normal" after an arbitrary elapsed time.
      quiet_[quietIndex_] = ir;
      quietIndex_ = (quietIndex_ + 1) % quietSamples;
      if (quietCount_ < quietSamples) ++quietCount_;
      if (quietCount_ == quietSamples) {
        float mean, range, span, drift, typicalStep;
        quietStats(mean, range, span, drift, typicalStep);
        r.restRange = range; r.restSpan = span; r.restDrift = drift;
        float allowedDrift = range * .5f;
        if (allowedDrift < config::holdNoiseFloor) allowedDrift = config::holdNoiseFloor;
        // A large isolated contact transition can have a small fitted slope
        // after rebounding. Do not learn that transient as ordinary pulse noise.
        float smoothRange = typicalStep * 32;
        if (smoothRange < config::holdNoiseFloor * 4.f) smoothRange = config::holdNoiseFloor * 4.f;
        // This bound is independent of the noise being learned. Otherwise a
        // large movement can enlarge its own acceptance range indefinitely.
        bool movement = range > mean * config::holdBaselineRangeFraction ||
            span > mean * config::holdBaselineSpanFraction;
        bool acceptable = !movement && absolute(drift) <= allowedDrift && range <= smoothRange;
        if (!acceptable) {
          qualityPending_ = false;
          r.baselineState = movement ? "movement" :
              (absolute(drift) > allowedDrift ? "drifting" : "transient");
        } else {
          float centerBand = range * .5f;
          if (centerBand < config::holdNoiseFloor) centerBand = config::holdNoiseFloor;
          if (!qualityPending_ || absolute(mean - qualityMean_) > centerBand) {
            qualityPending_ = true; qualityAt_ = now; qualityMean_ = mean;
          }
          r.baselineState = "settling";
          if (elapsed(now, qualityAt_) >= config::holdBaselineConfirmMs) {
            ready_ = true; baseline_ = mean; quietRange_ = range;
            threshold_ = range * 2.5f;
            if (threshold_ < config::holdNoiseFloor) threshold_ = config::holdNoiseFloor;
            r.event = PressEvent::Ready; r.baselineState = "ready"; r.baseline = baseline_;
            r.excursion = level - baseline_; r.threshold = threshold_;
            return r;
          }
        }
      }
      if (elapsed(now, learningReportAt_) >= 1000) {
        learningReportAt_ = now; r.event = PressEvent::Learning;
      }
      return r;
    }
    if (state_ == State::Rest) {
      if (deviation >= threshold_) {
        // Freeze the pre-press reference on the first qualifying sample.
        state_ = State::Candidate; candidateAt_ = now; confirmed_ = 1;
        needsRelease_ = true; firedExcursion_ = r.excursion;
        direction_ = r.excursion < 0 ? -1 : 1;
        r.confirmedSamples = confirmed_; r.event = PressEvent::Candidate;
      } else baseline_ += (level - baseline_) * .02f;
      return r;
    }
    r.onsetElapsedMs = elapsed(now, candidateAt_);
    if (r.onsetElapsedMs > config::pressConfirmTimeoutMs ||
        direction_ * r.excursion < threshold_ * .6f ||
        direction_ * (float(ir) - baseline_) < threshold_ * .6f) {
      state_ = State::Release; confirmed_ = 0; releaseTiming_ = false;
      r.event = PressEvent::Canceled; return r;
    }
    r.confirmedSamples = ++confirmed_;
    if (confirmed_ >= config::pressOnsetConfirmSamples) {
      state_ = State::Release; needsRelease_ = true; releaseTiming_ = false;
      firedExcursion_ = r.excursion; r.sos = true; r.artifact = true;
      r.event = PressEvent::Sos;
    }
    return r;
  }
 private:
  enum class State : uint8_t { Rest, Candidate, Release };
  static float absolute(float value) { return value < 0 ? -value : value; }
  void quietStats(float &mean, float &range, float &span, float &drift, float &typicalStep) const {
    const float center = (quietSamples - 1) * .5f;
    mean = 0;
    for (uint8_t i = 0; i < quietSamples; ++i) mean += quiet_[i];
    mean /= quietSamples;
    uint32_t rawLow = quiet_[0], rawHigh = quiet_[0];
    for (uint8_t i = 1; i < quietSamples; ++i) {
      if (quiet_[i] < rawLow) rawLow = quiet_[i];
      if (quiet_[i] > rawHigh) rawHigh = quiet_[i];
    }
    span = float(rawHigh - rawLow);
    float covariance = 0, variance = 0;
    for (uint8_t i = 0; i < quietSamples; ++i) {
      float x = i - center;
      covariance += x * (float(quiet_[(quietIndex_ + i) % quietSamples]) - mean);
      variance += x * x;
    }
    float slope = covariance / variance, low = 0, high = 0;
    for (uint8_t i = 0; i < quietSamples; ++i) {
      float residual = float(quiet_[(quietIndex_ + i) % quietSamples]) - mean - slope * (i - center);
      if (!i || residual < low) low = residual;
      if (!i || residual > high) high = residual;
    }
    range = high - low; drift = slope * (quietSamples - 1);
    float steps[quietSamples - 1];
    for (uint8_t i = 1; i < quietSamples; ++i) {
      float step = absolute(float(quiet_[(quietIndex_ + i) % quietSamples]) -
          float(quiet_[(quietIndex_ + i - 1) % quietSamples]));
      uint8_t j = i - 1;
      while (j && steps[j - 1] > step) { steps[j] = steps[j - 1]; --j; }
      steps[j] = step;
    }
    typicalStep = steps[(quietSamples - 1) / 2];
  }
  static constexpr uint8_t quietSamples = 50, recentSamples = 3;
  State state_ = State::Rest;
  bool initialized_ = false, ready_ = false, needsRelease_ = false;
  bool releaseTiming_ = false, qualityPending_ = false;
  float baseline_ = 0, quietRange_ = 0, threshold_ = 0, firedExcursion_ = 0, qualityMean_ = 0;
  int direction_ = 1;
  uint32_t quiet_[quietSamples] = {}, recent_[recentSamples] = {};
  uint8_t quietCount_ = 0, quietIndex_ = 0, recentCount_ = 0, recentIndex_ = 0, confirmed_ = 0;
  uint32_t lastAt_ = 0, learningReportAt_ = 0, qualityAt_ = 0, releaseAt_ = 0, candidateAt_ = 0;
};

class SosButton {
 public:
  bool update(uint32_t now, bool down) {
    if (down != raw_) { raw_ = down; changedAt_ = now; }
    if (elapsed(now, changedAt_) >= config::buttonDebounceMs && stable_ != raw_) {
      stable_ = raw_; pressedAt_ = now; emitted_ = false;
    }
    if (stable_ && !emitted_ && elapsed(now, pressedAt_) >= config::buttonHoldMs) {
      emitted_ = true;
      return true;
    }
    return false;
  }
 private:
  bool raw_ = false, stable_ = false, emitted_ = false;
  uint32_t changedAt_ = 0, pressedAt_ = 0;
};
} // namespace glove
