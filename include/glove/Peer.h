#pragma once
#include "Alarm.h"
#include "Delivery.h"

namespace glove {
struct ReceiveResult {
  bool accepted = false, duplicate = false, sessionChanged = false;
  bool manual = false, cancelled = false;
};

class Peer {
 public:
  ReceiveResult receive(const Packet &p, uint32_t now) {
    ReceiveResult result;
    if (!sessions_.observe(p.session, result.sessionChanged)) return result;
    if (result.sessionChanged) {
      window_ = SequenceWindow{};
      haveStatus_ = seen_ = false;
      manualEvent_ = statusSequence_ = 0;
    }
    result.accepted = true;
    if (!window_.accept(p.sequence)) { result.duplicate = true; return result; }
    seen_ = true; lastSeen_ = now;
    if (p.type == Message::Status && (!haveStatus_ || newer(p.sequence, statusSequence_))) {
      status_ = p; statusSequence_ = p.sequence; statusAt_ = now; haveStatus_ = true;
    }
    if (p.type == Message::Manual &&
        uint64_t(p.eventAge) + config::airtimeAllowanceMs <= config::manualExpiryMs &&
        (!manualEvent_ || newer(p.event, manualEvent_))) {
      manualEvent_ = p.event;
      result.manual = true;
    }
    if (p.type == Message::CancelManual &&
        (!manualEvent_ || p.event == manualEvent_ || newer(p.event, manualEvent_))) {
      manualEvent_ = p.event; // A cancellation before its event is a tombstone.
      result.cancelled = true;
    }
    return result;
  }
  bool lost(uint32_t now, uint32_t startedAt) const {
    return seen_ ? elapsed(now, lastSeen_) > config::peerLostMs :
        elapsed(now, startedAt) > config::startupGraceMs;
  }
  bool readingFresh(uint32_t now) const {
    return haveStatus_ && (status_.flags & OxygenValid) &&
        uint64_t(status_.sampleAge) + config::airtimeAllowanceMs + elapsed(now, statusAt_) <=
            config::readingFreshMs;
  }
  bool low(uint32_t now) const { return readingFresh(now) && (status_.flags & Low); }
  bool seen() const { return seen_; }
  uint32_t lastSeen() const { return lastSeen_; }
  uint32_t lowEvent() const { return status_.event; }
  uint32_t manualEvent() const { return manualEvent_; }
  const Packet &status() const { return status_; }
 private:
  PeerSession sessions_;
  SequenceWindow window_;
  Packet status_;
  uint32_t lastSeen_ = 0, statusAt_ = 0, statusSequence_ = 0, manualEvent_ = 0;
  bool seen_ = false, haveStatus_ = false;
};
} // namespace glove
