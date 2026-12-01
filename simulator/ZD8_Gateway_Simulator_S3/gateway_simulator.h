#pragma once
#include "capture_protocol.h"
#include <stdio.h>

// LAB ONLY. Synthetic frame bytes for UI tests; no physical CAN driver.
// Inverse of the candidate equations in gen2_decoder.h, not vehicle evidence.
namespace zd8 { namespace lab {
enum Mode : uint8_t { Manual, Auto, Heartbeat, Off };
struct Controls {
  int rpm = 900, speed = 0, gear = 0, throttle = 0, brake = 0, clutch = 0;
  int oil = 90, coolant = 85;
};
inline bool valid(const Controls &v) {
  return v.rpm >= 0 && v.rpm <= 8000 && v.speed >= 0 && v.speed <= 250 &&
    v.gear >= -1 && v.gear <= 6 && v.throttle >= 0 && v.throttle <= 100 &&
    v.brake >= 0 && v.brake <= 100 && v.clutch >= 0 && v.clutch <= 1 &&
    v.oil >= 0 && v.oil <= 150 && v.coolant >= 0 && v.coolant <= 130;
}
// Strict bounded integer parser: reject overflow, extra fields and partial commands.
inline bool numbers(const char *s, int *out, unsigned count) {
  for (unsigned i = 0; i < count; ++i) {
    while (*s == ' ') ++s;
    bool negative = *s == '-'; if (negative) ++s;
    if (*s < '0' || *s > '9') return false;
    int n = 0;
    do { n = n * 10 + (*s++ - '0'); if (n > 10000) return false; } while (*s >= '0' && *s <= '9');
    out[i] = negative ? -n : n;
    if (*s && *s != ' ') return false;
  }
  while (*s == ' ') ++s;
  return !*s;
}
inline bool command(const char *s, Controls &v, Mode &mode) {
  if (!strncmp(s, "MODE ", 5)) {
    int n; if (!numbers(s + 5, &n, 1) || n < 0 || n > 3) return false;
    mode = Mode(n); return true;
  }
  if (strncmp(s, "SET ", 4)) return false;
  int n[8]; if (!numbers(s + 4, n, 8)) return false;
  Controls next; next.rpm=n[0]; next.speed=n[1]; next.gear=n[2]; next.throttle=n[3];
  next.brake=n[4]; next.clutch=n[5]; next.oil=n[6]; next.coolant=n[7];
  if (!valid(next)) return false;
  v = next; mode = Manual; return true;
}
// Discard an entire overlong line, including any valid-looking suffix.
struct Commands {
  char bytes[96]{}; unsigned used = 0; bool overflow = false;
  int feed(char c, Controls &v, Mode &mode) {
    if (c == '\r') return 0;
    if (c == '\n') {
      bytes[used] = 0;
      const bool ok = !overflow && command(bytes, v, mode);
      used = 0; overflow = false; return ok ? 1 : -1;
    }
    if (used + 1 < sizeof(bytes) && !overflow) bytes[used++] = c;
    else overflow = true;
    return 0;
  }
};
inline uint32_t random_step(uint32_t &seed) {
  seed = seed * 1664525u + 1013904223u; return seed;
}
inline Controls random_controls(uint32_t &seed) {
  Controls v;
  v.rpm = int(random_step(seed) % 8001); v.speed = int(random_step(seed) % 251);
  v.gear = int(random_step(seed) % 8) - 1; v.throttle = int(random_step(seed) % 101);
  v.brake = int(random_step(seed) % 101); v.clutch = int((random_step(seed) >> 16) & 1);
  v.oil = int(random_step(seed) % 151); v.coolant = int(random_step(seed) % 131);
  return v; // Deliberately independent UI exercise values, not a driving model.
}
inline void little16(uint8_t *b, unsigned n) { b[0]=uint8_t(n); b[1]=uint8_t(n >> 8); }
inline void fill(Packet &p, const Controls &v, uint32_t now, bool heartbeat) {
  p.uptime_ms = now; p.flags = kCanReady; p.count = 0;
  p.health[DriverState] = 1; // Simulated health for compatibility; no CAN controller exists.
  if (heartbeat) return;
  p.flags |= kSourceSeen; p.count = 7; p.health[LastSourceMs] = now;
  const uint32_t ids[] = {0x040,0x139,0x143,0x228,0x241,0x345,0x390};
  for (unsigned i=0;i<7;++i) { p.frames[i]=Frame{}; p.frames[i].id=ids[i]; p.frames[i].dlc=8; p.frames[i].timestamp_ms=now; }
  auto *b=p.frames[0].data; little16(b+2,unsigned(v.rpm));
  if (v.gear==0) b[3]|=128;
  b[4]=uint8_t((v.throttle*255+50)/100);
  const unsigned speed=unsigned(v.speed / (3.6 * 0.015694) + 0.5);
  b=p.frames[1].data; little16(b+2,speed); b[4]=v.brake ? 4 : 0; b[5]=uint8_t((v.brake*255+50)/100);
  little16(p.frames[2].data+3,speed);
  p.frames[3].data[2]=v.gear==-1 ? 1 : 0;
  p.frames[4].data[4]=v.gear>0 ? uint8_t(v.gear<<3) : 0;
  p.frames[4].data[5]=v.clutch ? 128 : 0;
  p.frames[5].data[3]=uint8_t(v.oil+40); p.frames[5].data[4]=uint8_t(v.coolant+40);
  p.frames[6].data[4]=130; // Fixed 25 C intake air.
}
}} // namespace zd8::lab
