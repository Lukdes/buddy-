#pragma once
#include <cmath>
#include <stddef.h>
#include <stdint.h>

namespace glove {
enum class HeartDecision { InvalidInput, WeakSignal, NoRepetition, PeriodMismatch, Accepted };
inline const char *heartDecisionName(HeartDecision decision) {
  switch (decision) {
    case HeartDecision::WeakSignal: return "weak_signal";
    case HeartDecision::NoRepetition: return "no_repetition";
    case HeartDecision::PeriodMismatch: return "period_mismatch";
    case HeartDecision::Accepted: return "accepted";
    default: return "invalid_input";
  }
}
struct HeartQuality {
  bool valid = false;
  float correlation = 0;
  float period = 0;
  float rms = 0;
  HeartDecision decision = HeartDecision::InvalidInput;
};

// Validate the existing Maxim HR candidate against repetition in the original
// 100-pair IR window. All preprocessing is on copies; raw samples and SpO2 stay
// unchanged. These thresholds are prototype quality gates, not clinical limits.
inline HeartQuality heartQuality(const uint32_t *ir, size_t count, float bpm) {
  HeartQuality result;
  if (!ir || count != 100 || !std::isfinite(bpm) || bpm < 30 || bpm > 220) return result;
  float centered[100], filtered[100];
  float sum = 0, xy = 0, xx = 0;
  for (size_t i = 0; i < count; ++i) {
    float x = float(i) - 49.5f;
    float y = float(ir[i]) - float(ir[0]);
    sum += y; xy += x * y; xx += x * x;
    centered[i] = y;
  }
  float mean = sum / 100, slope = xy / xx;
  for (size_t i = 0; i < count; ++i)
    centered[i] -= mean + slope * (float(i) - 49.5f);
  float energy = 0;
  for (size_t i = 0; i < count; ++i) {
    filtered[i] = (centered[i ? i - 1 : i] + 2 * centered[i] +
        centered[i + 1 < count ? i + 1 : i]) / 4;
    energy += filtered[i] * filtered[i];
  }
  result.rms = std::sqrt(energy / 100);
  result.decision = HeartDecision::WeakSignal;
  if (result.rms < 20) return result; // Reject flat/very weak windows, not fill them.

  float correlation[52] = {};
  for (size_t lag = 6; lag <= 51; ++lag) {
    float a = 0, b = 0, aa = 0, bb = 0, ab = 0;
    const float pairs = float(count - lag);
    for (size_t i = 0; i < count - lag; ++i) {
      float u = filtered[i], v = filtered[i + lag];
      a += u; b += v; aa += u * u; bb += v * v; ab += u * v;
    }
    float va = aa - a * a / pairs, vb = bb - b * b / pairs;
    float denominator = va > 0 && vb > 0 ? std::sqrt(va * vb) : 0;
    float r = denominator > 0 ? (ab - a * b / pairs) / denominator : -1;
    correlation[lag] = r < -1 ? -1 : (r > 1 ? 1 : r);
  }
  float best = -1;
  for (size_t lag = 7; lag <= 50; ++lag)
    if (correlation[lag] > correlation[lag - 1] && correlation[lag] >= correlation[lag + 1] &&
        correlation[lag] > best) best = correlation[lag];
  result.decision = HeartDecision::NoRepetition;
  result.correlation = best > 0 ? best : 0;
  if (best < .65f) return result;
  // Prefer the first strong repetition rather than a later multiple of it.
  for (size_t lag = 7; lag <= 50; ++lag) {
    float r = correlation[lag];
    if (r < .65f || r < best - .08f || r <= correlation[lag - 1] || r < correlation[lag + 1]) continue;
    float curvature = correlation[lag - 1] - 2 * r + correlation[lag + 1];
    float delta = curvature < -.000001f ? .5f * (correlation[lag - 1] - correlation[lag + 1]) / curvature : 0;
    if (delta < -.5f) delta = -.5f;
    if (delta > .5f) delta = .5f;
    result.period = float(lag) + delta;
    result.correlation = r;
    float tolerance = result.period * .08f;
    if (tolerance < 1) tolerance = 1;
    result.valid = std::fabs(1500 / bpm - result.period) <= tolerance;
    result.decision = result.valid ? HeartDecision::Accepted : HeartDecision::PeriodMismatch;
    return result;
  }
  return result;
}
} // namespace glove
