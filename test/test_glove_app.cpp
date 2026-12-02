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
  glove::diagnostics().enabled = true;
  setup();
  assert(!config::heartQualityGate);
  assert(Serial.output.find("HR MODE: original BPM calculator") != std::string::npos);
  assert(radioReady && pins::radioSck == 18 && pins::radioMosi == 23);
  fakeRegisters[0x42] = 0x12; fakeRegisters[0x01] = 0x85;
  uint8_t beforeAudit[128]; memcpy(beforeAudit, fakeRegisters, sizeof(beforeAudit));
  Serial.command("radio-check"); advance(10);
  assert(!memcmp(beforeAudit, fakeRegisters, sizeof(beforeAudit)));
  assert(Serial.output.find("RADIO_REGISTER_AUDIT context=command hz=8000000 cs_first=0 version=12/12/12") != std::string::npos);
  assert(Serial.output.find("hz=1000000 cs_first=1") != std::string::npos);
  // Unknown sensor data and lost buddy remain silent beyond reminder cooldown.
  for (uint32_t i = 0; i < config::startupGraceMs + config::reminderCooldownMs + 10; ++i) {
    loop(); assert(!motorOn);
  }
  assert(oxygen.state() == OxygenState::Unknown && buddy.lost(millis(), startedAt));
  assert(!motorOn && buzzer.sound(millis()) == Sound::Silent);
  radioReady = false; nextRadioInit = millis() + 1000;
  advance(20); assert(!motorOn);
  radioReady = true; deliveryFailure = true;
  advance(20); assert(!motorOn);
  deliveryFailure = false;

  Serial.command("sim 97");
  advance(50);
  assert(oxygen.state() == OxygenState::Unknown);
  advance(1000);
  assert(oxygen.state() == OxygenState::Low);
  advance(600);
  bool lowSent = false;
  for (const auto &frame : LoRa.sent) {
    Packet p;
    assert(decode(frame.data(), frame.size(), pins::buddy, pins::node, p, true));
    if (p.flags & Low) { lowSent = true; assert(p.flags & Synthetic); }
  }
  assert(lowSent);
  Serial.command("sim 98"); advance(50);
  assert(oxygen.state() == OxygenState::Low);
  advance(1000);
  assert(oxygen.state() == OxygenState::Normal);

  Packet low = remote(1); low.flags |= Low; low.reason = Reason::Oxygen;
  low.oxygen = 9700; low.event = 15;
  inject(low);
  assert(buzzer.sound(millis()) == Sound::LowOxygen && motorOn);
  advance(config::readingFreshMs + 1);
  assert(buzzer.sound(millis()) != Sound::LowOxygen); // No fresh buddy status.

  Packet manual = remote(2); manual.type = Message::Manual;
  manual.reason = Reason::Manual; manual.event = 16;
  inject(manual);
  uint32_t alarmAt = millis();
  assert(buzzer.sound(millis()) == Sound::ManualSos && motorOn);
  Serial.command("buzzer off"); advance(20);
  assert(buzzer.sound(millis()) == Sound::ManualSos && !motorOn);
  Serial.command("buzzer on"); advance(20);
  assert(buzzer.sound(millis()) == Sound::ManualSos && motorOn);
  advance(1000);
  inject(manual);
  assert(Serial.output.find("RX_DUPLICATE") != std::string::npos);
  Packet healthy = remote(3);
  inject(healthy);
  assert(buzzer.sound(millis()) == Sound::ManualSos);
  while (elapsed(millis(), alarmAt) < config::buzzMs + 5) loop();
  assert(buzzer.sound(millis()) != Sound::ManualSos);

  Serial.command("sos"); advance(150);
  uint32_t event = manualEvent;
  assert(event && Serial.output.find("SOS_REQUEST source=serial") != std::string::npos);
  Pending *pending = nullptr;
  for (uint32_t i = 0; i < 1000 && !pending; ++i) {
    pending = delivery.ready(millis());
    if (!pending) loop();
  }
  // Decode the transmitted event and manufacture the buddy device ACK.
  Packet sentManual;
  bool found = false;
  for (const auto &frame : LoRa.sent) {
    Packet p; assert(decode(frame.data(), frame.size(), pins::buddy, pins::node, p, true));
    if (p.type == Message::Manual && p.event == event) { sentManual = p; found = true; }
  }
  assert(found);
  Packet ack = remote(4); ack.type = Message::Ack;
  ack.ackSession = sentManual.session; ack.ackSequence = sentManual.sequence;
  inject(ack);
  assert(Serial.output.find("ACK seq=") != std::string::npos);
  Serial.command("press-reset"); advance(20);
  assert(manualEvent == event && !manualCanceled);
  assert(Serial.output.find("PRESS_RESET") != std::string::npos);
  Serial.command("cancel"); advance(150);
  assert(Serial.output.find("SOS_CANCEL_REQUEST") != std::string::npos);
  Serial.command(std::string(100, 'x')); advance(100);
  assert(Serial.output.find("COMMAND_REJECT too long") != std::string::npos);

  // Drive the full firmware through a low/recovery cycle with new peer status
  // every second. This catches timer restarts caused by fresh duplicate state.
  uint32_t sequence = 20;
  Packet sustained = remote(sequence++);
  sustained.flags |= Low; sustained.reason = Reason::Oxygen;
  sustained.oxygen = 9700; sustained.event = 100;
  inject(sustained);
  uint32_t lowAt = millis();
  for (uint32_t second = 1; second <= 18; ++second) {
    while (elapsed(millis(), lowAt) < second * 1000) loop();
    sustained.sequence = sequence++;
    inject(sustained);
    assert(buzzer.sound(millis()) == Sound::LowOxygen);
    assert(motorOn == (second < 6 || second >= 16));
  }
  Packet recovered = remote(sequence++);
  inject(recovered);
  assert(buzzer.sound(millis()) != Sound::LowOxygen);
  // Missing ACKs must exhaust retries without extending the recipient's alarm.
  advance(config::buzzMs + 5);
  Serial.command("sos"); advance(100);
  assert(manualEvent != event);
  advance(6000);
  assert(deliveryFailure);
  assert(Serial.output.find("DELIVERY_UNCONFIRMED type=2") != std::string::npos);
  // Serial overflow is discarded completely rather than becoming another command.
  Serial.command(std::string(100, 'x') + "sos"); advance(100);
  assert(Serial.input.empty());
  // Compact output preserves unavailable values and both SOS causes.
  diagnostics().enabled = false;
  buzzer = Buzzer{}; oxygen.invalidate(); deliveryFailure = false;
  local = Reading{}; local.online = local.contact = true;
  local.heartValid = local.oxygenValid = true;
  local.bpm = 72; local.oxygen = 97.5f; local.estimateAt = millis();
  oxygen.estimate(true, 97.5f); oxygen.estimate(true, 97.5f);
  manualEvent = 500; manualAt = millis(); manualCanceled = false;
  Serial.output.clear(); lastReport = millis() - 1000; report(millis());
  assert(Serial.output == "[SYNTHETIC] HR: 72 bpm | SpO2: 97.5% | SOS: ON (manual + low oxygen) [link lost]\n");
  manualCanceled = true; oxygen.invalidate();
  local.heartValid = local.oxygenValid = false;
  Serial.output.clear(); lastReport = millis() - 1000; report(millis());
  assert(Serial.output == "[SYNTHETIC] HR: -- | SpO2: -- | SOS: OFF [link lost]\n");
  diagnostics().error("SENSOR_UNAVAILABLE test fault");
  assert(Serial.output.find("test fault") == std::string::npos);
  Serial.command("debug on"); advance(10);
  assert(Serial.output.find("LAST_ERROR SENSOR_UNAVAILABLE test fault") != std::string::npos);
  Serial.command("alerts off"); advance(10); assert(!alertsEnabled && !motorOn);
  Serial.command("alerts on"); advance(10); assert(alertsEnabled);
  Serial.command("debug off"); advance(10); assert(!diagnostics().enabled);
  Serial.command("debug on"); advance(10);
  manualEvent = 0; fakeManualGesture = true; advance(20);
  assert(manualEvent == 0); // Synthetic bench input suppresses physical gestures.
  Serial.command("sim off"); advance(10);
  fakeManualGesture = true; advance(20);
  assert(manualEvent != 0 && !manualCanceled);
  assert(Serial.output.find("SOS_REQUEST source=press-onset") != std::string::npos);
  uint32_t gestureEvent = manualEvent;
  Serial.command("tap-reset"); advance(20); // Backward-compatible reset alias.
  assert(manualEvent == gestureEvent && !manualCanceled);
  std::cout << "Actual glove scheduler passed synthetic threshold, radio IRQ, ACK, duplicate, freshness, manual expiry, and serial command checks.\n";
}
