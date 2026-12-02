#include "glove/Alarm.h"
#include "glove/Delivery.h"
#include "glove/Input.h"
#include "glove/LinkQuality.h"
#include "glove/Peer.h"
#include <cassert>
#include <cstring>
#include <limits>
#include <iostream>

using namespace glove;

Packet status(uint32_t sequence = 1) {
  Packet p;
  p.source = 1; p.destination = 2; p.session = 123; p.sequence = sequence;
  p.flags = Contact | SensorOnline | OxygenValid | HeartValid | OxygenConfirmed;
  p.sampleAge = 0; p.oxygen = 9900; p.bpm = 720;
  return p;
}
void fixCrc(uint8_t (&bytes)[packetBytes]) { put16(bytes + 52, crc16(bytes, 52)); }

void protocolChecks() {
  Packet p = status(), decoded;
  uint8_t bytes[packetBytes];
  p.sentAt = UINT32_MAX; p.infrared = 98765;
  encode(p, bytes);
  assert(decode(bytes, sizeof(bytes), 2, 1, decoded));
  assert(decoded.oxygen == 9900 && decoded.infrared == 98765 && decoded.sentAt == UINT32_MAX);
  assert(!decode(bytes, sizeof(bytes) - 1, 2, 1, decoded));
  assert(!decode(bytes, sizeof(bytes), 1, 2, decoded));
  for (size_t i = 0; i < packetBytes; ++i) {
    uint8_t corrupt[packetBytes]; memcpy(corrupt, bytes, packetBytes); corrupt[i] ^= 1;
    assert(!decode(corrupt, sizeof(corrupt), 2, 1, decoded));
  }
  const uint8_t invalidPositions[] = {4, 5, 6, 7, 49, 50, 51};
  for (uint8_t pos : invalidPositions) {
    encode(p, bytes); bytes[pos] = 255; fixCrc(bytes);
    assert(!decode(bytes, sizeof(bytes), 2, 1, decoded));
  }
  p.oxygen = 10001; encode(p, bytes);
  assert(!decode(bytes, sizeof(bytes), 2, 1, decoded));
  p = status(); p.sampleAge = 2001; encode(p, bytes);
  assert(!decode(bytes, sizeof(bytes), 2, 1, decoded));
  p = status(); p.flags &= ~Contact; encode(p, bytes);
  assert(!decode(bytes, sizeof(bytes), 2, 1, decoded));
  p = status(); p.flags |= Low; p.reason = Reason::Oxygen; encode(p, bytes);
  assert(!decode(bytes, sizeof(bytes), 2, 1, decoded)); // Event ID required.
  p.event = 1; encode(p, bytes); assert(decode(bytes, sizeof(bytes), 2, 1, decoded));
  p = status(); p.bpm = 299; encode(p, bytes);
  assert(!decode(bytes, sizeof(bytes), 2, 1, decoded));
  p = status(); p.flags |= Synthetic; encode(p, bytes);
  assert(!decode(bytes, sizeof(bytes), 2, 1, decoded));
  assert(decode(bytes, sizeof(bytes), 2, 1, decoded, true));
}

void oxygenChecks() {
  OxygenDetector detector;
  assert(detector.estimate(true, 97) == OxygenState::Unknown);
  assert(detector.estimate(true, 97) == OxygenState::Low);
  assert(detector.estimate(true, 98) == OxygenState::Low);
  assert(detector.estimate(true, 97) == OxygenState::Low);
  assert(detector.estimate(true, 98) == OxygenState::Low);
  assert(detector.estimate(true, 98) == OxygenState::Normal);
  assert(detector.estimate(true, 97) == OxygenState::Normal);
  assert(detector.estimate(false, 0) == OxygenState::Unknown);
  assert(detector.estimate(true, std::numeric_limits<float>::quiet_NaN()) == OxygenState::Unknown);
  assert(detector.estimate(true, 101) == OxygenState::Unknown);
  assert(!detector.setThreshold(0));
  assert(!detector.setThreshold(std::numeric_limits<float>::infinity()));
  assert(detector.setThreshold(95));
  detector.estimate(true, 96);
  assert(detector.estimate(true, 96) == OxygenState::Normal);
}

void buzzerChecks() {
  Buzzer buzzer;
  buzzer.low(100, true, 1);
  assert(buzzer.on(100) && buzzer.on(6099));
  assert(!buzzer.on(6100) && !buzzer.on(16099));
  assert(buzzer.on(16100));
  buzzer.low(200, true, 1); // Duplicate state does not restart the timer.
  assert(!buzzer.on(6100));
  buzzer.low(6200, false, 0);
  assert(!buzzer.on(16100)); // Missing data does not continue a stale alarm.
  buzzer.separation(6200, false);
  assert(buzzer.sound(6200) == Sound::Silent);
  buzzer.manual(7000, 2);
  buzzer.manual(8000, 2);
  buzzer.low(9000, false, 0); // Recovery never cancels manual SOS.
  assert(buzzer.on(12999));
  assert(buzzer.sound(13000) != Sound::ManualSos);
  buzzer.manual(14000, 3);
  buzzer.cancelManual(2);
  assert(buzzer.on(14001));
  buzzer.cancelManual(3);
  assert(buzzer.sound(14002) != Sound::ManualSos);
  buzzer.separation(15000, true);
  int pulses = 0; bool previous = false;
  for (uint32_t t = 0; t < 30000; ++t) {
    bool current = buzzer.on(15000 + t);
    if (current && !previous) ++pulses;
    previous = current;
  }
  assert(pulses == 6); // Two short buzzes, repeated three times.
  assert(buzzer.on(45000));
  buzzer.low(50000, true, 4);
  buzzer.manual(50001, 5);
  assert(buzzer.sound(50002) == Sound::ManualSos);
  Buzzer rollover;
  uint32_t start = UINT32_MAX - 100;
  rollover.low(start, true, 1);
  assert(rollover.on(start + 5999));
  assert(!rollover.on(start + 6000));
  assert(rollover.on(start + 16000));

  Buzzer gap;
  gap.low(1000, true, 10);
  gap.low(7500, false, 10); // Stale data always silences output.
  assert(!gap.on(8000));
  gap.low(9000, true, 10); // Same event resumes its rest phase, not a new buzz.
  assert(!gap.on(9000));
  assert(gap.on(17000));
  gap.low(18000, false, 10);
  gap.low(19000, true, 11); // A genuinely new event starts its own cycle.
  assert(gap.on(19000));
}

void deliveryChecks() {
  Delivery delivery;
  Packet p = status(); p.type = Message::Manual; p.reason = Reason::Manual; p.event = 42;
  assert(delivery.queue(p, 0, 10));
  assert(!delivery.ready(9));
  Pending *pending = delivery.ready(10);
  assert(pending && !delivery.expired(*pending, 10));
  assert(!delivery.queue(p, 10, 0));
  uint32_t rtt = 0;
  assert(!delivery.acknowledge(p.session, p.sequence, 5, rtt)); // Never sent.
  delivery.sent(*pending, 10, 17);
  assert(!delivery.ready(526));
  assert(delivery.ready(527));
  assert(!delivery.acknowledge(999, p.sequence, 600, rtt));
  assert(delivery.acknowledge(p.session, p.sequence, 600, rtt) && rtt == 590);
  assert(!delivery.ready(1000));
  assert(delivery.queue(p, UINT32_MAX - 100, 150));
  assert(!delivery.ready(UINT32_MAX - 50));
  pending = delivery.ready(49);
  assert(pending);
  for (uint8_t i = 0; i < config::maxAttempts; ++i) delivery.sent(*pending, 50, 0);
  assert(delivery.expired(*pending, 550));
  delivery.cancelManual(42);
  assert(!delivery.ready(1000));
  p = status(); p.sampleAge = 1900;
  assert(delivery.queue(p, 5000, 0));
  assert(!delivery.expired(*delivery.ready(5000), 5100));
  assert(delivery.expired(*delivery.ready(5000), 5101));
}

void peerChecks() {
  Peer peer;
  Packet p = status(); p.flags |= Low; p.oxygen = 9700; p.event = 1; p.reason = Reason::Oxygen;
  auto result = peer.receive(p, 100);
  assert(result.accepted && result.sessionChanged && !result.duplicate);
  assert(peer.low(2100 - config::airtimeAllowanceMs));
  assert(!peer.low(2101 - config::airtimeAllowanceMs));
  assert(!peer.lost(5100, 0) && peer.lost(5101, 0));
  result = peer.receive(p, 4000);
  assert(result.duplicate && peer.lastSeen() == 100); // Replay cannot refresh freshness.
  p = status(3); peer.receive(p, 4200);
  Packet old = status(2); old.flags |= Low; old.event = 1; old.reason = Reason::Oxygen;
  peer.receive(old, 4300);
  assert(!peer.low(4300)); // Late older status cannot revive the cleared event.
  p = status(4); p.type = Message::Manual; p.reason = Reason::Manual; p.event = 2;
  result = peer.receive(p, 4400);
  assert(result.manual);
  p.sequence = 5; result = peer.receive(p, 4500);
  assert(!result.manual); // A retry with a new sequence still cannot restart an event.
  p.type = Message::CancelManual; p.sequence = 6; p.event = 3;
  assert(peer.receive(p, 4600).cancelled);
  p.type = Message::Manual; p.sequence = 7;
  assert(!peer.receive(p, 4700).manual);
  p.sequence = 8; p.event = 4; p.eventAge = config::manualExpiryMs + 1;
  assert(!peer.receive(p, 4800).manual);
  p = status(); p.session = 456;
  assert(peer.receive(p, 5000).sessionChanged);
  p.session = 123;
  assert(!peer.receive(p, 5100).accepted);
  Peer neverSeen;
  assert(!neverSeen.lost(10000, 0) && neverSeen.lost(10001, 0));
  SequenceWindow window;
  assert(window.accept(UINT32_MAX - 1));
  assert(window.accept(1));
  assert(!window.accept(UINT32_MAX - 1));
}

void inputChecks() {
  PressOnset press;
  for (uint32_t t = 0; t <= 3000; t += 40) press.sample(t, 60000, true);
  assert(!press.sample(3040, 62000, true).sos);
  assert(press.sample(3080, 62000, true).event == PressEvent::Candidate);
  auto onset = press.sample(3120, 62000, true);
  assert(onset.sos && onset.onsetElapsedMs == 40);
  assert(!press.sample(3160, 62000, true).sos);
  SosButton button;
  assert(!button.update(0, true));
  assert(!button.update(10, false));
  assert(!button.update(20, true));
  assert(!button.update(50, true));
  assert(!button.update(2049, true));
  assert(button.update(2050, true));
  assert(!button.update(5000, true));
  button.update(5001, false); button.update(5031, false);
  button.update(6000, true); button.update(6030, true);
  assert(button.update(8030, true));
}

void linkChecks() {
  LinkQuality quality;
  quality.calibrate(0, LinkQuality::Calibration::Near);
  for (uint32_t i = 0; i < 25; ++i) quality.packet(i * 1000, -45, 10);
  quality.tick(30000);
  assert(quality.calibrated() && quality.baseline() == -45 && quality.limit() == -60);
  for (uint32_t i = 0; i < 20; ++i) quality.packet(31000 + i * 1000, -85, -2);
  assert(quality.weak());
  for (uint32_t i = 0; i < 25; ++i) quality.packet(60000 + i * 1000, -45, 10);
  assert(!quality.weak());
  quality.calibrate(90000, LinkQuality::Calibration::Limit);
  for (uint32_t i = 0; i < 20; ++i) quality.packet(91000 + i * 1000, -75, 6);
  quality.tick(120000);
  assert(quality.limit() == -75);
  LinkQuality absent;
  absent.calibrate(0, LinkQuality::Calibration::Near); absent.tick(30000);
  assert(!absent.calibrated() && absent.failed());
}

int main() {
  protocolChecks(); oxygenChecks(); buzzerChecks(); deliveryChecks();
  peerChecks(); inputChecks(); linkChecks();
  std::cout << "Glove protocol, timing, stale-data, retry, input, and calibration checks passed.\n";
}
