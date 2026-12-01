#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Explicit little-endian wire encoding; structs below are never sent directly.
namespace zd8 {
constexpr uint8_t kCanReady = 1, kSourceSeen = 2;
constexpr uint8_t kExtended = 1, kRemote = 2;
constexpr size_t kMaxFrames = 9, kMinPacket = 68, kMaxPacket = 248;
enum Health : size_t {
  Received, Rejected, DriverMissed, DriverOverrun, BusErrors,
  CaptureDrops, SendEnqueueFailures, SendCallbackFailures, LastSourceMs,
  DriverState, HealthCount
};
struct Frame {
  uint32_t timestamp_ms = 0, id = 0;
  uint8_t dlc = 0, flags = 0, data[8]{};
};
struct Packet {
  uint8_t flags = 0, count = 0;
  uint64_t session = 0;
  uint32_t sequence = 0, uptime_ms = 0;
  uint32_t health[HealthCount]{};
  Frame frames[kMaxFrames]{};
};
inline void put32(uint8_t *p, uint32_t v) {
  for (unsigned i = 0; i < 4; ++i) p[i] = uint8_t(v >> (8 * i));
}
inline uint32_t get32(const uint8_t *p) {
  uint32_t v = 0;
  for (unsigned i = 0; i < 4; ++i) v |= uint32_t(p[i]) << (8 * i);
  return v;
}
inline uint32_t crc32(const uint8_t *p, size_t n) {
  uint32_t c = 0xffffffffu;
  for (size_t i = 0; i < n; ++i) {
    c ^= p[i];
    for (unsigned j = 0; j < 8; ++j) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
  }
  return ~c;
}
inline bool valid_frame(const Frame &f) {
  if (f.dlc > 8 || (f.flags & ~uint8_t(3)) ||
      f.id > ((f.flags & kExtended) ? 0x1fffffffu : 0x7ffu)) return false;
  for (unsigned i = (f.flags & kRemote) ? 0 : f.dlc; i < 8; ++i)
    if (f.data[i] != 0) return false;
  return true;
}
inline size_t encode(const Packet &p, uint8_t *out, size_t capacity) {
  if (!out || p.count > kMaxFrames || (p.flags & ~uint8_t(3))) return 0;
  const size_t n = kMinPacket + 20u * p.count;
  if (capacity < n) return 0;
  for (unsigned i = 0; i < p.count; ++i) if (!valid_frame(p.frames[i])) return 0;
  memset(out, 0, n);
  memcpy(out, "Z8C1", 4);
  out[4] = 1; out[5] = p.flags; out[6] = p.count;
  put32(out + 8, uint32_t(p.session)); put32(out + 12, uint32_t(p.session >> 32));
  put32(out + 16, p.sequence); put32(out + 20, p.uptime_ms);
  for (size_t i = 0; i < HealthCount; ++i) put32(out + 24 + i * 4, p.health[i]);
  for (unsigned i = 0; i < p.count; ++i) {
    uint8_t *b = out + 64 + i * 20;
    const auto &f = p.frames[i];
    put32(b, f.timestamp_ms); put32(b + 4, f.id);
    b[8] = f.dlc; b[9] = f.flags; memcpy(b + 10, f.data, 8);
  }
  put32(out + n - 4, crc32(out, n - 4));
  return n;
}
inline bool decode(const uint8_t *b, size_t n, Packet &out) {
  if (!b || n < kMinPacket || n > kMaxPacket || memcmp(b, "Z8C1", 4) ||
      b[4] != 1 || (b[5] & ~uint8_t(3)) || b[6] > kMaxFrames || b[7] ||
      n != kMinPacket + 20u * b[6] || get32(b + n - 4) != crc32(b, n - 4)) return false;
  Packet p{};
  p.flags = b[5]; p.count = b[6];
  p.session = uint64_t(get32(b + 8)) | (uint64_t(get32(b + 12)) << 32);
  p.sequence = get32(b + 16); p.uptime_ms = get32(b + 20);
  for (size_t i = 0; i < HealthCount; ++i) p.health[i] = get32(b + 24 + i * 4);
  for (unsigned i = 0; i < p.count; ++i) {
    const uint8_t *r = b + 64 + i * 20;
    Frame &f = p.frames[i];
    f.timestamp_ms = get32(r); f.id = get32(r + 4);
    f.dlc = r[8]; f.flags = r[9]; memcpy(f.data, r + 10, 8);
    if (r[18] || r[19] || !valid_frame(f)) return false;
  }
  out = p;
  return true;
}
inline uint32_t elapsed(uint32_t now, uint32_t then) { return now - then; }
inline uint32_t source_age(uint32_t sender_now, uint32_t stamp, uint32_t local_age) {
  const uint32_t age = elapsed(sender_now, stamp);
  if (age >= 0x80000000u || local_age > UINT32_MAX - age) return UINT32_MAX;
  return age + local_age; // Excludes unknown radio transit time; not synchronized clocks.
}
struct SequenceTracker {
  bool seen = false;
  uint64_t session = 0;
  uint32_t last = 0, gaps = 0, rejected = 0, sessions = 0;
  bool accept(uint64_t s, uint32_t seq) {
    if (!seen || s != session) {
      seen = true; session = s; last = seq; ++sessions; return true;
    }
    const uint32_t delta = seq - last;
    if (delta == 0 || delta >= 0x80000000u) { ++rejected; return false; }
    gaps += delta - 1; last = seq; return true;
  }
};
}
