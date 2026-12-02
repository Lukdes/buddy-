// Host-only adapter for the actual glove application. No serial devices opened.
// Separate processes isolate each board's static state and unsynchronized clock.
#define BUDDY_GLOVE_BENCH
#include "Arduino.h"
#include "SPI.h"
#include "LoRa.h"
#include "glove/Sensor.h"
#include <iostream>
#include <sstream>
#include <iomanip>

uint32_t fakeNow = 0;
int fakePins[40] = {};
uint8_t fakeRegisters[128] = {};
void (*fakeInterrupt)() = nullptr;
FakeSerial Serial;
FakeSpi SPI;
FakeLoRa LoRa;
namespace glove {
// Synthetic estimate commands exercise updateReading; physical sensor acquisition
// is covered separately by test_glove_sensor.cpp, not simulated as real samples.
void Sensor::begin(uint8_t, uint8_t) {}
void Sensor::tick(uint32_t) {}
}
#include "../src/glove.cpp"

void jsonString(const std::string &s) {
  std::cout << '"';
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') std::cout << '\\' << c;
    else if (c == '\n') std::cout << "\\n";
    else if (c == '\r') std::cout << "\\r";
    else if (c >= 32) std::cout << c;
  }
  std::cout << '"';
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  fakeNow = uint32_t(strtoull(argv[1], nullptr, 10));
  // The existing fake PRNG is deterministic. Give the two processes different
  // sequences; real boards use independent esp_random() entropy, not one seed.
  for (uint8_t i = 0; i < pins::node * 17; ++i) (void)esp_random();
  LoRa.airtimeMs = 103; // Ceiling of 54-byte SF7/BW125/CR4/5 packet airtime.
  diagnostics().enabled = true;
  setup();
  const uint32_t origin = fakeNow;
  size_t sentCount = 0;
  std::string request;
  while (std::getline(std::cin, request)) {
    std::istringstream input(request);
    std::string action; input >> action;
    if (action == "step") {
      uint32_t duration; input >> duration;
      for (uint32_t i = 0; i < duration; ++i) { LoRa.tick(); loop(); }
    } else if (action == "command") {
      std::string commandText; std::getline(input >> std::ws, commandText);
      Serial.command(commandText);
    } else if (action == "button") {
      int pressed; input >> pressed; fakePins[pins::sos] = pressed ? LOW : HIGH;
    } else if (action == "receive") {
      std::string hex; input >> LoRa.rssi >> LoRa.snr >> hex;
      if (hex.size() != packetBytes * 2 || transmitting) return 3;
      uint8_t bytes[packetBytes];
      for (size_t i = 0; i < packetBytes; ++i)
        bytes[i] = uint8_t(strtoul(hex.substr(i * 2, 2).c_str(), nullptr, 16));
      LoRa.inject(bytes, packetBytes);
    } else if (action != "state") return 2;
    std::cout << "{\"time_ms\":" << elapsed(fakeNow, origin)
        << ",\"clock_ms\":" << fakeNow
        << ",\"node\":" << unsigned(pins::node)
        << ",\"buzzer\":" << motorOn
        << ",\"sound\":" << unsigned(buzzer.sound(fakeNow))
        << ",\"oxygen_state\":" << unsigned(oxygen.state())
        << ",\"peer_low\":" << buddy.low(fakeNow)
        << ",\"peer_fresh\":" << buddy.readingFresh(fakeNow)
        << ",\"peer_lost\":" << buddy.lost(fakeNow, startedAt)
        << ",\"radio\":" << radioReady
        << ",\"transmitting\":" << transmitting
        << ",\"delivery_unconfirmed\":" << deliveryFailure
        << ",\"calibrated\":" << linkQuality.calibrated()
        << ",\"weak\":" << linkQuality.weak()
        << ",\"rejected\":" << rejectedCount << ",\"frames\":[";
    bool first = true;
    for (; sentCount < LoRa.sent.size(); ++sentCount) {
      if (!first) std::cout << ',';
      first = false;
      std::cout << "{\"start_ms\":" << elapsed(LoRa.sentAt[sentCount], origin) << ",\"hex\":\"";
      for (uint8_t byte : LoRa.sent[sentCount])
        std::cout << std::hex << std::setfill('0') << std::setw(2) << unsigned(byte);
      std::cout << std::dec << "\"}";
    }
    std::cout << "],\"log\":"; jsonString(Serial.output);
    std::cout << "}\n" << std::flush;
    Serial.output.clear();
  }
}
