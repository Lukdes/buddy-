#define BUDDY_GLOVE_DEMO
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
bool fakeManualGesture = false;
namespace glove {
void Sensor::begin(uint8_t, uint8_t) {}
void Sensor::tick(uint32_t) {
  if (fakeManualGesture) { gestureSos_ = true; fakeManualGesture = false; }
}
}
#include "../src/glove.cpp"

void advance(uint32_t ms) {
  uint32_t end = millis() + ms;
  while (!due(millis(), end)) loop();
}
void inject(Packet p) {
  advance(2); // Finish an earlier asynchronous TX first.
  while (transmitting) loop();
  uint8_t bytes[packetBytes]; encode(p, bytes);
  LoRa.inject(bytes, sizeof(bytes));
  loop();
}
Packet remote(uint32_t seq) {
  Packet p;
  p.source = pins::buddy; p.destination = pins::node;
  p.session = 999; p.sequence = seq;
  p.flags = SensorOnline | Contact | OxygenValid | OxygenConfirmed;
  p.oxygen = 9900; p.sampleAge = 0;
  return p;
}

int main() {
  setup();
  assert(!demoOxygen && manualAllowed());
  // Real low readings stay visible, but are never advertised as an oxygen alarm.
  local.online = local.contact = local.oxygenValid = true;
  local.oxygen = 97; local.estimateAt = millis();
  oxygen.estimate(true, 97); oxygen.estimate(true, 97);
  Packet measured = statusPacket(millis());
  assert(measured.oxygen == 9700 && (measured.flags & OxygenValid));
  assert(!(measured.flags & (Low | OxygenConfirmed | Synthetic)));
  Packet low = remote(1); low.flags |= Low | Synthetic;
  low.reason = Reason::Oxygen; low.event = 20; low.oxygen = 9700;
  inject(low); assert(!motorOn && !buddyLow(millis()));
  Packet manual = remote(2); manual.type = Message::Manual;
  manual.flags = 0; manual.reason = Reason::Manual; manual.event = 21;
  inject(manual); assert(buzzer.sound(millis()) == Sound::ManualSos);
  // Mode switch clears active sounds and queued events, not the peer replay window.
  Serial.command("demo oxygen"); advance(20);
  assert(demoOxygen && !manualAllowed() && !simulation && !motorOn);
  assert(!buddyLow(millis())); // Old low cannot revive on entering oxygen mode.
  manual.sequence = 3; manual.event = 22; inject(manual);
  assert(buzzer.sound(millis()) != Sound::ManualSos);
  fakeManualGesture = true; advance(10); assert(!manualEvent);
  manualSos(millis(), "serial"); assert(!manualEvent);
  low.sequence = 4; low.flags &= ~Synthetic; inject(low);
  assert(!buddyLow(millis()) && !motorOn); // Never buzz from real oxygen in demo.
  low.sequence = 5; low.flags |= Synthetic; inject(low);
  assert(buddyLow(millis()) && motorOn);
  low.session = 1000; low.sequence = 1; inject(low);
  assert(buddyLow(millis()) && motorOn); // New session may restart sequence numbers.
  Packet recovery = remote(2); recovery.session = 1000; recovery.flags |= Synthetic;
  inject(recovery); assert(!motorOn);
  Serial.command("demo run"); advance(20);
  assert(simulation && simulatedOxygen == 99);
  advance(1100); assert(oxygen.state() == OxygenState::Normal);
  advance(4000); assert(simulatedOxygen == 97 && oxygen.state() == OxygenState::Low);
  Packet synthetic = statusPacket(millis());
  assert((synthetic.flags & (Low | Synthetic)) == (Low | Synthetic));
  advance(20000); assert(simulatedOxygen == 98 && oxygen.state() == OxygenState::Normal);
  advance(5000); assert(!demoOxygen && !simulation && manualAllowed());
  assert(!(statusPacket(millis()).flags & (Low | Synthetic)));
  // No unbounded injection; stop exits to manual and disables all output.
  Serial.command("sim 97"); advance(20); assert(!simulation);
  Serial.command("demo run"); advance(20);
  Serial.command("stop"); advance(20);
  assert(!demoOxygen && !simulation && !alertsEnabled && !motorOn);
  // Receiver mode also times out, including uptime wraparound.
  fakeNow = UINT32_MAX - 1000; setDemoMode(millis(), true);
  advance(30001); assert(!demoOxygen);
  // Live oxygen and manual SOS have independent policies on the demo images.
  alertsEnabled = true;
  Serial.command("live oxygen on"); advance(20);
  assert(!demoOxygen && liveOxygenEnabled && manualAllowed());
  local.online = local.contact = local.oxygenValid = true;
  local.estimateAt = millis(); local.oxygen = 97;
  oxygen.estimate(true, 97); oxygen.estimate(true, 97);
  Packet liveLow = statusPacket(millis());
  assert((liveLow.flags & (Low | OxygenConfirmed)) == (Low | OxygenConfirmed));
  assert(!(liveLow.flags & Synthetic));
  Serial.command("live manual off"); advance(20);
  assert(!manualAllowed() && oxygenAllowed());
  manual.session = 1001; manual.sequence = 1; manual.event = 50;
  inject(manual); assert(buzzer.sound(millis()) != Sound::ManualSos);
  low.session = 1001; low.sequence = 2; low.event = 51; low.flags |= Synthetic;
  inject(low); assert(!buddyLow(millis())); // Live mode rejects synthetic low as a cause.
  low.sequence = 3; low.flags &= ~Synthetic;
  inject(low); assert(buddyLow(millis()) && motorOn);
  Serial.command("demo run"); advance(20);
  assert(!liveOxygenEnabled); // No latent real oxygen alarm after synthetic expiry.
  Serial.command("demo manual"); advance(20);
  Serial.command("live oxygen off"); advance(20);
  assert(!oxygenAllowed() && !manualAllowed() && !motorOn);
  Serial.command("demo run"); advance(1200);
  assert(demoOxygen && oxygenAllowed() && !manualAllowed());
  Serial.command("stop"); advance(20);
  assert(!demoOxygen && !oxygenAllowed() && !alertsEnabled && !motorOn);
  assert(Serial.output.find("DEMO_STATUS") != std::string::npos);
  std::cout << "Demo isolation, script, recovery, timeout and stop checks passed\n";
}
