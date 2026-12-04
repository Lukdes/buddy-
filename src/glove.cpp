#include <Arduino.h>
#include <SPI.h>
#include <LoRa.h>
#include <esp_system.h>
#include <math.h>
#include "glove/Pins.h"
#include "glove/Peer.h"
#include "glove/LinkQuality.h"
#include "glove/Sensor.h"
#include "glove/Console.h"

using namespace glove;

namespace {
Sensor sensor;
OxygenDetector oxygen;
SosButton button;
Peer buddy;
Buzzer buzzer;
Delivery delivery;
LinkQuality linkQuality;
Reading local;
uint32_t session, nextSequence = 0, nextEvent = 0, lowEvent = 0;
uint32_t manualEvent = 0, manualAt = 0;
uint32_t startedAt, nextHeartbeat, lastRadioRx = 0, nextRadioInit = 0;
uint32_t lastReport = 0, txAt = 0, lastStateSequence = 0;
bool radioReady = false, transmitting = false, heardRadio = false;
bool motorOn = false, deliveryFailure = false;
bool alertsEnabled = true, manualCanceled = false, interruptAttached = false;
#if defined(BUDDY_GLOVE_SILENT) || defined(BUDDY_GLOVE_SENSOR_ONLY)
constexpr bool outputLocked = true;
#else
constexpr bool outputLocked = false;
#endif
volatile bool radioEdge = false;
uint32_t rxCount = 0, rejectedCount = 0, txCount = 0, irqCount = 0, lostSequences = 0;
uint32_t highestPeerSequence = 0;
OxygenState previousOxygen = OxygenState::Unknown;

struct AckSlot { bool active = false; Packet packet; uint32_t at = 0; };
AckSlot acks[4];

char command[80];
size_t commandLength = 0;
bool commandOverflow = false;

#ifdef BUDDY_GLOVE_DEMO
// Explicit demonstration image; normal and bench policies remain unchanged.
bool demoOxygen = false, demoRunning = false;
bool liveManualEnabled = true, liveOxygenEnabled = false;
uint32_t demoAt = 0, demoPeerSequence = 0;
#endif

bool manualAllowed() {
#ifdef BUDDY_GLOVE_DEMO
  return !demoOxygen && liveManualEnabled;
#else
  return true;
#endif
}
bool oxygenAllowed() {
#ifdef BUDDY_GLOVE_DEMO
  return demoOxygen || liveOxygenEnabled;
#else
  return true;
#endif
}
bool buddyLow(uint32_t now) {
#ifdef BUDDY_GLOVE_DEMO
  const bool synthetic = buddy.status().flags & Synthetic;
  return oxygenAllowed() && (demoOxygen ? synthetic : !synthetic) &&
      newer(buddy.status().sequence, demoPeerSequence) && buddy.low(now);
#else
  return buddy.low(now);
#endif
}

#ifdef BUDDY_GLOVE_BENCH
bool simulation = false, simulationValid = true, dropAcks = false, radioMuted = false;
bool benchBuzzerEnabled = true;
float simulatedOxygen = 99;
uint32_t nextSimEstimate = 0;
#endif

uint32_t uniqueNumber(uint32_t &counter) {
  if (++counter == 0) ++counter;
  return counter;
}
uint32_t jitter(uint32_t range) { return esp_random() % range; }

Packet message(Message type) {
  Packet p;
  p.type = type; p.source = pins::node; p.destination = pins::buddy;
  p.session = session; p.sequence = uniqueNumber(nextSequence);
  return p;
}

void IRAM_ATTR radioInterrupt() { radioEdge = true; }

// arduino-LoRa's onReceive/onTxDone callbacks perform SPI inside the ISR.
// Access the DIO mapping here instead, with only a flag set in our GPIO ISR.
uint8_t radioRegister(uint8_t address, uint8_t value = 0, bool write = false) {
  SPI.beginTransaction(SPISettings(8000000, MSBFIRST, SPI_MODE0));
  digitalWrite(pins::radioCs, LOW);
  SPI.transfer(write ? address | 0x80 : address & 0x7f);
  uint8_t result = SPI.transfer(value);
  digitalWrite(pins::radioCs, HIGH);
  SPI.endTransaction();
  return result;
}

#ifdef BUDDY_GLOVE_BENCH
// Read-only investigation: compare the installed library's CS-before-transaction
// order with transaction-before-CS, at both speeds. Never writes radio registers.
uint8_t radioProbeRead(uint8_t address, uint32_t hz, bool csFirst) {
  if (csFirst) digitalWrite(pins::radioCs, LOW);
  SPI.beginTransaction(SPISettings(hz, MSBFIRST, SPI_MODE0));
  if (!csFirst) digitalWrite(pins::radioCs, LOW);
  SPI.transfer(address & 0x7f);
  uint8_t result = SPI.transfer(0);
  if (!csFirst) digitalWrite(pins::radioCs, HIGH);
  SPI.endTransaction();
  if (csFirst) digitalWrite(pins::radioCs, HIGH);
  return result;
}

void radioAudit(const char *context) {
  if (!diagnostics().enabled) return;
  const uint32_t speeds[] = {8000000, 1000000};
  for (uint32_t hz : speeds) for (uint8_t order = 0; order < 2; ++order) {
    uint8_t version[3], mode[3];
    for (uint8_t i = 0; i < 3; ++i) {
      version[i] = radioProbeRead(0x42, hz, order);
      mode[i] = radioProbeRead(0x01, hz, order);
    }
    diagnostics().printf("RADIO_REGISTER_AUDIT context=%s hz=%lu cs_first=%u "
        "version=%02x/%02x/%02x mode=%02x/%02x/%02x "
        "frf=%02x%02x%02x pa=%02x modem1=%02x modem2=%02x dio_map=%02x reset_pin=%u dio_pin=%u\n",
        context, (unsigned long)hz, unsigned(order),
        version[0], version[1], version[2], mode[0], mode[1], mode[2],
        radioProbeRead(0x06, hz, order), radioProbeRead(0x07, hz, order),
        radioProbeRead(0x08, hz, order), radioProbeRead(0x09, hz, order),
        radioProbeRead(0x1d, hz, order), radioProbeRead(0x1e, hz, order),
        radioProbeRead(0x40, hz, order), unsigned(digitalRead(pins::radioReset)),
        unsigned(digitalRead(pins::radioDio0)));
  }
}
#endif

void listen() {
  radioRegister(0x12, 0xff, true); // Clear completed IRQs before rearming DIO0.
  LoRa.receive(); // Maps DIO0 to RxDone and enters continuous receive.
}

bool initializeRadio(uint32_t now) {
  if (interruptAttached) detachInterrupt(digitalPinToInterrupt(pins::radioDio0));
  radioReady = false; transmitting = false;
  if (!LoRa.begin(433E6)) {
    diagnostics().error("RADIO_UNAVAILABLE initialization failed; retry in 3 seconds");
#ifdef BUDDY_GLOVE_BENCH
    radioAudit("init_failed");
#endif
    nextRadioInit = now + 3000;
    return false;
  }
  LoRa.setSpreadingFactor(7); LoRa.setSignalBandwidth(125E3);
  LoRa.setCodingRate4(5); LoRa.setPreambleLength(8); LoRa.setSyncWord(0x12);
  LoRa.enableCrc(); LoRa.setTxPower(5);
  pinMode(pins::radioDio0, INPUT);
  radioEdge = false;
  attachInterrupt(digitalPinToInterrupt(pins::radioDio0), radioInterrupt, RISING);
  interruptAttached = true;
  radioReady = true;
  listen();
  diagnostics().println("RADIO_ONLINE DIO0 flag ISR; 433MHz SF7 BW125k CR4/5 CRC; power=5dBm");
  return true;
}

bool send(Packet p, uint32_t now) {
#ifdef BUDDY_GLOVE_BENCH
  if (radioMuted) return false;
#endif
  if (!radioReady || transmitting) return false;
  LoRa.idle();
  if (!LoRa.beginPacket()) { listen(); return false; }
  p.sentAt = now; // Source uptime; never subtract from the buddy's unsynchronized clock.
  uint8_t bytes[packetBytes]; encode(p, bytes);
  LoRa.write(bytes, packetBytes);
  radioRegister(0x12, 0xff, true);
  radioRegister(0x40, 0x40, true); // DIO0 => TxDone; no library ISR callbacks.
  radioEdge = false;
  LoRa.endPacket(true);
  transmitting = true; txAt = now; ++txCount;
  diagnostics().printf("TX type=%u seq=%lu event=%lu\n", unsigned(p.type),
      (unsigned long)p.sequence, (unsigned long)p.event);
  return true;
}

void queueAck(const Packet &received, uint32_t now) {
#ifdef BUDDY_GLOVE_BENCH
  if (dropAcks) { diagnostics().println("SYNTHETIC ACK_DROP"); return; }
#endif
  AckSlot *freeSlot = nullptr;
  for (AckSlot &slot : acks) {
    if (slot.active && slot.packet.ackSession == received.session &&
        slot.packet.ackSequence == received.sequence) return;
    if (!slot.active) freeSlot = &slot;
  }
  if (!freeSlot) { diagnostics().error("ACK_QUEUE_FULL sender must retry"); return; }
  freeSlot->active = true;
  freeSlot->packet = message(Message::Ack);
  freeSlot->packet.ackSession = received.session;
  freeSlot->packet.ackSequence = received.sequence;
  freeSlot->at = now + 20 + jitter(60);
}

void received(uint32_t now, int length) {
  uint8_t bytes[packetBytes];
  size_t n = 0;
  while (LoRa.available()) {
    int value = LoRa.read();
    if (n < packetBytes) bytes[n] = uint8_t(value);
    ++n;
  }
  Packet p;
#ifdef BUDDY_GLOVE_BENCH
  constexpr bool allowSynthetic = true;
#else
  constexpr bool allowSynthetic = false;
#endif
  if (length != int(packetBytes) || n != packetBytes ||
      !decode(bytes, n, pins::node, pins::buddy, p, allowSynthetic)) {
    ++rejectedCount; diagnostics().error("RX_REJECT protocol/identity/checksum/payload"); return;
  }
  ReceiveResult result = buddy.receive(p, now);
  if (!result.accepted) { ++rejectedCount; diagnostics().error("RX_REJECT retired session"); return; }
  if (result.sessionChanged) {
    buzzer.resetPeer(); highestPeerSequence = lastStateSequence = 0;
#ifdef BUDDY_GLOVE_DEMO
    demoPeerSequence = 0; // A new peer session starts its own sequence space.
#endif
    diagnostics().printf("PEER_SESSION %lu\n", (unsigned long)p.session);
  }
  if (p.type != Message::Ack) queueAck(p, now);
  if (p.type == Message::Ack) {
    uint32_t rtt = 0;
    Message acknowledgedType = Message::Status;
    if (delivery.acknowledge(p.ackSession, p.ackSequence, now, rtt, &acknowledgedType)) {
      diagnostics().printf("ACK seq=%lu elapsed_ms=%lu (includes retries/airtime; not distance)\n",
          (unsigned long)p.ackSequence, (unsigned long)rtt);
      if (acknowledgedType == Message::Manual) {
        deliveryFailure = false;
        buzzer.cue(now, Sound::Acknowledged);
      }
    }
  }
  if (result.duplicate) {
    diagnostics().printf("RX_DUPLICATE seq=%lu; no alarm restart\n", (unsigned long)p.sequence);
    return;
  }
  ++rxCount;
  int rssi = LoRa.packetRssi(); float snr = LoRa.packetSnr();
  linkQuality.packet(now, rssi, snr);
  if (highestPeerSequence && newer(p.sequence, highestPeerSequence))
    lostSequences += p.sequence - highestPeerSequence - 1;
  if (!highestPeerSequence || newer(p.sequence, highestPeerSequence)) highestPeerSequence = p.sequence;
  diagnostics().printf("RX type=%u seq=%lu event=%lu rssi=%d snr=%.2f source_uptime_ms=%lu%s\n",
      unsigned(p.type), (unsigned long)p.sequence, (unsigned long)p.event, rssi, snr,
      (unsigned long)p.sentAt, (p.flags & Synthetic) ? " SYNTHETIC" : "");
  if (result.manual && manualAllowed()) {
    buzzer.manual(now, p.event);
    diagnostics().printf("BUDDY_SOS event=%lu duration_ms=6000\n", (unsigned long)p.event);
  }
  if (result.cancelled) {
    buzzer.cancelManual(p.event);
    diagnostics().printf("BUDDY_SOS_CANCEL event=%lu\n", (unsigned long)p.event);
  }
  if (p.type == Message::Status && (!lastStateSequence || newer(p.sequence, lastStateSequence))) {
    lastStateSequence = p.sequence;
    if (p.flags & OxygenValid)
      diagnostics().printf("BUDDY_ESTIMATE spo2=%.2f bpm=%.1f bpm_valid=%u age_at_tx_ms=%lu low_confirmed=%u%s\n",
          p.oxygen / 100.0f, p.bpm / 10.0f, bool(p.flags & HeartValid),
          (unsigned long)p.sampleAge, bool(p.flags & Low), (p.flags & Synthetic) ? " SYNTHETIC" : "");
    else diagnostics().println("BUDDY_ESTIMATE unavailable; no recovery inferred");
  }
}

void serviceRadio(uint32_t now) {
  if (!radioReady) { if (due(now, nextRadioInit)) initializeRadio(now); return; }
  noInterrupts(); bool edge = radioEdge; radioEdge = false; interrupts();
  if (edge) {
    ++irqCount;
    if (transmitting) {
      if (radioRegister(0x12) & 0x08) { transmitting = false; listen(); }
    } else {
      int length = LoRa.parsePacket(); // SPI is serviced only after DIO0, in this loop.
      heardRadio = true; lastRadioRx = now;
      if (length) received(now, length);
      listen();
    }
  }
  if (transmitting && elapsed(now, txAt) > 500) {
    diagnostics().printf("RADIO_TX_DIAGNOSTIC irq=0x%02x mode=0x%02x dio=%u\n",
        unsigned(radioRegister(0x12)), unsigned(radioRegister(0x01)),
        unsigned(digitalRead(pins::radioDio0)));
    diagnostics().error("RADIO_TX_IRQ_TIMEOUT check G0 wiring; resetting radio");
#ifdef BUDDY_GLOVE_BENCH
    radioAudit("tx_timeout");
#endif
    radioReady = false; transmitting = false; nextRadioInit = now + 3000;
  }
}

Packet statusPacket(uint32_t now) {
  Packet p = message(Message::Status);
  p.infrared = local.infrared;
  bool fresh = elapsed(now, local.estimateAt) <= config::readingFreshMs;
  p.sampleAge = (local.oxygenValid || local.heartValid) ? elapsed(now, local.estimateAt) : UINT32_MAX;
  if (local.online) p.flags |= SensorOnline;
  if (local.contact) p.flags |= Contact;
  if (fresh && local.oxygenValid) {
    p.flags |= OxygenValid; p.oxygen = uint16_t(lroundf(local.oxygen * 100));
    bool alertInput = oxygenAllowed();
#ifdef BUDDY_GLOVE_DEMO
    alertInput = alertInput && (demoOxygen ? simulation : !simulation);
#endif
    if (alertInput && oxygen.state() != OxygenState::Unknown) p.flags |= OxygenConfirmed;
    if (alertInput && oxygen.state() == OxygenState::Low) { p.flags |= Low; p.event = lowEvent; p.reason = Reason::Oxygen; }
  }
  if (fresh && local.heartValid) { p.flags |= HeartValid; p.bpm = uint16_t(lroundf(local.bpm * 10)); }
#ifdef BUDDY_GLOVE_BENCH
  if (simulation) p.flags |= Synthetic;
#endif
  return p;
}

void manualSos(uint32_t now, const char *source) {
  if (!manualAllowed()) { Serial.println("DEMO manual_suppressed by selected alert policy"); return; }
  if (manualEvent && elapsed(now, manualAt) < config::buzzMs) {
    diagnostics().println("SOS_ALREADY_ACTIVE; duplicate trigger ignored"); return;
  }
  Packet p = message(Message::Manual);
  p.reason = Reason::Manual; p.event = uniqueNumber(nextEvent);
  if (!delivery.queue(p, now, jitter(50))) { diagnostics().error("SOS_QUEUE_BUSY"); return; }
  manualEvent = p.event; manualAt = now; manualCanceled = false;
  lastReport = now - 1000;
  deliveryFailure = false;
  buzzer.cue(now, Sound::Sent);
  diagnostics().printf("SOS_REQUEST source=%s event=%lu; awaiting device acknowledgement\n",
      source, (unsigned long)manualEvent);
}

void cancelSos(uint32_t now) {
  if (!manualEvent) { diagnostics().println("SOS_CANCEL no local event"); return; }
  Packet p = message(Message::CancelManual);
  p.reason = Reason::Manual; p.event = manualEvent;
  if (!delivery.queue(p, now, jitter(50))) { diagnostics().error("CANCEL_QUEUE_BUSY"); return; }
  delivery.cancelManual(manualEvent);
  manualCanceled = true; lastReport = now - 1000;
  diagnostics().printf("SOS_CANCEL_REQUEST event=%lu\n", (unsigned long)manualEvent);
}

void serviceTransmit(uint32_t now) {
  if (!radioReady || transmitting) return;
#ifdef BUDDY_GLOVE_BENCH
  if (radioMuted) return;
#endif
  if (radioEdge) return; // Service a just-arrived packet before switching to TX.
  if (heardRadio && elapsed(now, lastRadioRx) < 15) return;
  for (AckSlot &slot : acks) {
    if (!slot.active || !due(now, slot.at)) continue;
    if (send(slot.packet, now)) slot.active = false;
    return;
  }
  Pending *pending = delivery.ready(now);
  if (pending) {
    if (delivery.expired(*pending, now)) {
      diagnostics().error("DELIVERY_UNCONFIRMED type=%u event=%lu attempts=%u\n",
          unsigned(pending->packet.type), (unsigned long)pending->packet.event, pending->attempts);
      if (pending->packet.type == Message::Manual || pending->packet.type == Message::CancelManual)
        deliveryFailure = true;
      pending->active = false;
      return;
    }
    Packet p = pending->packet;
    uint32_t age = elapsed(now, pending->createdAt);
    if (p.type == Message::Status && p.sampleAge != UINT32_MAX) p.sampleAge += age;
    if (p.type == Message::Manual || p.type == Message::CancelManual) p.eventAge = age;
    if (send(p, now)) {
      delivery.sent(*pending, now, jitter(config::retryJitterMs));
      if (p.type == Message::Status) nextHeartbeat = now + 1100 + jitter(600);
    }
    return;
  }
  if (due(now, nextHeartbeat)) {
    // Heartbeats are also acknowledged, but only transitions need retransmission.
    if (send(statusPacket(now), now)) nextHeartbeat = now + 1100 + jitter(600);
  }
}

void help() {
  diagnostics().println("Commands: sos | cancel | status | debug on/off | alerts on/off | raw on/off | press-reset | calibrate | calibrate-limit");
#ifdef BUDDY_GLOVE_BENCH
  diagnostics().println("BENCH ONLY: sim 97 | sim 98 | sim invalid | sim off | drop-acks on/off | mute on/off | buzzer on/off | radio-check");
#endif
}

#ifdef BUDDY_GLOVE_DEMO
void setDemoMode(uint32_t now, bool useOxygen) {
  // A synthetic run must not silently re-enable live oxygen when its timer ends.
  if (useOxygen) liveOxygenEnabled = false;
  demoOxygen = useOxygen; demoRunning = false; demoAt = now;
  demoPeerSequence = buddy.status().sequence;
  simulation = false; oxygen.invalidate(); previousOxygen = OxygenState::Unknown;
  delivery = Delivery{}; buzzer = Buzzer{};
  manualEvent = 0; manualCanceled = true; deliveryFailure = false;
  sensor.resetGesture(); nextHeartbeat = now; lastReport = now - 1000;
  Serial.printf("DEMO mode=%s source=live oxygen_alerts=%u manual_alerts=%u timeout_ms=%u\n",
      demoOxygen ? "oxygen" : "manual", oxygenAllowed(), manualAllowed(), demoOxygen ? 30000 : 0);
}
void serviceDemo(uint32_t now) {
  if (!demoOxygen) return;
  uint32_t age = elapsed(now, demoAt);
  if (age >= 30000) { setDemoMode(now, false); return; }
  if (!demoRunning) return; // Receiver mode: no synthetic local reading.
  float value = age < 4000 ? 99 : (age < 24000 ? 97 : 98);
  if (!simulation || simulatedOxygen != value) {
    simulation = simulationValid = true; simulatedOxygen = value; nextSimEstimate = now;
    Serial.printf("DEMO phase=%s source=synthetic spo2=%.0f\n",
        age < 4000 ? "normal" : (age < 24000 ? "low" : "recovery"), value);
  }
}
#endif

void handleCommand(uint32_t now) {
  command[commandLength] = 0;
#ifdef BUDDY_GLOVE_DEMO
  if (!strcmp(command, "live manual on") || !strcmp(command, "live manual off")) {
    liveManualEnabled = !strcmp(command, "live manual on"); setDemoMode(now, false); return;
  }
  if (!strcmp(command, "live oxygen on") || !strcmp(command, "live oxygen off")) {
    liveOxygenEnabled = !strcmp(command, "live oxygen on"); setDemoMode(now, false); return;
  }
  if (!strcmp(command, "demo manual")) { setDemoMode(now, false); return; }
  if (!strcmp(command, "demo oxygen")) { setDemoMode(now, true); return; }
  if (!strcmp(command, "demo run")) {
    setDemoMode(now, true); demoRunning = true; return;
  }
  if (!strcmp(command, "stop")) { setDemoMode(now, false); alertsEnabled = false; return; }
  // Demo values come only from the bounded script, never arbitrary bench input.
  if (!strncmp(command, "sim ", 4)) { Serial.println("DEMO use demo run for labelled 99/97/98 sequence"); return; }
#endif
  if (!strcmp(command, "sos")) manualSos(now, "serial");
  else if (!strcmp(command, "cancel")) cancelSos(now);
  else if (!strcmp(command, "raw on")) sensor.rawOutput = true;
  else if (!strcmp(command, "raw off")) sensor.rawOutput = false;
  else if ((!strcmp(command, "press-reset") || !strcmp(command, "hold-reset") || !strcmp(command, "tap-reset"))) {
    sensor.resetGesture();
    diagnostics().println("PRESS_RESET keep light contact; wait for PRESS event=ready; BPM/oxygen logic unchanged");
  }
  else if (!strcmp(command, "calibrate")) {
    linkQuality.calibrate(now, LinkQuality::Calibration::Near);
    diagnostics().println("CALIBRATION_NEAR 30 seconds; hold buddies at known nearby separation");
  } else if (!strcmp(command, "calibrate-limit")) {
    if (linkQuality.calibrated()) {
      linkQuality.calibrate(now, LinkQuality::Calibration::Limit);
      diagnostics().println("CALIBRATION_LIMIT 30 seconds; hold at chosen warning boundary");
    } else diagnostics().println("CALIBRATION_LIMIT_REJECT complete nearby calibration first");
  } else if (!strcmp(command, "status")) lastReport = now - 1000;
  else if (!strcmp(command, "debug on")) {
    diagnostics().enabled = true;
    diagnostics().println("DEBUG ON; debug off restores the compact display");
    if (diagnostics().lastError[0]) diagnostics().printf("LAST_ERROR %s\n", diagnostics().lastError);
    lastReport = now - 1000;
  } else if (!strcmp(command, "debug off")) {
    diagnostics().enabled = false; lastReport = now - 1000;
  } else if (!strcmp(command, "alerts off") || !strcmp(command, "stop")) {
    alertsEnabled = false; lastReport = now - 1000;
  } else if (!strcmp(command, "alerts on")) {
    alertsEnabled = true; lastReport = now - 1000;
  }
#ifdef BUDDY_GLOVE_BENCH
  else if (!strcmp(command, "radio-check")) {
    bool wasDebug = diagnostics().enabled;
    diagnostics().enabled = true; radioAudit("command"); diagnostics().enabled = wasDebug;
  } else if (!strcmp(command, "sim off")) {
    simulation = false; oxygen.invalidate(); diagnostics().println("SYNTHETIC_OFF real sensor resumed");
  } else if (!strcmp(command, "sim invalid")) {
    simulation = true; simulationValid = false; nextSimEstimate = now;
    diagnostics().println("SYNTHETIC invalid reading enabled");
  } else if (!strncmp(command, "sim ", 4)) {
    char *end = nullptr; float value = strtof(command + 4, &end);
    if (end != command + 4 && *end == 0 && isfinite(value) && value > 0 && value <= 100) {
      simulation = simulationValid = true; simulatedOxygen = value; nextSimEstimate = now;
      diagnostics().printf("SYNTHETIC spo2=%.2f enabled\n", value);
    } else diagnostics().println("SYNTHETIC_REJECT use a value in (0,100]");
  } else if (!strcmp(command, "drop-acks on")) {
    dropAcks = true; diagnostics().println("SYNTHETIC ACK_DROP ON");
  } else if (!strcmp(command, "drop-acks off")) {
    dropAcks = false; diagnostics().println("SYNTHETIC ACK_DROP OFF");
  } else if (!strcmp(command, "mute on")) {
    radioMuted = true; diagnostics().println("SYNTHETIC TX_MUTE ON");
  } else if (!strcmp(command, "mute off")) {
    radioMuted = false; diagnostics().println("SYNTHETIC TX_MUTE OFF");
  } else if (!strcmp(command, "buzzer off")) {
    benchBuzzerEnabled = false; diagnostics().println("BENCH BUZZER_OUTPUT DISABLED; alarm logic and radio remain active");
  } else if (!strcmp(command, "buzzer on")) {
    benchBuzzerEnabled = true; diagnostics().println("BENCH BUZZER_OUTPUT ENABLED");
  }
#endif
  else { bool wasDebug = diagnostics().enabled; diagnostics().enabled = true; help(); diagnostics().enabled = wasDebug; }
}

void serviceCommands(uint32_t now) {
  // Bound serial work, including maliciously long lines.
  for (uint8_t i = 0; i < 32 && Serial.available(); ++i) {
    char c = char(Serial.read());
    if (c == '\r' || c == '\n') {
      if (commandOverflow) diagnostics().error("COMMAND_REJECT too long");
      else if (commandLength) handleCommand(now);
      commandLength = 0; commandOverflow = false;
    } else if (c >= 32) {
      if (commandLength < sizeof(command) - 1 && !commandOverflow) command[commandLength++] = c;
      else commandOverflow = true;
    }
  }
}

void updateReading(uint32_t now) {
#ifdef BUDDY_GLOVE_DEMO
  serviceDemo(now);
#endif
  sensor.tick(now);
  local = sensor.reading();
  bool newEstimate = sensor.takeEstimate();
  bool gesture = sensor.takeManualGesture();
#ifdef BUDDY_GLOVE_BENCH
  if (simulation) {
    local = Reading{};
    local.online = local.contact = true;
    local.oxygen = simulatedOxygen; local.oxygenValid = simulationValid;
    local.sampleAt = local.estimateAt = now;
    newEstimate = due(now, nextSimEstimate);
    if (newEstimate) nextSimEstimate = now + 1000;
    gesture = false;
  }
#endif
  if (!local.online || !local.contact || !local.oxygenValid ||
      elapsed(now, local.estimateAt) > config::readingFreshMs) oxygen.invalidate();
  else if (newEstimate) oxygen.estimate(true, local.oxygen);
  if (gesture) manualSos(now, "press-onset");
  if (button.update(now, digitalRead(pins::sos) == LOW)) manualSos(now, "button-hold");
  bool changed = previousOxygen != oxygen.state();
  if (changed) {
    if (oxygen.state() == OxygenState::Low) lowEvent = uniqueNumber(nextEvent);
    previousOxygen = oxygen.state();
    lastReport = now - 1000;
    diagnostics().printf("LOCAL_OXYGEN_STATE %u threshold=%.2f event=%lu\n",
        unsigned(oxygen.state()), oxygen.threshold(), (unsigned long)lowEvent);
  }
  // Send every new estimate, so a slow heartbeat cannot hide its freshness.
  // Synchronized one-second estimates otherwise collide on every update: the
  // previous 80 ms jitter was shorter than this packet's ~103 ms airtime.
  // Leave room for the first node's status and ACK before the second starts.
  if (changed || newEstimate)
    delivery.queue(statusPacket(now), now, (pins::node == 2 ? 450 : 0) + jitter(80));
}

void report(uint32_t now) {
  if (elapsed(now, lastReport) < 1000) return;
  lastReport = now;
#ifdef BUDDY_GLOVE_DEMO
  const bool demoFresh = local.online && local.contact &&
      elapsed(now, local.estimateAt) <= config::readingFreshMs;
  // Stable key=value status for the local presentation UI. No saved capture.
  Serial.printf("DEMO_STATUS node=%u mode=%s source=%s phase=%s local_oxygen_state=%u peer_low=%u manual_enabled=%u oxygen_enabled=%u live_controls=1 heart_valid=%u oxygen_valid=%u\n",
      pins::node, demoOxygen ? "oxygen" : "manual", simulation ? "synthetic" : "live",
      !demoRunning ? "idle" : (elapsed(now, demoAt) < 4000 ? "normal" :
      (elapsed(now, demoAt) < 24000 ? "low" : "recovery")),
      unsigned(oxygen.state()), buddyLow(now), manualAllowed(), oxygenAllowed(),
      demoFresh && local.heartValid, demoFresh && local.oxygenValid);
#endif
  if (!diagnostics().enabled) {
    const bool fresh = local.online && local.contact &&
        elapsed(now, local.estimateAt) <= config::readingFreshMs;
#ifdef BUDDY_GLOVE_BENCH
    if (simulation) Serial.print("[SYNTHETIC] ");
#endif
    Serial.print("HR: ");
    if (fresh && local.heartValid) Serial.printf("%.0f bpm", local.bpm);
    else Serial.print("--");
    Serial.print(" | SpO2: ");
    if (fresh && local.oxygenValid) Serial.printf("%.1f%%", local.oxygen);
    else Serial.print("--");
    bool manual = (manualEvent && !manualCanceled && elapsed(now, manualAt) < config::buzzMs) ||
        buzzer.sound(now) == Sound::ManualSos;
    bool localLow = oxygenAllowed() && oxygen.state() == OxygenState::Low;
#ifdef BUDDY_GLOVE_DEMO
    localLow = localLow && (demoOxygen ? simulation : !simulation);
#endif
    bool low = localLow || buddyLow(now);
    Serial.print(" | SOS: ");
    if (manual && low) Serial.print("ON (manual + low oxygen)");
    else if (manual) Serial.print("ON (manual)");
    else if (low) Serial.print("ON (low oxygen)");
    else Serial.print("OFF");
    if (deliveryFailure) Serial.print(" [delivery unconfirmed]");
#ifndef BUDDY_GLOVE_SENSOR_ONLY
    if (!radioReady) Serial.print(" [radio unavailable]");
    else if (buddy.lost(now, startedAt)) Serial.print(" [link lost]");
#endif
    Serial.println("");
    return;
  }
  diagnostics().printf("STATUS node=%u uptime_ms=%lu radio=%u local_online=%u contact=%u hr_mode=%s ",
      pins::node, (unsigned long)now, radioReady, local.online, local.contact,
      config::heartQualityGate ? "quality_gate" : "original");
  if (local.oxygenValid) diagnostics().printf("spo2=%.2f ", local.oxygen);
  else diagnostics().print("spo2=unavailable ");
  if (local.heartValid) diagnostics().printf("bpm=%.1f ", local.bpm);
  else diagnostics().print("bpm=unavailable ");
  diagnostics().printf("peer_lost=%u peer_reading_fresh=%u delivery_unconfirmed=%u sound=%u buzzer=%u alerts_enabled=%u output_locked=%u "
      "irq=%lu tx=%lu rx=%lu rejected=%lu sequence_gaps=%lu ",
      buddy.lost(now, startedAt), buddy.readingFresh(now), deliveryFailure,
      unsigned(buzzer.sound(now)), motorOn, alertsEnabled, outputLocked,
      (unsigned long)irqCount, (unsigned long)txCount, (unsigned long)rxCount,
      (unsigned long)rejectedCount, (unsigned long)lostSequences);
  diagnostics().printf("calibrated=%u collecting=%u cal_failed=%u limit_rejected=%u "
      "rssi_filtered=%.1f snr_filtered=%.1f baseline=%.1f weak_limit=%.1f weak=%u%s\n",
      linkQuality.calibrated(), unsigned(linkQuality.collecting()), linkQuality.failed(),
      linkQuality.limitRejected(), linkQuality.rssi(), linkQuality.snr(),
      linkQuality.baseline(), linkQuality.limit(), linkQuality.weak(),
#ifdef BUDDY_GLOVE_BENCH
      simulation ? " SYNTHETIC" : ""
#else
      ""
#endif
  );
}
} // namespace

void setup() {
  digitalWrite(pins::buzzer, LOW); pinMode(pins::buzzer, OUTPUT);
  pinMode(pins::sos, INPUT_PULLUP);
  digitalWrite(pins::led, pins::ledActiveLow ? HIGH : LOW); pinMode(pins::led, OUTPUT);
  Serial.begin(115200); delay(1000);
  startedAt = millis(); session = esp_random(); if (!session) session = 1;
  nextHeartbeat = startedAt + jitter(1000);
  diagnostics().printf("GLOVE v1 node=%u buddy=%u session=%lu threshold=%.1f EXPERIMENTAL\n",
      pins::node, pins::buddy, (unsigned long)session, oxygen.threshold());
  diagnostics().printf("PINS SCK=%u MOSI=%u MISO=%u CS=%u RST=%u G0=%u SDA=%u SCL=%u BUZZER=%u SOS=%u\n",
      pins::radioSck, pins::radioMosi, pins::radioMiso, pins::radioCs,
      pins::radioReset, pins::radioDio0, pins::sda, pins::scl, pins::buzzer, pins::sos);
#ifdef BUDDY_GLOVE_BENCH
  Serial.println("BENCH BUILD: explicit synthetic-input and fault-injection commands enabled");
#endif
#ifdef BUDDY_GLOVE_SILENT
  Serial.println("SILENT DIAGNOSTIC: GPIO32 locked LOW; buzzer commands cannot enable output");
#endif
  Serial.println(config::heartQualityGate ? "HR MODE: original calculator with added quality gate" :
      "HR MODE: original BPM calculator");
#ifndef BUDDY_GLOVE_SENSOR_ONLY
  SPI.begin(pins::radioSck, pins::radioMiso, pins::radioMosi, pins::radioCs);
  LoRa.setPins(pins::radioCs, pins::radioReset, pins::radioDio0);
  initializeRadio(startedAt);
#endif
  sensor.begin(pins::sda, pins::scl);
#ifndef BUDDY_GLOVE_SENSOR_ONLY
  linkQuality.calibrate(startedAt, LinkQuality::Calibration::Near);
#endif
#ifdef BUDDY_GLOVE_DEMO
  Serial.println("DEMO BUILD: manual mode default; live oxygen alarms disabled at boot; demo manual | demo oxygen | demo run | live manual on/off | live oxygen on/off | stop");
#endif
  help();
}

void loop() {
  uint32_t now = millis();
#ifndef BUDDY_GLOVE_SENSOR_ONLY
  serviceRadio(now);
#endif
  serviceCommands(now);
  updateReading(now);
  linkQuality.tick(now);
  buzzer.low(now, buddyLow(now), buddy.lowEvent());
#ifndef BUDDY_GLOVE_DEMO
  bool lost = buddy.lost(now, startedAt);
#endif
  buzzer.separation(now,
#ifdef BUDDY_GLOVE_DEMO
      false); // Keep demo sounds attributable to the selected SOS source.
#else
      !lost && radioReady && linkQuality.weak());
#endif
  bool on = alertsEnabled && buzzer.on(now);
#ifdef BUDDY_GLOVE_BENCH
  on = on && benchBuzzerEnabled;
#endif
#if defined(BUDDY_GLOVE_SILENT) || defined(BUDDY_GLOVE_SENSOR_ONLY)
  on = false; // Compile-time lock for explicitly requested silent radio diagnostics.
#endif
  if (on != motorOn) {
    motorOn = on; digitalWrite(pins::buzzer, on ? HIGH : LOW);
    diagnostics().printf("BUZZER %s reason=%u\n", on ? "ON" : "OFF", unsigned(buzzer.sound(now)));
  }
  digitalWrite(pins::led, (on != pins::ledActiveLow) ? HIGH : LOW);
#ifndef BUDDY_GLOVE_SENSOR_ONLY
  serviceTransmit(now);
#endif
  report(now);
  delay(1); // Cooperative yield. No continuous SPI receive polling or sleep claim.
}
