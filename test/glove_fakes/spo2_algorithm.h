#pragma once
#include <stdint.h>
extern uint32_t algorithmCalls;
extern bool matchedAlgorithmPairs;
inline void maxim_heart_rate_and_oxygen_saturation(uint32_t *ir, int32_t size,
    uint32_t *red, int32_t *oxygen, int8_t *oxygenValid, int32_t *bpm, int8_t *heartValid) {
  ++algorithmCalls;
  for (int32_t i = 0; i < size; ++i)
    if (ir[i] != red[i] + 1000) matchedAlgorithmPairs = false;
  *oxygen = 97; *oxygenValid = 1; *bpm = 72; *heartValid = 1;
}
