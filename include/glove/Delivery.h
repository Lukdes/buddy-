#pragma once
#include "Protocol.h"

namespace glove {
struct Pending {
  bool active = false;
  Packet packet;
  uint32_t createdAt = 0, nextAt = 0, firstSentAt = 0;
  uint8_t attempts = 0;
};

class Delivery {
 public:
  // Status transitions supersede older status transitions. Manual events and
  // cancellation occupy separate slots so simultaneous causes are retained.
  bool queue(const Packet &packet, uint32_t now, uint32_t initialDelay) {
    uint8_t slot = packet.type == Message::Status ? 0 :
        (packet.type == Message::Manual ? 1 : 2);
    if (slot != 0 && slots_[slot].active) return false;
    slots_[slot] = Pending{};
    Pending &p = slots_[slot];
    p.active = true; p.packet = packet; p.createdAt = now; p.nextAt = now + initialDelay;
    return true;
  }
  Pending *ready(uint32_t now) {
    const uint8_t order[] = {2, 1, 0};
    for (uint8_t slot : order)
      if (slots_[slot].active && due(now, slots_[slot].nextAt)) return &slots_[slot];
    return nullptr;
  }
  bool expired(const Pending &p, uint32_t now) const {
    if (p.attempts >= config::maxAttempts) return true;
    if (p.packet.type == Message::Status && (p.packet.flags & OxygenValid))
      return elapsed(now, p.createdAt) > config::readingFreshMs - p.packet.sampleAge;
    return elapsed(now, p.createdAt) > config::manualExpiryMs;
  }
  void sent(Pending &p, uint32_t now, uint32_t jitter) {
    if (!p.attempts) p.firstSentAt = now;
    ++p.attempts;
    p.nextAt = now + config::retryMinMs + jitter % config::retryJitterMs;
  }
  bool acknowledge(uint32_t session, uint32_t sequence, uint32_t now, uint32_t &rtt,
                   Message *type = nullptr) {
    for (Pending &p : slots_) {
      if (p.active && p.attempts && p.packet.session == session &&
          p.packet.sequence == sequence) {
        // This includes queueing/airtime; retries make it unsuitable for ranging.
        rtt = elapsed(now, p.firstSentAt);
        if (type) *type = p.packet.type;
        p.active = false;
        return true;
      }
    }
    return false;
  }
  void cancelManual(uint32_t event) {
    if (slots_[1].active && slots_[1].packet.event == event) slots_[1].active = false;
  }
 private:
  Pending slots_[3];
};

// Reject a recently retired session to avoid reviving alerts after buddy reboot.
// This is replay hygiene, not cryptographic authentication.
class PeerSession {
 public:
  bool observe(uint32_t session, bool &changed) {
    changed = false;
    if (session == current_) return true;
    for (uint32_t old : retired_) if (session == old) return false;
    if (current_) { retired_[cursor_] = current_; cursor_ = (cursor_ + 1) % 4; }
    current_ = session; changed = true;
    return true;
  }
 private:
  uint32_t current_ = 0, retired_[4] = {};
  uint8_t cursor_ = 0;
};
} // namespace glove
