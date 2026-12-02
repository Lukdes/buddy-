#pragma once
#include <stdint.h>

namespace glove {
namespace pins {
constexpr uint8_t radioCs = 33, radioReset = 27, radioMiso = 19, radioDio0 = 25;
constexpr uint8_t buzzer = 32, sos = 14;
#if defined(BUDDY_GLOVE_LITE)
constexpr uint8_t node = 2, buddy = 1;
constexpr uint8_t radioSck = 18, radioMosi = 23, sda = 16, scl = 17;
constexpr uint8_t led = 22;
constexpr bool ledActiveLow = true;
#elif defined(BUDDY_GLOVE_FEATHER1)
constexpr uint8_t node = 1, buddy = 2;
constexpr uint8_t radioSck = 26, radioMosi = 18, sda = 23, scl = 22;
constexpr uint8_t led = 21;
constexpr bool ledActiveLow = false;
#else
#error Select a glove_lite or glove_feather1 build environment.
#endif
} // namespace pins
} // namespace glove
