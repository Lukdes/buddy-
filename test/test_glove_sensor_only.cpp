#define BUDDY_GLOVE_SENSOR_ONLY
// Exercise the actual firmware scheduler with serial, GPIO, and radio fakes.
// This verifies command/event integration; it does not validate the hardware drivers.
#define BUDDY_GLOVE_LITE
#define BUDDY_GLOVE_BENCH
#include "Arduino.h"
#include "SPI.h"
#include "LoRa.h"
#include "glove/Sensor.h"
#include <cassert>
#include <iostream>

uint32_t fakeNow = 0;
int fakePins[40] = {};
uint8_t fakeRegisters[128] = {};
void (*fakeInterrupt)() = nullptr;
FakeSerial Serial;
FakeSpi SPI;
FakeLoRa LoRa;
namespace glove {
void Sensor::begin(uint8_t, uint8_t) {}
void Sensor::tick(uint32_t) {}
}
#include "../src/glove.cpp"

int main() {
  // Retain the shared helpers for this test build without invoking hardware work.
  (void)&serviceRadio; (void)&serviceTransmit;
  setup();
  Serial.command("sim 97");
  Serial.command("alerts on");
  for (uint32_t i = 0; i < 12000; ++i) {
    loop();
    assert(!motorOn && fakePins[pins::buzzer] == LOW);
  }
  assert(oxygen.state() == OxygenState::Low);
  assert(!radioReady && LoRa.sent.empty() && fakeInterrupt == nullptr);
  std::cout << "Sensor-only mode kept radio inactive and buzzer LOW while estimates continued.\n";
}
