#pragma once
#include "Arduino.h"
#include "SPI.h"
#include <vector>
class FakeLoRa {
 public:
  bool begin(long) { return true; }
  void setPins(int, int, int) {}
  void setSpreadingFactor(int) {}
  void setSignalBandwidth(long) {}
  void setCodingRate4(int) {}
  void setPreambleLength(int) {}
  void setSyncWord(int) {}
  void enableCrc() {}
  void setTxPower(int) {}
  void idle() {}
  void receive() {}
  bool beginPacket() { outgoing.clear(); return true; }
  void write(const uint8_t *data, size_t size) { outgoing.assign(data, data + size); }
  void endPacket(bool) {
    sent.push_back(outgoing);
    sentAt.push_back(fakeNow);
    if (airtimeMs) { txPending = true; txDoneAt = fakeNow + airtimeMs; }
    else completeTx();
  }
  void completeTx() {
    txPending = false;
    fakeRegisters[0x12] |= 0x08;
    if (fakeInterrupt) fakeInterrupt();
  }
  void tick() {
    if (txPending && int32_t(fakeNow - txDoneAt) >= 0) completeTx();
  }
  int parsePacket() { return int(incoming.size()); }
  int available() { return int(incoming.size()); }
  int read() { int c = incoming.front(); incoming.pop_front(); return c; }
  int packetRssi() { return rssi; }
  float packetSnr() { return snr; }
  void inject(const uint8_t *data, size_t size) {
    incoming.assign(data, data + size);
    fakeRegisters[0x12] |= 0x40;
    if (fakeInterrupt) fakeInterrupt();
  }
  std::deque<uint8_t> incoming;
  std::vector<uint8_t> outgoing;
  std::vector<std::vector<uint8_t>> sent;
  std::vector<uint32_t> sentAt;
  uint32_t airtimeMs = 0, txDoneAt = 0;
  bool txPending = false;
  int rssi = -60;
  float snr = 8;
};
extern FakeLoRa LoRa;
