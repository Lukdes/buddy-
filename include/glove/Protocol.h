#pragma once
#include <stddef.h>
#include <stdint.h>
#include "Config.h"

namespace glove {
enum class Message : uint8_t { Status = 1, Manual = 2, CancelManual = 3, Ack = 4 };
enum class Reason : uint8_t { None = 0, Oxygen = 1, Manual = 2 };
enum Flag : uint8_t {
  Contact = 1, OxygenValid = 2, HeartValid = 4, Low = 8, SensorOnline = 16,
  OxygenConfirmed = 32, Synthetic = 64
};
constexpr size_t packetBytes = 54;
constexpr uint32_t protocolMagic = 0x31474c42; // BLG1, little endian.
constexpr uint8_t protocolVersion = 1;

struct Packet {
  Message type = Message::Status;
  uint8_t source = 0, destination = 0;
  uint32_t session = 0, sequence = 0, event = 0;
  uint32_t ackSession = 0, ackSequence = 0;
  uint32_t sentAt = 0, sampleAge = UINT32_MAX, infrared = 0, eventAge = 0;
  uint16_t oxygen = 0, bpm = 0; // Hundredths of percent, tenths of BPM.
  uint8_t flags = 0;
  Reason reason = Reason::None;
};

inline uint16_t crc16(const uint8_t *data, size_t size) {
  uint16_t crc = 0xffff;
  for (size_t i = 0; i < size; ++i) {
    crc ^= uint16_t(data[i]) << 8;
    for (uint8_t bit = 0; bit < 8; ++bit)
      crc = (crc & 0x8000) ? uint16_t((crc << 1) ^ 0x1021) : uint16_t(crc << 1);
  }
  return crc;
}
inline void put32(uint8_t *p, uint32_t v) {
  for (uint8_t i = 0; i < 4; ++i) p[i] = uint8_t(v >> (8 * i));
}
inline uint32_t get32(const uint8_t *p) {
  uint32_t v = 0;
  for (uint8_t i = 0; i < 4; ++i) v |= uint32_t(p[i]) << (8 * i);
  return v;
}
inline void put16(uint8_t *p, uint16_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }
inline uint16_t get16(const uint8_t *p) { return uint16_t(p[0]) | uint16_t(p[1]) << 8; }

inline void encode(const Packet &p, uint8_t (&out)[packetBytes]) {
  put32(out, protocolMagic);
  out[4] = protocolVersion;
  out[5] = uint8_t(p.type); out[6] = p.source; out[7] = p.destination;
  put32(out + 8, p.session); put32(out + 12, p.sequence);
  put32(out + 16, p.event); put32(out + 20, p.ackSession);
  put32(out + 24, p.ackSequence); put32(out + 28, p.sentAt);
  put32(out + 32, p.sampleAge); put32(out + 36, p.infrared);
  put32(out + 40, p.eventAge); put16(out + 44, p.oxygen); put16(out + 46, p.bpm);
  out[48] = p.flags; out[49] = uint8_t(p.reason); out[50] = out[51] = 0;
  put16(out + 52, crc16(out, 52));
}

inline bool decode(const uint8_t *data, size_t size, uint8_t self, uint8_t buddy,
                   Packet &p, bool allowSynthetic = false) {
  if (size != packetBytes || get32(data) != protocolMagic ||
      data[4] != protocolVersion || data[6] != buddy || data[7] != self ||
      data[5] < 1 || data[5] > 4 || data[49] > 2 || data[50] || data[51] ||
      get16(data + 52) != crc16(data, 52)) return false;
  p.type = Message(data[5]); p.source = data[6]; p.destination = data[7];
  p.session = get32(data + 8); p.sequence = get32(data + 12);
  p.event = get32(data + 16); p.ackSession = get32(data + 20);
  p.ackSequence = get32(data + 24); p.sentAt = get32(data + 28);
  p.sampleAge = get32(data + 32); p.infrared = get32(data + 36);
  p.eventAge = get32(data + 40); p.oxygen = get16(data + 44); p.bpm = get16(data + 46);
  p.flags = data[48]; p.reason = Reason(data[49]);
  if (!p.session || !p.sequence || (p.flags & ~uint8_t(127)) ||
      ((p.flags & Synthetic) && !allowSynthetic)) return false;
  if ((p.flags & OxygenValid) && (!(p.flags & Contact) ||
      !(p.flags & SensorOnline) || !p.oxygen || p.oxygen > 10000 ||
      p.sampleAge > config::readingFreshMs)) return false;
  if ((p.flags & HeartValid) && (!(p.flags & Contact) ||
      !(p.flags & SensorOnline) || p.bpm < 300 || p.bpm > 2200 ||
      p.sampleAge > config::readingFreshMs)) return false;
  if ((p.flags & OxygenConfirmed) && !(p.flags & OxygenValid)) return false;
  if ((p.flags & Low) && (!(p.flags & OxygenConfirmed) || !p.event)) return false;
  if (p.type == Message::Status)
    return p.reason == ((p.flags & Low) ? Reason::Oxygen : Reason::None) &&
        p.ackSession == 0 && p.ackSequence == 0;
  if (p.type == Message::Ack)
    return p.ackSession && p.ackSequence && p.reason == Reason::None;
  return p.reason == Reason::Manual && p.event && !p.ackSession && !p.ackSequence;
}

// A short reordering window accepts a delayed event once, while recognizing retries.
class SequenceWindow {
 public:
  bool accept(uint32_t seq) {
    if (!initialized_) { initialized_ = true; top_ = seq; bits_ = 1; return true; }
    if (newer(seq, top_)) {
      uint32_t delta = seq - top_;
      bits_ = delta >= 32 ? 1 : (bits_ << delta) | 1;
      top_ = seq;
      return true;
    }
    uint32_t age = top_ - seq;
    if (age >= 32 || (bits_ & (uint32_t(1) << age))) return false;
    bits_ |= uint32_t(1) << age;
    return true;
  }
 private:
  bool initialized_ = false;
  uint32_t top_ = 0, bits_ = 0;
};
} // namespace glove
