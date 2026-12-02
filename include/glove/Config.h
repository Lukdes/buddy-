#pragma once
#include <stdint.h>

namespace glove {
namespace config {
#ifdef BUDDY_GLOVE_HR_QUALITY_GATE
constexpr bool heartQualityGate = true;
#else
constexpr bool heartQualityGate = false; // Original Maxim BPM is the requested default.
#endif
constexpr float oxygenThreshold = 98.0f; // Experimental bench setting.
constexpr uint8_t confirmEstimates = 2;
constexpr uint32_t readingFreshMs = 2000;
// 54-byte packet, SF7/BW125/CR4/5/CRC/preamble8 is about 103 ms on air.
constexpr uint32_t airtimeAllowanceMs = 120;
constexpr uint32_t peerLostMs = 5000;
constexpr uint32_t startupGraceMs = 10000;
constexpr uint32_t buzzMs = 6000;
constexpr uint32_t lowRestMs = 10000;
constexpr uint32_t reminderCooldownMs = 30000;
constexpr uint32_t manualExpiryMs = 10000;
constexpr uint8_t maxAttempts = 6;
constexpr uint32_t retryMinMs = 500;
constexpr uint32_t retryJitterMs = 400;
constexpr uint32_t calibrationMs = 30000;
constexpr uint8_t calibrationMinPackets = 10;
constexpr float weakDropDb = 15.0f; // Relative link heuristic, not metres.
constexpr float weakHysteresisDb = 3.0f;
constexpr uint8_t weakConfirmPackets = 3;
constexpr uint32_t holdNoiseFloor = 250; // ADC-noise guard, not an absolute IR level.
constexpr float holdBaselineRangeFraction = .04f; // Reject movement, never clamp it into noise.
constexpr float holdBaselineSpanFraction = .06f;
constexpr uint32_t holdBaselineConfirmMs = 500;
constexpr uint8_t pressOnsetConfirmSamples = 2;
constexpr uint32_t pressConfirmTimeoutMs = 160;
constexpr uint32_t pressMaxGapMs = 200;
constexpr uint32_t pressRearmMs = 500;
constexpr uint32_t buttonDebounceMs = 30;
constexpr uint32_t buttonHoldMs = 2000;
} // namespace config

inline uint32_t elapsed(uint32_t now, uint32_t then) { return now - then; }
// All scheduled intervals are shorter than half the uint32_t clock range.
inline bool due(uint32_t now, uint32_t deadline) {
  return int32_t(now - deadline) >= 0;
}
inline bool newer(uint32_t value, uint32_t previous) {
  return int32_t(value - previous) > 0;
}
} // namespace glove
