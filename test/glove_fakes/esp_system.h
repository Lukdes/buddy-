#pragma once
#include <stdint.h>
inline uint32_t esp_random() {
  static uint32_t value = 12345;
  value = value * 1664525u + 1013904223u;
  return value;
}
