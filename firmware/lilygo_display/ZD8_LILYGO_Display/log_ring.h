#pragma once
// v0.5.22 phone data logger: a bounded byte ring of gateway packets on their way to the phone's /logws socket.
// Core 0 pushes each accepted Z8C1 packet (plaintext) with its receive time; the HTTP task pops whole
// records into one binary WebSocket message. Pure code, no locking: the caller holds the lock.
//
// Record: u32 receive time in ms (little-endian), u16 packet length, then the packet bytes.
// Message to the phone (built by the caller): "Z8L1", then u32 counters (little-endian) and records.
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace zd8log {
constexpr size_t kRecordHeader = 6;
constexpr size_t kMaxPacket = 248;   // zd8::kMaxPacket

template <size_t Capacity>
class Ring {
  static_assert(Capacity >= 2 * (kRecordHeader + kMaxPacket), "ring too small");
  uint8_t buf[Capacity]{};
  size_t head = 0, used = 0;   // head: oldest byte
  void put(const uint8_t* src, size_t n) {
    size_t at = (head + used) % Capacity;
    for (size_t i = 0; i < n; ++i) { buf[at] = src[i]; at = at + 1 == Capacity ? 0 : at + 1; }
    used += n;
  }
  uint8_t peek(size_t offset) const { return buf[(head + offset) % Capacity]; }
public:
  uint32_t dropped = 0;    // packets refused because the ring was full (the phone was not keeping up)
  uint32_t pushed = 0;
  size_t size() const { return used; }
  void clear() { head = used = 0; }
  // Never overwrites: a full ring drops the newest packet and counts it.
  bool push(uint32_t rxMs, const uint8_t* packet, size_t length) {
    if (!packet || !length || length > kMaxPacket) { ++dropped; return false; }
    if (Capacity - used < kRecordHeader + length) { ++dropped; return false; }
    const uint8_t h[kRecordHeader] = {uint8_t(rxMs), uint8_t(rxMs >> 8), uint8_t(rxMs >> 16), uint8_t(rxMs >> 24),
                                      uint8_t(length), uint8_t(length >> 8)};
    put(h, kRecordHeader);
    put(packet, length);
    ++pushed;
    return true;
  }
  // Copies whole records, oldest first, while they fit in cap bytes. Returns the bytes written.
  size_t pop(uint8_t* out, size_t cap) {
    size_t n = 0;
    while (used >= kRecordHeader) {
      const size_t length = size_t(peek(4)) | (size_t(peek(5)) << 8);
      const size_t record = kRecordHeader + length;
      if (record > used || n + record > cap) break;
      for (size_t i = 0; i < record; ++i) out[n + i] = peek(i);
      n += record;
      head = (head + record) % Capacity;
      used -= record;
    }
    if (!used) head = 0;
    return n;
  }
};

// Message header: "Z8L1" and five u32 counters, little-endian.
constexpr size_t kMessageHeader = 24;
struct Counters { uint32_t radioQueueDrops = 0, sequenceGaps = 0, badPackets = 0, ringDrops = 0, boot = 0; };
inline void writeHeader(uint8_t* out, const Counters& c) {
  std::memcpy(out, "Z8L1", 4);
  const uint32_t v[5] = {c.radioQueueDrops, c.sequenceGaps, c.badPackets, c.ringDrops, c.boot};
  for (int i = 0; i < 5; ++i)
    for (int b = 0; b < 4; ++b) out[4 + 4 * i + b] = uint8_t(v[i] >> (8 * b));
}
} // namespace zd8log
