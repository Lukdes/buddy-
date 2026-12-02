#define BUDDY_GLOVE_LITE
#include "Arduino.h"
#include <cassert>
#include <iostream>
uint32_t fakeNow = 0;
int fakePins[40] = {};
void (*fakeInterrupt)() = nullptr;
FakeSerial Serial;
#include "../src/glove_buzzer_test.cpp"
void advance(uint32_t ms) { while (ms--) loop(); }
int main() {
  setup(); advance(20000);
  assert(fakePins[32] == LOW); // No automatic pulse after boot or idle timeout.
  Serial.command("test"); loop(); assert(fakePins[32] == HIGH);
  advance(6000); assert(fakePins[32] == LOW);
  Serial.command("pattern");
  int starts = 0, previous = LOW;
  for (int i = 0; i < 2500; ++i) {
    loop();
    if (fakePins[32] == HIGH && previous == LOW) ++starts;
    previous = fakePins[32];
  }
  assert(starts == 6 && fakePins[32] == LOW);
  Serial.command("test"); loop(); assert(fakePins[32] == HIGH);
  Serial.command("stop"); loop(); assert(fakePins[32] == LOW);
  Serial.command(std::string(50, 'x') + "test"); advance(5);
  assert(fakePins[32] == LOW);
  std::cout << "Buzzer-only checks passed idle safety, 6-second bound, six short pulses, stop and command overflow.\n";
}
