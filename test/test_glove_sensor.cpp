// Actual Sensor adapter tested against bounded I2C FIFO and algorithm fakes.
#include "Arduino.h"
#include "Wire.h"
#include "MAX30105.h"
#include "glove/Sensor.h"
#include <cassert>
#include <iostream>

uint32_t fakeNow = 0;
int fakePins[40] = {};
void (*fakeInterrupt)() = nullptr;
FakeSerial Serial;
FakeWire Wire;
bool MAX30105::configuredCorrectly = false;
uint32_t algorithmCalls = 0;
bool matchedAlgorithmPairs = true;
#include "../src/glove_sensor.cpp"

int main() {
  glove::diagnostics().enabled = true;
  glove::Sensor sensor;
  sensor.begin(16, 17);
  sensor.tick(0);
  assert(!sensor.reading().online);
  assert(Serial.output.find("SENSOR_UNAVAILABLE") != std::string::npos);
  Wire.registers[255] = 0x15;
  fakeNow = 3000; sensor.tick(fakeNow);
  assert(sensor.reading().online && MAX30105::configuredCorrectly);
  for (uint32_t i = 0; i < 125; ++i) {
    fakeNow += 40;
    float phase = 6.28318530718f * 72 / 60 * i / 25;
    uint32_t ir = uint32_t(60000 + 400 * std::sin(phase) + 100 * std::sin(2 * phase));
    Wire.sample(ir - 1000, ir);
    sensor.tick(fakeNow);
  }
  assert(algorithmCalls == 2 && matchedAlgorithmPairs);
  assert(sensor.takeEstimate() && !sensor.takeEstimate());
  assert(sensor.reading().oxygenValid && sensor.reading().oxygen == 97);
  assert(sensor.reading().heartValid && sensor.reading().bpm == 72);
  sensor.resetGesture();
  assert(sensor.reading().heartValid && sensor.reading().bpm == 72 &&
         sensor.reading().oxygenValid && sensor.reading().oxygen == 97);

  Wire.shortRead = true; Wire.sample(59000, 60000); fakeNow += 40;
  sensor.tick(fakeNow);
  assert(!sensor.reading().online && !sensor.reading().oxygenValid);
  assert(Serial.output.find("partial window discarded") != std::string::npos);
  Wire.shortRead = false;
  fakeNow += 3000; sensor.tick(fakeNow);
  assert(sensor.reading().online && !sensor.reading().oxygenValid);
  assert(Wire.fifo.empty());
  for (uint32_t i = 0; i < 99; ++i) {
    fakeNow += 40; Wire.sample(59000, 60000); sensor.tick(fakeNow);
  }
  assert(!sensor.reading().oxygenValid && algorithmCalls == 2); // Full new window required.
  fakeNow += 40; Wire.sample(59000, 60000); sensor.tick(fakeNow);
  assert(sensor.reading().oxygenValid && algorithmCalls == 3);
#ifndef BUDDY_GLOVE_HR_QUALITY_GATE
  assert(sensor.reading().heartValid && sensor.reading().bpm == 72);
  assert(Serial.output.find("reason=original_hr_bypass") != std::string::npos);
#else
  assert(!sensor.reading().heartValid); // Flat signal cannot validate fake library BPM.
#endif
  fakeNow += 40; Wire.sample(100, 200); sensor.tick(fakeNow);
  assert(!sensor.reading().contact && !sensor.reading().oxygenValid);
  Wire.fail = true; fakeNow += 40; sensor.tick(fakeNow);
  assert(!sensor.reading().online);
  Wire.fail = false; fakeNow += 3000; sensor.tick(fakeNow);
  assert(sensor.reading().online);
  Wire.registers[5] = 1; fakeNow += 40; sensor.tick(fakeNow);
  assert(!sensor.reading().online && Serial.output.find("FIFO overflow") != std::string::npos);
  fakeNow += 3000; sensor.tick(fakeNow);
  assert(sensor.reading().online);
  for (uint8_t i = 0; i < 13; ++i) Wire.sample(59000, 60000);
  fakeNow += 40; sensor.tick(fakeNow);
  assert(!sensor.reading().online && Serial.output.find("FIFO backlog") != std::string::npos);
  fakeNow += 3000; sensor.tick(fakeNow);
  assert(sensor.reading().online);
  fakeNow += 501; sensor.tick(fakeNow);
  assert(!sensor.reading().online && Serial.output.find("no FIFO samples") != std::string::npos);
  // Feed a maintained-contact, multi-sample pressure gesture through the real
  // Sensor adapter and FIFO path, not directly into PressOnset or the app.
  fakeNow += 3000; sensor.tick(fakeNow);
  assert(sensor.reading().online);
  for (unsigned i = 0; i < 90; ++i) {
    fakeNow += 40; Wire.sample(59000, 60000); sensor.tick(fakeNow);
  }
  for (unsigned i = 0; i <= 75; ++i) {
    fakeNow += 40; Wire.sample(57400, 58400); sensor.tick(fakeNow);
  }
  assert(sensor.takeManualGesture() && !sensor.takeManualGesture());
  assert(Serial.output.find("PRESS event=sos confirm_samples=2 required_samples=2") != std::string::npos);
  assert(!sensor.reading().oxygenValid); // Existing artifact invalidation remains.
  // Refusing a noisy gesture baseline must not gate normal acquisition or the
  // existing estimator. These algorithm outputs are fakes, not accuracy proof.
  glove::Sensor noisy;
  noisy.begin(16, 17); fakeNow += 40; noisy.tick(fakeNow);
  Serial.output.clear();
  for (unsigned i = 0; i < 200; ++i) {
    uint32_t ir = uint32_t(180000 + 20000 * std::sin(6.28318530718 * i / 16));
    fakeNow += 40; Wire.sample(ir - 1000, ir); noisy.tick(fakeNow);
  }
  assert(noisy.reading().oxygenValid && noisy.reading().oxygen == 97);
#ifndef BUDDY_GLOVE_HR_QUALITY_GATE
  assert(noisy.reading().heartValid && noisy.reading().bpm == 72);
#endif
  assert(!noisy.takeManualGesture());
  assert(Serial.output.find("baseline_state=movement") != std::string::npos);
  assert(Serial.output.find("PRESS event=ready") == std::string::npos);
  std::cout << "Actual sensor adapter passed matched-pair/window, unavailable-startup, short-read, reconnect, contact-loss, overflow, and dropout checks.\n";
}
