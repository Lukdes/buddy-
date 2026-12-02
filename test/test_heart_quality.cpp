#include "glove/HeartQuality.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <limits>

void wave(uint32_t *data, float bpm, float harmonic = .3f, float drift = 0) {
  uint32_t noise = 7;
  for (int i = 0; i < 100; ++i) {
    float phase = 6.28318530718f * bpm / 60 * i / 25;
    noise = noise * 1664525u + 1013904223u;
    data[i] = uint32_t(200000 + 600 * (std::sin(phase) + harmonic * std::sin(2 * phase)) +
        drift * i + float(int(noise % 41) - 20));
  }
}
int main() {
  uint32_t data[100], original[100];
  for (float bpm : {30.f, 35.f, 50.f, 65.f, 90.f, 130.f, 180.f, 210.f, 220.f}) {
    wave(data, bpm, .3f, 3);
    std::memcpy(original, data, sizeof(data));
    auto quality = glove::heartQuality(data, 100, bpm);
    if (!quality.valid) std::cerr << "Rejected clean pulse " << bpm << " period=" << quality.period << " r=" << quality.correlation << '\n';
    assert(quality.valid && quality.correlation >= .65f);
    assert(quality.decision == glove::HeartDecision::Accepted);
    assert(std::memcmp(original, data, sizeof(data)) == 0);
  }
  wave(data, 65);
  assert(glove::heartQuality(data, 100, 130).decision == glove::HeartDecision::PeriodMismatch);
  for (float wrong : {33.f, 42.f, 93.f, 130.f, 180.f})
    assert(!glove::heartQuality(data, 100, wrong).valid);
  // A strong secondary bump must not validate a doubled-rate candidate.
  wave(data, 65, 2.5f);
  assert(glove::heartQuality(data, 100, 65).valid);
  assert(!glove::heartQuality(data, 100, 130).valid);
  wave(data, 65);
  for (int i = 50; i < 100; ++i) data[i] += 10000;
  assert(!glove::heartQuality(data, 100, 65).valid);
  for (auto &value : data) value = 200000;
  assert(!glove::heartQuality(data, 100, 65).valid);
  assert(glove::heartQuality(data, 100, 65).decision == glove::HeartDecision::WeakSignal);
  for (int i = 0; i < 100; ++i) data[i] = 200000 + i * 100;
  assert(!glove::heartQuality(data, 100, 65).valid);
  uint32_t noise = 5;
  for (auto &value : data) { noise = noise * 1664525u + 1013904223u; value = 200000 + noise % 1000; }
  assert(!glove::heartQuality(data, 100, 65).valid);
  assert(!glove::heartQuality(data, 99, 65).valid);
  assert(glove::heartQuality(data, 99, 65).decision == glove::HeartDecision::InvalidInput);
  assert(!glove::heartQuality(data, 100, std::numeric_limits<float>::quiet_NaN()).valid);
  std::cout << "HR quality checks passed clean rate range, drift/noise, extra/missed-beat candidates, flat signals and raw preservation.\n";
}
